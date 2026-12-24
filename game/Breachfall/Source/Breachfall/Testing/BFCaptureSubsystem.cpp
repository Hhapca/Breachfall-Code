#include "Testing/BFCaptureSubsystem.h"

#include "Animation/AnimInstance.h"
#include "AssetCompilingManager.h"
#include "Breachfall.h"
#include "Camera/CameraActor.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/SkeletalMeshComponent.h"
#include "ContentStreaming.h"
#include "DistanceFieldAtlas.h"
#include "Dom/JsonObject.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"
#include "Misc/CommandLine.h"
#include "Misc/DateTime.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"
#include "ShaderCompiler.h"
#include "UnrealClient.h"
#include "UObject/UObjectIterator.h"
#include "Widgets/SViewport.h"

namespace
{
#if !UE_BUILD_SHIPPING
	/** BFClick <x> <y>: a click of the left button at a point of the picture (as if it were 1920x1080). It goes
	 *  through Slate like the real mouse, so it also tells whether something invisible covers a button. */
	void Click(const TArray<FString>& Args)
	{
		const TSharedPtr<SViewport> Viewport = GEngine && GEngine->GameViewport ? GEngine->GameViewport->GetGameViewportWidget() : nullptr;
		if (Args.Num() < 2 || !Viewport.IsValid())
		{
			return;
		}
		const FGeometry& Geometry = Viewport->GetTickSpaceGeometry();
		const FVector2D Share(FCString::Atod(*Args[0]) / 1920.0, FCString::Atod(*Args[1]) / 1080.0);
		const FVector2D Point(Geometry.LocalToAbsolute(FVector2D(Geometry.GetLocalSize()) * Share));
		FSlateApplication& Slate = FSlateApplication::Get();
		const TSet<FKey> Released;
		const TSet<FKey> Pressed({ EKeys::LeftMouseButton });
		const FModifierKeysState NoModifiers;
		const uint32 Mouse = FSlateApplication::CursorPointerIndex;
		Slate.ProcessMouseMoveEvent(FPointerEvent(Mouse, Point, Point, Released, EKeys::Invalid, 0.f, NoModifiers));
		const FWidgetPath Path = Slate.LocateWindowUnderMouse(Point, Slate.GetInteractiveTopLevelWindows());
		UE_LOG(LogBreachfall, Display, TEXT("BFClick: %s under %s"), Path.IsValid() ? *Path.GetLastWidget()->ToString() : TEXT("nothing"), *Point.ToString());
		Slate.ProcessMouseButtonDownEvent(nullptr, FPointerEvent(Mouse, Point, Point, Pressed, EKeys::LeftMouseButton, 0.f, NoModifiers));
		Slate.ProcessMouseButtonUpEvent(FPointerEvent(Mouse, Point, Point, Released, EKeys::LeftMouseButton, 0.f, NoModifiers));
	}

	/** BFKey <name>: presses and releases a key ("Enter", "Escape", "Q"); whatever has the keyboard gets it. */
	void PressKey(const TArray<FString>& Args)
	{
		const FKey Key(Args.IsEmpty() ? NAME_None : FName(*Args[0]));
		if (!Key.IsValid())
		{
			return;
		}
		const FKeyEvent Event(Key, FModifierKeysState(), 0, false, 0, 0);
		const bool bTaken = FSlateApplication::Get().ProcessKeyDownEvent(Event);
		// held for a moment, like a finger does: the mission reads its keys once a frame
		FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([Event](float)
		{
			if (FSlateApplication::IsInitialized())
			{
				FSlateApplication::Get().ProcessKeyUpEvent(Event);
			}
			return false;
		}), 0.1f);
		UE_LOG(LogBreachfall, Display, TEXT("BFKey: %s %s"), *Key.ToString(), bTaken ? TEXT("used") : TEXT("ignored"));
	}

	/** Which way the player looks and leans, to the log: the difference between two lines tells what a move did. */
	void LogView(const TCHAR* When)
	{
		const UWorld* World = GEngine && GEngine->GameViewport ? GEngine->GameViewport->GetWorld() : nullptr;
		const APlayerController* Controller = World ? World->GetFirstPlayerController() : nullptr;
		if (!Controller || !Controller->PlayerCameraManager)
		{
			return;
		}
		const FMinimalViewInfo& View = Controller->PlayerCameraManager->GetCameraCacheView();
		UE_LOG(LogBreachfall, Display, TEXT("BFView %s: yaw %.2f pitch %.2f roll %.2f at %s, fov %.1f"), When, View.Rotation.Yaw,
			View.Rotation.Pitch, View.Rotation.Roll, *View.Location.ToCompactString(), View.FOV);
	}

	/** BFMouse <right> <down>: moves the mouse by that many counts, like a hand does, and logs the view before and after. */
	void MoveMouse(const TArray<FString>& Args)
	{
		if (Args.Num() < 2)
		{
			return;
		}
		LogView(*FString::Printf(TEXT("before the mouse goes %s right, %s down"), *Args[0], *Args[1]));
		FSlateApplication::Get().OnRawMouseMove(FCString::Atoi(*Args[0]), FCString::Atoi(*Args[1]));
		FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([](float)
		{
			LogView(TEXT("after"));
			return false;
		}), 0.5f);
	}

	/** BFHold <key> <seconds>: keeps a key or mouse button down, for leaning, aiming, walking; logs the view before and at the end. */
	void HoldKey(const TArray<FString>& Args)
	{
		const FKey Key(Args.IsEmpty() ? NAME_None : FName(*Args[0]));
		if (!Key.IsValid())
		{
			return;
		}
		const float Seconds = Args.Num() > 1 ? FCString::Atof(*Args[1]) : 1.f;
		LogView(*FString::Printf(TEXT("before holding %s"), *Key.ToString()));
		auto Send = [Key](bool bDown)
		{
			FSlateApplication& Slate = FSlateApplication::Get();
			if (Key.IsMouseButton())
			{
				static const TSet<FKey> None;
				const TSet<FKey> Pressed({ Key });
				const FVector2D Point = Slate.GetCursorPos();
				const FPointerEvent Event(static_cast<uint32>(FSlateApplication::CursorPointerIndex), Point, Point, bDown ? Pressed : None, Key, 0.f, FModifierKeysState());
				bDown ? Slate.ProcessMouseButtonDownEvent(nullptr, Event) : Slate.ProcessMouseButtonUpEvent(Event);
				return;
			}
			const FKeyEvent Event(Key, FModifierKeysState(), 0, false, 0, 0);
			bDown ? Slate.ProcessKeyDownEvent(Event) : Slate.ProcessKeyUpEvent(Event);
		};
		Send(true);
		FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([Send, Name = Key.ToString()](float)
		{
			LogView(*FString::Printf(TEXT("while holding %s"), *Name));
			if (FSlateApplication::IsInitialized())
			{
				Send(false);
			}
			return false;
		}), Seconds);
	}

	const FAutoConsoleCommand MouseCommand(TEXT("BFMouse"), TEXT("Moves the mouse: BFMouse <right> <down>, in counts."),
		FConsoleCommandWithArgsDelegate::CreateStatic(&MoveMouse));
	const FAutoConsoleCommand HoldCommand(TEXT("BFHold"), TEXT("Holds a key or mouse button: BFHold <name> <seconds>."),
		FConsoleCommandWithArgsDelegate::CreateStatic(&HoldKey));
	const FAutoConsoleCommand ClickCommand(TEXT("BFClick"), TEXT("Clicks at a point of the screen: BFClick <x> <y>, in a 1920x1080 picture."),
		FConsoleCommandWithArgsDelegate::CreateStatic(&Click));
	const FAutoConsoleCommand KeyCommand(TEXT("BFKey"), TEXT("Presses a key: BFKey <name>, for example BFKey Enter."),
		FConsoleCommandWithArgsDelegate::CreateStatic(&PressKey));
#endif

	/** Is a face on screen in the middle of a blink? (MetaHuman face rig curves) */
	bool IsAnyoneBlinking(const UWorld* World)
	{
		static const FName Blinks[] = {TEXT("CTRL_expressions_eyeBlinkL"), TEXT("CTRL_expressions_eyeBlinkR")};
		for (TObjectIterator<USkeletalMeshComponent> It; It; ++It)
		{
			const USkeletalMeshComponent* Mesh = *It;
			const UAnimInstance* Anim = Mesh->GetWorld() == World && Mesh->WasRecentlyRendered(0.25f) ? Mesh->GetAnimInstance() : nullptr;
			for (const FName& Curve : Blinks)
			{
				if (Anim && Anim->GetCurveValue(Curve) > 0.1f)
				{
					return true;
				}
			}
		}
		return false;
	}
}

void UBFCaptureSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);

	FString Dir;
	if (!FParse::Value(FCommandLine::Get(), TEXT("BFCaptureDir="), Dir))
	{
		return;
	}

	CaptureDir = FPaths::ConvertRelativePathToFull(Dir);
	bExitWhenDone = FParse::Param(FCommandLine::Get(), TEXT("BFCaptureExit"));
	FParse::Value(FCommandLine::Get(), TEXT("BFCaptureSettle="), SettleSeconds);
	FParse::Value(FCommandLine::Get(), TEXT("BFCaptureTimeout="), TimeoutSeconds);
	IFileManager::Get().MakeDirectory(*CaptureDir, true);

	TickHandle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateUObject(this, &UBFCaptureSubsystem::Tick), 0.f);
	UE_LOG(LogBreachfall, Display, TEXT("BFCapture: active, writing to %s (settle %.1fs, timeout %.0fs)"), *CaptureDir, SettleSeconds, TimeoutSeconds);
}

void UBFCaptureSubsystem::Deinitialize()
{
	if (TickHandle.IsValid())
	{
		FTSTicker::GetCoreTicker().RemoveTicker(TickHandle);
		TickHandle.Reset();
	}
	Super::Deinitialize();
}

bool UBFCaptureSubsystem::IsEngineBusy()
{
	if (GShaderCompilingManager && GShaderCompilingManager->IsCompiling())
	{
		return true;
	}
	if (FAssetCompilingManager::Get().GetNumRemainingAssets() > 0)
	{
		return true;
	}
	if (GDistanceFieldAsyncQueue && GDistanceFieldAsyncQueue->GetNumOutstandingTasks() > 0)
	{
		return true;
	}
	return false;
}

void UBFCaptureSubsystem::GatherShots()
{
	Shots.Reset();
	UWorld* World = GetGameInstance() ? GetGameInstance()->GetWorld() : nullptr;
	// -BFCaptureOnly=01_,07_ : only the cameras whose name begins like that
	FString Wanted;
	TArray<FString> Beginnings;
	if (FParse::Value(FCommandLine::Get(), TEXT("BFCaptureOnly="), Wanted, false))
	{
		Wanted.ParseIntoArray(Beginnings, TEXT(","));
	}
	if (World && !FParse::Param(FCommandLine::Get(), TEXT("BFOnlyPlayerShots")))
	{
		for (TActorIterator<ACameraActor> It(World); It; ++It)
		{
			ACameraActor* Camera = *It;
			if (Camera->Tags.Num() >= 1 && Camera->Tags[0] == FName(TEXT("BFShot")))
			{
				FShot Shot;
				Shot.Camera = Camera;
				Shot.Name = Camera->Tags.Num() >= 2 ? Camera->Tags[1].ToString() : Camera->GetName();
				if (Beginnings.Num() > 0 && !Beginnings.ContainsByPredicate([&Shot](const FString& One) { return Shot.Name.StartsWith(One); }))
				{
					continue;
				}
				Shot.File = FPaths::Combine(CaptureDir, Shot.Name + TEXT(".png"));
				for (int32 TagIndex = 2; TagIndex < Camera->Tags.Num(); ++TagIndex)
				{
					const FString Option = Camera->Tags[TagIndex].ToString();
					if (Option.Equals(TEXT("UI"), ESearchCase::IgnoreCase))
					{
						Shot.bShowUI = true;
					}
					else if (Option.StartsWith(TEXT("Exec="), ESearchCase::IgnoreCase))
					{
						Shot.Exec = Option.Mid(5);
					}
				}
				Shots.Add(Shot);
			}
		}
	}
	FString PlayerShots;
	if (FParse::Value(FCommandLine::Get(), TEXT("BFPlayerShots="), PlayerShots, false))
	{
		TArray<FString> Entries;
		PlayerShots.ParseIntoArray(Entries, TEXT(";"));
		for (const FString& Entry : Entries)
		{
			FShot Shot;
			if (!Entry.Split(TEXT("="), &Shot.Name, &Shot.Exec))
			{
				Shot.Name = Entry;
			}
			FString Moment;
			if (Shot.Name.Split(TEXT("@"), &Shot.Name, &Moment))
			{
				Shot.Moment = FCString::Atof(*Moment);
			}
			Shot.File = FPaths::Combine(CaptureDir, Shot.Name + TEXT(".png"));
			Shot.bShowUI = true;
			Shots.Add(Shot);
		}
	}
	Shots.Sort([](const FShot& A, const FShot& B) { return A.Name < B.Name; });

	if (Shots.Num() == 0)
	{
		FShot Shot;
		Shot.Name = TEXT("player_view");
		Shot.File = FPaths::Combine(CaptureDir, Shot.Name + TEXT(".png"));
		Shots.Add(Shot);
	}
	UE_LOG(LogBreachfall, Display, TEXT("BFCapture: %d shot(s) to take"), Shots.Num());
}

bool UBFCaptureSubsystem::Tick(float DeltaSeconds)
{
	Elapsed += DeltaSeconds;
	StageTime += DeltaSeconds;
	++FramesInStage;

	UGameInstance* GameInstance = GetGameInstance();
	UWorld* World = GameInstance ? GameInstance->GetWorld() : nullptr;
	APlayerController* PC = GameInstance ? GameInstance->GetFirstLocalPlayerController(World) : nullptr;
	const bool bTimedOut = Elapsed > TimeoutSeconds;

	auto Enter = [this](EStage NewStage)
	{
		Stage = NewStage;
		StageTime = 0.f;
		FramesInStage = 0;
	};

	switch (Stage)
	{
	case EStage::WaitWorld:
		if (World && World->HasBegunPlay() && PC)
		{
			Enter(EStage::WaitBuild);
		}
		else if (bTimedOut)
		{
			Enter(EStage::Finish);
		}
		break;

	case EStage::WaitBuild:
		QuietTime = IsEngineBusy() ? 0.f : QuietTime + DeltaSeconds;
		if (QuietTime > 2.f || bTimedOut)
		{
			GatherShots();
			ShotIndex = 0;
			Enter(EStage::Position);
		}
		break;

	case EStage::Position:
	{
		FShot& Shot = Shots[ShotIndex];
		if (PC)
		{
			// back to the player only after a fixed camera: the player may be looking through a drone or a camera
			const bool bAtFixedCamera = PC->GetViewTarget() && PC->GetViewTarget()->ActorHasTag(TEXT("BFShot"));
			AActor* Target = Shot.Camera.IsValid() ? static_cast<AActor*>(Shot.Camera.Get()) : bAtFixedCamera ? static_cast<AActor*>(PC->GetPawn()) : nullptr;
			if (Target)
			{
				PC->SetViewTargetWithBlend(Target, 0.f);
			}
			if (!Shot.Exec.IsEmpty())
			{
				UE_LOG(LogBreachfall, Display, TEXT("BFCapture: %s runs \"%s\""), *Shot.Name, *Shot.Exec);
				PC->ConsoleCommand(Shot.Exec, true);
			}
		}
		IStreamingManager::Get().StreamAllResources(2.f);
		QuietTime = 0.f;
		BlinkWait = 0.f;
		Enter(EStage::Settle);
		break;
	}

	case EStage::Settle:
		QuietTime = IsEngineBusy() ? 0.f : QuietTime + DeltaSeconds;
		if (QuietTime > 0.7f)
		{
			++Shots[ShotIndex].Frames;
			Shots[ShotIndex].Seconds += DeltaSeconds;
		}
		if (Shots[ShotIndex].Moment >= 0.f ? StageTime >= Shots[ShotIndex].Moment : (QuietTime >= SettleSeconds || bTimedOut || StageTime > 600.f))
		{
			// like a photographer, wait for open eyes: a face on screen mid-blink holds the shot (at most 1.5 s)
			if (!bTimedOut && Shots[ShotIndex].Moment < 0.f && BlinkWait < 1.5f && IsAnyoneBlinking(World))
			{
				BlinkWait += DeltaSeconds;
				break;
			}
			if (BlinkWait > 0.f)
			{
				UE_LOG(LogBreachfall, Display, TEXT("BFCapture: %s waited %.2fs for a blink to end"), *Shots[ShotIndex].Name, BlinkWait);
			}
			FScreenshotRequest::RequestScreenshot(Shots[ShotIndex].File, Shots[ShotIndex].bShowUI, false);
			UE_LOG(LogBreachfall, Display, TEXT("BFCapture: requested %s"), *Shots[ShotIndex].File);
			Enter(EStage::Save);
		}
		break;

	case EStage::Save:
	{
		const bool bWritten = IFileManager::Get().FileExists(*Shots[ShotIndex].File);
		if ((bWritten && FramesInStage > 10) || FramesInStage > 600)
		{
			Shots[ShotIndex].bSaved = bWritten;
			if (!bWritten)
			{
				UE_LOG(LogBreachfall, Warning, TEXT("BFCapture: %s was not written"), *Shots[ShotIndex].File);
			}
			++ShotIndex;
			Enter(ShotIndex < Shots.Num() ? EStage::Position : EStage::Finish);
		}
		break;
	}

	case EStage::Finish:
		WriteManifest();
		Enter(EStage::Done);
		UE_LOG(LogBreachfall, Display, TEXT("BFCapture: done in %.1fs"), Elapsed);
		if (bExitWhenDone)
		{
			FPlatformMisc::RequestExit(false, TEXT("BFCapture"));
		}
		return false;

	default:
		return false;
	}
	return true;
}

void UBFCaptureSubsystem::WriteManifest() const
{
	const UWorld* World = GetGameInstance() ? GetGameInstance()->GetWorld() : nullptr;

	TSharedRef<FJsonObject> Root = MakeShared<FJsonObject>();
	Root->SetStringField(TEXT("date"), FDateTime::Now().ToString());
	Root->SetStringField(TEXT("map"), World ? World->GetMapName() : FString());
	Root->SetStringField(TEXT("gpu"), FPlatformMisc::GetPrimaryGPUBrand());
	Root->SetNumberField(TEXT("seconds"), Elapsed);

	TArray<TSharedPtr<FJsonValue>> Items;
	for (const FShot& Shot : Shots)
	{
		TSharedRef<FJsonObject> Item = MakeShared<FJsonObject>();
		Item->SetStringField(TEXT("name"), Shot.Name);
		Item->SetStringField(TEXT("file"), FPaths::GetCleanFilename(Shot.File));
		Item->SetBoolField(TEXT("saved"), Shot.bSaved);
		Item->SetNumberField(TEXT("ms"), Shot.Frames > 0 ? FMath::RoundToFloat(10000.f * Shot.Seconds / Shot.Frames) / 10.f : 0.f);
		Item->SetBoolField(TEXT("ui"), Shot.bShowUI);
		Items.Add(MakeShared<FJsonValueObject>(Item));
	}
	Root->SetArrayField(TEXT("shots"), Items);

	FString Out;
	const TSharedRef<TJsonWriter<>> Writer = TJsonWriterFactory<>::Create(&Out);
	FJsonSerializer::Serialize(Root, Writer);
	FFileHelper::SaveStringToFile(Out, *FPaths::Combine(CaptureDir, TEXT("capture.json")));
}
