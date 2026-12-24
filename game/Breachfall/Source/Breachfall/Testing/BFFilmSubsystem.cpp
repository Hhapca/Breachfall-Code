#include "Testing/BFFilmSubsystem.h"

#include "AI/BFBotController.h"
#include "Async/Async.h"
#include "Breachfall.h"
#include "Camera/CameraComponent.h"
#include "Characters/BFOperatorBody.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/SpotLightComponent.h"
#include "ContentStreaming.h"
#include "Dom/JsonObject.h"
#include "Engine/DirectionalLight.h"
#include "Engine/ExponentialHeightFog.h"
#include "Engine/GameInstance.h"
#include "Engine/GameViewportClient.h"
#include "Engine/SkyLight.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/WorldSettings.h"
#include "Gadgets/BFDrone.h"
#include "Gadgets/BFGadgetLibrary.h"
#include "Gadgets/BFSecurityCamera.h"
#include "Game/BFGameMode.h"
#include "Game/BFMatchState.h"
#include "HAL/FileManager.h"
#include "ImageUtils.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Player/BFCharacter.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Sound/SoundBase.h"
#include "Testing/BFCaptureSubsystem.h"
#include "UnrealClient.h"
#include "Weapons/BFImpactEffect.h"
#include "Weapons/BFWeaponComponent.h"
#include "World/BFBomb.h"
#include "World/BFBreakableGlass.h"
#include "World/BFDefuser.h"
#include "World/BFDoor.h"
#include "World/BFLamp.h"
#include "World/BFLightSwitch.h"
#include "World/BFRopeWall.h"
#include "World/BFWall.h"

UBFFilmSubsystem* UBFFilmSubsystem::Rolling = nullptr;

namespace
{
	double Number(const FJsonObject& From, const TCHAR* Name, double Otherwise)
	{
		double Out = Otherwise;
		From.TryGetNumberField(Name, Out);
		return Out;
	}

	FString Words(const FJsonObject& From, const TCHAR* Name, const TCHAR* Otherwise = TEXT(""))
	{
		FString Out = Otherwise;
		From.TryGetStringField(Name, Out);
		return Out;
	}

	template <class T>
	T* Nearest(UWorld* World, const FVector& Where, double Reach = 400.0)
	{
		T* Best = nullptr;
		for (TActorIterator<T> It(World); It; ++It)
		{
			const double Far = FVector::Dist(It->GetActorLocation(), Where);
			if (Far < Reach)
			{
				Reach = Far;
				Best = *It;
			}
		}
		return Best;
	}

	/** A hand that holds a camera: slow waves that never repeat, between -1 and 1. */
	double Waver(double Time, double Seed)
	{
		return 0.55 * FMath::Sin(Time * 1.7 + Seed) + 0.3 * FMath::Sin(Time * 3.9 + Seed * 2.3) + 0.15 * FMath::Sin(Time * 8.3 + Seed * 4.1);
	}
}

// ---------------------------------------------------------------------------------------------
// the script
// ---------------------------------------------------------------------------------------------
TArray<double> UBFFilmSubsystem::ReadNumbers(const FJsonObject& From, const TCHAR* Name)
{
	TArray<double> Out;
	const TArray<TSharedPtr<FJsonValue>>* List = nullptr;
	if (From.TryGetArrayField(FStringView(Name), List))
	{
		for (const TSharedPtr<FJsonValue>& One : *List)
		{
			Out.Add(One->AsNumber());
		}
	}
	return Out;
}

UBFFilmSubsystem::FTrack UBFFilmSubsystem::ReadTrack(const FJsonObject& From, const TCHAR* Name)
{
	FTrack Out;
	const TArray<TSharedPtr<FJsonValue>>* List = nullptr;
	if (From.TryGetArrayField(FStringView(Name), List))
	{
		for (const TSharedPtr<FJsonValue>& Row : *List)
		{
			TArray<double> Key;
			for (const TSharedPtr<FJsonValue>& One : Row->AsArray())
			{
				Key.Add(One->AsNumber());
			}
			if (Key.Num() > 1 && (Out.Keys.IsEmpty() || Key.Num() == Out.Keys[0].Num()))
			{
				Out.Keys.Add(MoveTemp(Key));
			}
		}
	}
	return Out;
}

TArray<double> UBFFilmSubsystem::FTrack::At(double Time) const
{
	TArray<double> Out;
	if (Keys.IsEmpty())
	{
		return Out;
	}
	int32 Next = 0;
	while (Next < Keys.Num() && Keys[Next][0] <= Time)
	{
		++Next;
	}
	if (Next == 0 || Next == Keys.Num())
	{
		Out = Keys[FMath::Clamp(Next, 0, Keys.Num() - 1)];
		Out.RemoveAt(0);
		return Out;
	}
	const TArray<double>& A = Keys[Next - 1];
	const TArray<double>& B = Keys[Next];
	const double Length = FMath::Max(B[0] - A[0], 1.0e-6);
	const double S = (Time - A[0]) / Length;
	for (int32 i = 1; i < A.Num(); ++i)
	{
		const double Slope = (B[i] - A[i]) / Length;
		double In = Slope;
		double Away = Slope;
		if (!bLinear)
		{
			// through the keys without a jerk; a value that stays between two equal keys does not swing past them
			auto Tangent = [i](const TArray<double>& P, const TArray<double>& Q, const TArray<double>& R)
			{
				const double L = (Q[i] - P[i]) / FMath::Max(Q[0] - P[0], 1.0e-6);
				const double N = (R[i] - Q[i]) / FMath::Max(R[0] - Q[0], 1.0e-6);
				return L * N <= 0.0 ? 0.0 : 2.0 * L * N / (L + N);
			};
			In = Next >= 2 ? Tangent(Keys[Next - 2], A, B) : Slope;
			Away = Next + 1 < Keys.Num() ? Tangent(A, B, Keys[Next + 1]) : Slope;
		}
		const double S2 = S * S;
		const double S3 = S2 * S;
		Out.Add((2 * S3 - 3 * S2 + 1) * A[i] + (S3 - 2 * S2 + S) * Length * In + (-2 * S3 + 3 * S2) * B[i] + (S3 - S2) * Length * Away);
	}
	return Out;
}

void UBFFilmSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	FString Script;
	if (!FParse::Value(FCommandLine::Get(), TEXT("BFFilm="), Script) || !FParse::Value(FCommandLine::Get(), TEXT("BFFilmOut="), OutDir))
	{
		return;
	}
	OutDir = FPaths::ConvertRelativePathToFull(OutDir);
	IFileManager::Get().MakeDirectory(*OutDir, true);
	FString Text;
	TSharedPtr<FJsonObject> Root;
	if (!FFileHelper::LoadFileToString(Text, *Script) || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) || !Root)
	{
		UE_LOG(LogBreachfall, Error, TEXT("BFFilm: %s is not a script"), *Script);
		return;
	}
	FString Only;
	TArray<FString> Beginnings;
	if (FParse::Value(FCommandLine::Get(), TEXT("BFFilmTakes="), Only, false))
	{
		Only.ParseIntoArray(Beginnings, TEXT(","));
	}
	FParse::Value(FCommandLine::Get(), TEXT("BFFilmEvery="), Every);
	Every = FMath::Max(1, Every);
	Step = 1.0 / FMath::Max(1.0, Number(*Root, TEXT("fps"), 60.0));
	const FString Set = Words(*Root, TEXT("map"));
	const TArray<TSharedPtr<FJsonValue>>* List = nullptr;
	if (Root->TryGetArrayField(TEXT("takes"), List))
	{
		for (const TSharedPtr<FJsonValue>& One : *List)
		{
			const TSharedPtr<FJsonObject> Each = One->AsObject();
			const FString Name = Words(*Each, TEXT("name"));
			if (Beginnings.IsEmpty() || Beginnings.ContainsByPredicate([&Name](const FString& B) { return Name.StartsWith(B); }))
			{
				Takes.Add(Each);
			}
		}
	}
	Writing = MakeShared<FThreadSafeCounter>();
	Rolling = this;
	// the same step of the clock for every picture, however long it takes to draw it
	FApp::SetUseFixedTimeStep(true);
	FApp::SetFixedDeltaTime(Step);
	PictureHandle = UGameViewportClient::OnScreenshotCaptured().AddUObject(this, &UBFFilmSubsystem::OnPicture);
	TickHandle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateUObject(this, &UBFFilmSubsystem::Tick), 0.f);
	UE_LOG(LogBreachfall, Display, TEXT("BFFilm: %d takes, one picture in %d"), Takes.Num(), Every);
}

void UBFFilmSubsystem::Deinitialize()
{
	if (TickHandle.IsValid())
	{
		FTSTicker::GetCoreTicker().RemoveTicker(TickHandle);
		UGameViewportClient::OnScreenshotCaptured().Remove(PictureHandle);
	}
	if (Rolling == this)
	{
		Rolling = nullptr;
	}
	Super::Deinitialize();
}

void UBFFilmSubsystem::Say(const FString& Line)
{
	UE_LOG(LogBreachfall, Display, TEXT("BFFilm: %s %d: %s"), *TakeName, Frame, *Line);
}

void UBFFilmSubsystem::NoteSound(const USoundBase* Sound, const FVector& Location, float Volume, float Pitch, float Falloff)
{
	if (Rolling && Rolling->Stage == EStage::Roll && Sound)
	{
		Rolling->SoundLog += FString::Printf(TEXT("%s,%d,%s,%.0f,%.0f,%.0f,%.3f,%.3f,%.0f\n"), *Rolling->TakeName, Rolling->Frame, *Sound->GetName(),
			Location.X, Location.Y, Location.Z, Volume, Pitch, Falloff);
	}
}

void UBFFilmSubsystem::OnPicture(int32 Width, int32 Height, const TArray<FColor>& Colors)
{
	if (Wanted == INDEX_NONE)
	{
		return;
	}
	const FString File = FString::Printf(TEXT("%s/%s/%05d.png"), *OutDir, *TakeName, Wanted);
	Wanted = INDEX_NONE;
	// a few pictures at a time are pressed on the other cores: the memory of this computer is not endless
	while (Writing->GetValue() >= 6)
	{
		FPlatformProcess::Sleep(0.002f);
	}
	Writing->Increment();
	Async(EAsyncExecution::ThreadPool, [File, Width, Height, Pixels = Colors, Count = Writing]() mutable
	{
		for (FColor& One : Pixels)
		{
			One.A = 255;
		}
		TArray64<uint8> Packed;
		FImageUtils::PNGCompressImageArray(Width, Height, Pixels, Packed);
		FFileHelper::SaveArrayToFile(Packed, *File);
		Count->Decrement();
	});
}

// ---------------------------------------------------------------------------------------------
// from one take to the next
// ---------------------------------------------------------------------------------------------
bool UBFFilmSubsystem::Tick(float DeltaSeconds)
{
	UWorld* World = GetGameInstance() ? GetGameInstance()->GetWorld() : nullptr;
	APlayerController* Player = GetGameInstance() ? GetGameInstance()->GetFirstLocalPlayerController(World) : nullptr;
	StageTime += Step;
	auto Enter = [this](EStage Next)
	{
		Stage = Next;
		StageTime = 0.0;
	};
	ABFGameMode* Mode = World ? World->GetAuthGameMode<ABFGameMode>() : nullptr;
	const ABFMatchState* Match = World ? ABFMatchState::Get(World) : nullptr;

	switch (Stage)
	{
	case EStage::WaitWorld:
		if (World && World->HasBegunPlay() && Player && Player->PlayerCameraManager)
		{
			QuietSince = FPlatformTime::Seconds();
			Enter(EStage::WaitBuild);
		}
		break;

	case EStage::WaitBuild:
		if (Mode)
		{
			Mode->bFreezeBots = true;
		}
		if (UBFCaptureSubsystem::IsEngineBusy())
		{
			QuietSince = FPlatformTime::Seconds();
		}
		if (FPlatformTime::Seconds() - QuietSince > 2.0)
		{
			TakeIndex = 0;
			Enter(Takes.IsEmpty() ? EStage::Finish : EStage::WaitPhase);
		}
		break;

	case EStage::WaitPhase:
	{
		// a take in the mission begins when everybody is on the set
		const bool bDroning = Words(*Takes[TakeIndex], TEXT("phase")) == TEXT("drone");
		if (Mode && Match && Match->GetPhase() != EBFPhase::Free)
		{
			const EBFPhase Phase = Match->GetPhase();
			if (Phase == EBFPhase::Picking || Phase == EBFPhase::Banning || (Phase == EBFPhase::Droning && !bDroning))
			{
				if (Match->GetTimeLeft() > 0.2f)
				{
					Mode->SetTimeLeft(0.1f);
				}
				break;
			}
			if (StageTime < 0.5)
			{
				break;
			}
			Mode->SetTimeLeft(static_cast<float>(Number(*Takes[TakeIndex], TEXT("clock"), 170.0)));
		}
		SetUpTake();
		Enter(EStage::Settle);
		break;
	}

	case EStage::Settle:
	{
		if (Mode && !Take->HasField(TEXT("clockruns")) && Match && Match->GetPhase() != EBFPhase::Free)
		{
			Mode->SetTimeLeft(static_cast<float>(Number(*Take, TEXT("clock"), 170.0)));
		}
		MoveCast(-1.0);
		MoveDrone(0.0);
		MoveCamera(0.0);
		MoveFlakes();
		if (StageTime >= Number(*Take, TEXT("settle"), 2.5))
		{
			Frame = 0;
			Enter(EStage::Roll);
			ApplyFrame(0.0);
		}
		break;
	}

	case EStage::Roll:
		if (++Frame < Frames)
		{
			if (Mode && !Take->HasField(TEXT("clockruns")) && Match && Match->GetPhase() != EBFPhase::Free)
			{
				Mode->SetTimeLeft(static_cast<float>(Number(*Take, TEXT("clock"), 170.0)));
			}
			ApplyFrame(Frame * Step);
			break;
		}
		ClearTake();
		if (++TakeIndex < Takes.Num())
		{
			Enter(EStage::WaitPhase);
			break;
		}
		Enter(EStage::Finish);
		break;

	case EStage::Finish:
		if (Wanted != INDEX_NONE && StageTime < 1.0)
		{
			break; // the last picture is still to come
		}
		while (Writing->GetValue() > 0)
		{
			FPlatformProcess::Sleep(0.01f);
		}
		FFileHelper::SaveStringToFile(SoundLog, *FPaths::Combine(OutDir, TEXT("sounds.csv")), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM, &IFileManager::Get(), FILEWRITE_Append);
		FFileHelper::SaveStringToFile(ViewLog, *FPaths::Combine(OutDir, TEXT("views.csv")), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM, &IFileManager::Get(), FILEWRITE_Append);
		UE_LOG(LogBreachfall, Display, TEXT("BFFilm: done"));
		Enter(EStage::Done);
		FPlatformMisc::RequestExit(false, TEXT("BFFilm"));
		return false;

	default:
		return false;
	}
	return true;
}

void UBFFilmSubsystem::Stow(ABFCharacter* Operator) const
{
	// who plays keeps the clothes on: their hands are seen in the takes through their eyes
	if (!Operator->IsLocallyControlled() || !Operator->IsPlayerControlled())
	{
		Dress(Operator, TEXT("none"));
	}
	Operator->GetCharacterMovement()->DisableMovement();
	Operator->SetActorLocation(FVector(0.0, 0.0, 9000.0), false, nullptr, ETeleportType::TeleportPhysics);
}

/** "full", "shadow" or "none": everything the operator wears and holds. */
void UBFFilmSubsystem::Dress(ABFCharacter* Operator, const FString& How) const
{
	const bool bSeen = How == TEXT("full");
	const bool bShadow = How != TEXT("none");
	TArray<AActor*> All;
	Operator->GetAttachedActors(All, true, true);
	All.Add(Operator);
	for (AActor* Each : All)
	{
		TInlineComponentArray<UPrimitiveComponent*> Parts(Each);
		for (UPrimitiveComponent* Part : Parts)
		{
			if (!Part->ComponentTags.Contains(TEXT("BFNoShadow")) && !Part->ComponentTags.Contains(TEXT("BFShadow")))
			{
				Part->ComponentTags.Add(Part->CastShadow ? TEXT("BFShadow") : TEXT("BFNoShadow"));
				// a marker, a spare part: never to be seen; not so the flash and the magazine in the hand, which only wait
				const FString Name = Part->GetName();
				if (Part->bHiddenInGame || (!Part->IsVisible() && !Name.Contains(TEXT("Flash")) && !Name.Contains(TEXT("Magazine"))))
				{
					Part->ComponentTags.Add(TEXT("BFHid"));
				}
			}
			const bool bCasts = Part->ComponentTags.Contains(TEXT("BFShadow"));
			Part->SetHiddenInGame(!bSeen || Part->ComponentHasTag(TEXT("BFHid")));
			Part->SetCastShadow(bCasts && bShadow);
			Part->SetCastHiddenShadow(bCasts && bShadow);
		}
	}
}

void UBFFilmSubsystem::SetUpTake()
{
	UWorld* World = GetGameInstance()->GetWorld();
	APlayerController* Player = GetGameInstance()->GetFirstLocalPlayerController(World);
	Take = Takes[TakeIndex];
	TakeName = Words(*Take, TEXT("name"), TEXT("take"));
	Frame = 0;
	Clock = 0.0;
	Frames = FMath::CeilToInt(Number(*Take, TEXT("seconds"), 2.0) / Step - 0.001);
	bWithInterface = Take->HasField(TEXT("interface"));
	IFileManager::Get().MakeDirectory(*FPaths::Combine(OutDir, TakeName), true);
	FMath::RandInit(1234 + TakeIndex);
	FMath::SRandInit(1234 + TakeIndex);

	CameraKeys = ReadTrack(*Take, TEXT("camera"));
	CameraKeys.bLinear = Take->HasField(TEXT("linear"));
	FollowKeys = ReadTrack(*Take, TEXT("follow"));
	DronePath = ReadTrack(*Take, TEXT("drone"));
	Speed = ReadTrack(*Take, TEXT("speed"));
	Focus = ReadTrack(*Take, TEXT("focus"));
	Exposure = ReadTrack(*Take, TEXT("ev"));
	Hand = static_cast<float>(Number(*Take, TEXT("hand"), 0.0));
	Jolt = 0.f;
	bFollowing = false;
	Cues.Reset();
	NextCue = 0;
	const TArray<TSharedPtr<FJsonValue>>* List = nullptr;
	if (Take->TryGetArrayField(TEXT("cues"), List))
	{
		for (const TSharedPtr<FJsonValue>& One : *List)
		{
			const TArray<TSharedPtr<FJsonValue>>& Pair = One->AsArray();
			if (Pair.Num() == 2)
			{
				Cues.Add({ Pair[0]->AsNumber(), Pair[1]->AsString() });
			}
		}
		Cues.StableSort([](const FCue& A, const FCue& B) { return A.Time < B.Time; });
	}

	// the set, whole again
	if (!Take->HasField(TEXT("goon")))
	{
		for (TActorIterator<ABFWall> It(World); It; ++It) { It->Reset(); }
		for (TActorIterator<ABFBreakableGlass> It(World); It; ++It) { It->Reset(); }
		for (TActorIterator<ABFDoor> It(World); It; ++It) { It->Reset(); }
		for (TActorIterator<ABFLightSwitch> It(World); It; ++It) { It->Reset(); }
		ABFWall::PrepareAll(World, !Take->HasField(TEXT("noboards")));
	}

	// who is on the set
	TArray<ABFCharacter*> Free[2];
	ABFCharacter* Own = Player ? Cast<ABFCharacter>(Player->GetPawn()) : nullptr;
	const FString From = Words(*Take, TEXT("view"), TEXT("camera"));
	for (TActorIterator<ABFCharacter> It(World); It; ++It)
	{
		if (*It != Own && !It->IsDown())
		{
			Free[It->GetSide() == EBFSide::Attack ? 0 : 1].Add(*It);
			Stow(*It);
		}
		else if (*It != Own)
		{
			Dress(*It, TEXT("none")); // who has fallen in the take before
		}
	}
	if (Own && From != TEXT("player"))
	{
		Stow(Own);
	}
	Crew.Reset();
	if (Take->TryGetArrayField(TEXT("cast"), List))
	{
		for (const TSharedPtr<FJsonValue>& One : *List)
		{
			const TSharedPtr<FJsonObject> Part = One->AsObject();
			const FString Who = Words(*Part, TEXT("who"), TEXT("attack"));
			TArray<ABFCharacter*>& From2 = Free[Who == TEXT("defense") ? 1 : 0];
			ABFCharacter* Operator = Who == TEXT("player") ? Own : From2.IsEmpty() ? nullptr : From2[0];
			if (const FString Call = Words(*Part, TEXT("call")); Operator != Own && !Call.IsEmpty())
			{
				// this one, if they are on this side and still on their feet
				ABFCharacter* const* Named = From2.FindByPredicate([&Call](const ABFCharacter* Each) { return Each->GetCallsign().ToString() == Call; });
				Operator = Named ? *Named : Operator;
			}
			if (!Operator)
			{
				Say(FString::Printf(TEXT("nobody left for %s"), *Who));
				continue;
			}
			From2.Remove(Operator);
			const TArray<double> At = ReadNumbers(*Part, TEXT("at"));
			if (At.Num() >= 4)
			{
				Operator->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
				Operator->SetActorLocationAndRotation(FVector(At[0], At[1], At[2] + 92.0), FRotator(0.0, At[3], 0.0), false, nullptr, ETeleportType::TeleportPhysics);
				if (AController* Mind = Operator->GetController())
				{
					Mind->SetControlRotation(FRotator(At.IsValidIndex(4) ? At[4] : 0.0, At[3], 0.0));
				}
			}
			if (Operator != Own)
			{
				Dress(Operator, Words(*Part, TEXT("show"), TEXT("shadow")));
			}
			else
			{
				// close to a wall the light of the shots fills the picture ten times a second: "glow" turns it down
				TInlineComponentArray<UPointLightComponent*> Lights(Operator);
				for (UPointLightComponent* Light : Lights)
				{
					if (Light->GetFName() == TEXT("FirstPersonFlashLight"))
					{
						Light->SetIntensity(static_cast<float>(45.0 * Number(*Part, TEXT("glow"), 1.0)));
					}
				}
			}
			if (Part->HasField(TEXT("crouch")))
			{
				Operator->Crouch();
			}
			else
			{
				Operator->UnCrouch();
			}
			Operator->SetAiming(Part->HasField(TEXT("aim")));
			Operator->Weapon->Arm();
			// nobody falls before the script says so, and the bots' own mind lets the trigger go at every tick
			TWeakObjectPtr<ABFCharacter> Weak = Operator;
			Operator->SetCanBeDamaged(false);
			ABFBotController* Mind = Cast<ABFBotController>(Operator->GetController());
			if (Mind)
			{
				Mind->SetActorTickEnabled(false);
			}
			Undo.Add([Weak, Mind = TWeakObjectPtr<ABFBotController>(Mind)]
			{
				if (Mind.IsValid())
				{
					Mind->SetActorTickEnabled(true);
				}
				if (ABFCharacter* Each = Weak.Get())
				{
					Each->SetCanBeDamaged(true);
					Each->SetAiming(false);
					Each->SetLeanInput(0);
					if (!Each->IsDown())
					{
						Each->SetRope(nullptr);
						Each->UnCrouch();
					}
				}
			});
			FPlayer Each{ Operator, Part };
			const TArray<TSharedPtr<FJsonValue>>* Rows = nullptr;
			if (Part->TryGetArrayField(TEXT("eyes"), Rows))
			{
				for (const TSharedPtr<FJsonValue>& Row : *Rows)
				{
					TArray<double>& Key = Each.Eyes.AddDefaulted_GetRef();
					for (const TSharedPtr<FJsonValue>& Value : Row->AsArray())
					{
						Key.Add(Value->AsNumber());
					}
				}
			}
			Each.Path = ReadTrack(*Part, TEXT("path"));
			Crew.Add(MoveTemp(Each));
			Say(FString::Printf(TEXT("%d is %s"), Crew.Num() - 1, *Operator->GetCallsign().ToString()));
		}
	}

	// the camera
	if (!Camera)
	{
		Camera = World->SpawnActor<ACameraActor>();
		Camera->GetCameraComponent()->bConstrainAspectRatio = false;
	}
	if (!DronePath.IsEmpty() && !Take->HasField(TEXT("owndrone")))
	{
		const TArray<double> Start = DronePath.At(0.0);
		const TArray<double> Then = DronePath.At(0.1);
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		Drone = World->SpawnActor<ABFDrone>(FVector(Start[0], Start[1], Start[2]), FRotator(0.0, FMath::RadiansToDegrees(FMath::Atan2(Then[1] - Start[1], Then[0] - Start[0])), 0.0), Params);
	}
	if (Player)
	{
		Player->SetViewTarget(From == TEXT("player") && Player->GetPawn() ? static_cast<AActor*>(Player->GetPawn()) : Camera.Get());
		if (From == TEXT("security"))
		{
			const TArray<double> At = ReadNumbers(*Take, TEXT("securityat"));
			if (ABFSecurityCamera* Eye = At.Num() >= 3 ? Nearest<ABFSecurityCamera>(World, FVector(At[0], At[1], At[2])) : nullptr)
			{
				Player->SetViewTarget(Eye);
			}
		}
	}
	const TSharedPtr<FJsonObject>* Look = nullptr;
	FPostProcessSettings& Film = Camera->GetCameraComponent()->PostProcessSettings;
	Film = FPostProcessSettings();
	ApplyLook(Take->TryGetObjectField(TEXT("look"), Look) ? **Look : *MakeShared<FJsonObject>());

	// the light of the level for this take
	if (const TArray<double> Sun = ReadNumbers(*Take, TEXT("sun")); Sun.Num() >= 3)
	{
		for (TActorIterator<ADirectionalLight> It(World); It; ++It)
		{
			UDirectionalLightComponent* Light = Cast<UDirectionalLightComponent>(It->GetLightComponent());
			const FRotator Was = It->GetActorRotation();
			const float Lux = Light->Intensity;
			const float Warm = Light->Temperature;
			TWeakObjectPtr<ADirectionalLight> Weak = *It;
			Undo.Add([Weak, Was, Lux, Warm]
			{
				if (Weak.IsValid())
				{
					Weak->SetActorRotation(Was);
					Weak->GetLightComponent()->SetIntensity(Lux);
					Weak->GetLightComponent()->SetTemperature(Warm);
				}
			});
			Light->SetMobility(EComponentMobility::Movable);
			It->SetActorRotation(FRotator(Sun[0], Sun[1], 0.0));
			Light->SetIntensity(static_cast<float>(Sun[2]));
			if (Sun.Num() > 3)
			{
				Light->SetTemperature(static_cast<float>(Sun[3]));
			}
			break;
		}
	}
	if (Take->HasField(TEXT("sky")))
	{
		for (TActorIterator<ASkyLight> It(World); It; ++It)
		{
			USkyLightComponent* Light = It->GetLightComponent();
			const float Was = Light->Intensity;
			TWeakObjectPtr<USkyLightComponent> Weak = Light;
			Undo.Add([Weak, Was] { if (Weak.IsValid()) { Weak->SetIntensity(Was); } });
			Light->SetIntensity(static_cast<float>(Was * Number(*Take, TEXT("sky"), 1.0)));
		}
	}
	if (const TArray<double> Haze = ReadNumbers(*Take, TEXT("fog")); Haze.Num() >= 2)
	{
		for (TActorIterator<AExponentialHeightFog> It(World); It; ++It)
		{
			UExponentialHeightFogComponent* Fog = It->GetComponent();
			TWeakObjectPtr<UExponentialHeightFogComponent> Weak = Fog;
			const float Density = Fog->FogDensity;
			const float Thick = Fog->VolumetricFogExtinctionScale;
			const float Start = Fog->StartDistance;
			const float Forward = Fog->VolumetricFogScatteringDistribution;
			Undo.Add([Weak, Density, Thick, Start, Forward]
			{
				if (Weak.IsValid())
				{
					Weak->SetFogDensity(Density);
					Weak->SetVolumetricFogExtinctionScale(Thick);
					Weak->SetStartDistance(Start);
					Weak->SetVolumetricFogScatteringDistribution(Forward);
				}
			});
			Fog->SetFogDensity(static_cast<float>(Haze[0]));
			Fog->SetVolumetricFogExtinctionScale(static_cast<float>(Haze[1]));
			Fog->SetStartDistance(0.f);
			if (Haze.Num() > 2)
			{
				Fog->SetVolumetricFogScatteringDistribution(static_cast<float>(Haze[2]));
			}
		}
	}
	// every lamp of the house off, but those near the places given
	if (Take->HasField(TEXT("lampsoff")))
	{
		const FTrack Keep = ReadTrack(*Take, TEXT("keep")); // x, y, z, radius
		for (TActorIterator<ABFLamp> It(World); It; ++It)
		{
			const FVector P = It->GetActorLocation();
			const bool bKeep = Keep.Keys.ContainsByPredicate([&P](const TArray<double>& K) { return K.Num() >= 4 && FVector::Dist(P, FVector(K[0], K[1], K[2])) < K[3]; });
			if (!bKeep && It->IsLightOn())
			{
				It->SetLightOn(false);
				TWeakObjectPtr<ABFLamp> Weak = *It;
				Undo.Add([Weak] { if (Weak.IsValid()) { Weak->SetLightOn(true); } });
			}
		}
	}
	// the lights of the film: [x, y, z, candelas, r, g, b, radius, source, fog] and, for a spot, pitch, yaw, inner, outer; "on", "off", "strobe"
	if (Take->TryGetArrayField(TEXT("lights"), List))
	{
		for (const TSharedPtr<FJsonValue>& One : *List)
		{
			const TSharedPtr<FJsonObject> Each = One->AsObject();
			const TArray<double> V = ReadNumbers(*Each, TEXT("at"));
			const TArray<double> Aim = ReadNumbers(*Each, TEXT("aim"));
			const TArray<double> Tint = ReadNumbers(*Each, TEXT("color"));
			if (V.Num() < 3)
			{
				continue;
			}
			AActor* Stand = World->SpawnActor<AActor>();
			UPointLightComponent* Light = Aim.Num() >= 4 ? NewObject<USpotLightComponent>(Stand) : NewObject<UPointLightComponent>(Stand);
			Stand->SetRootComponent(Light);
			Light->SetMobility(EComponentMobility::Movable);
			Light->SetIntensityUnits(ELightUnits::Candelas);
			Light->SetLightColor(Tint.Num() >= 3 ? FLinearColor(Tint[0], Tint[1], Tint[2]) : FLinearColor::White);
			Light->SetAttenuationRadius(static_cast<float>(Number(*Each, TEXT("radius"), 900.0)));
			Light->SetSourceRadius(static_cast<float>(Number(*Each, TEXT("source"), 4.0)));
			Light->SetVolumetricScatteringIntensity(static_cast<float>(Number(*Each, TEXT("fog"), 1.0)));
			Light->SetCastShadows(!Each->HasField(TEXT("noshadow")));
			Light->SetCastVolumetricShadow(true);
			if (USpotLightComponent* Spot = Cast<USpotLightComponent>(Light))
			{
				Spot->SetInnerConeAngle(static_cast<float>(Aim[2]));
				Spot->SetOuterConeAngle(static_cast<float>(Aim[3]));
			}
			Light->RegisterComponent();
			Stand->SetActorLocationAndRotation(FVector(V[0], V[1], V[2]), Aim.Num() >= 2 ? FRotator(Aim[0], Aim[1], 0.0) : FRotator::ZeroRotator);
			FGlow Glow;
			Glow.Light = Light;
			Glow.Strength = static_cast<float>(Number(*Each, TEXT("cd"), 100.0));
			Glow.Start = Number(*Each, TEXT("on"), -1.0e9);
			Glow.End = Number(*Each, TEXT("off"), 1.0e9);
			Glow.Strobe = static_cast<float>(Number(*Each, TEXT("strobe"), 0.0));
			Light->SetIntensity(Glow.Start <= 0.0 ? Glow.Strength : 0.f);
			Glows.Add(Glow);
			Props.Add(Stand);
		}
	}

	// snow, or the dust of a room: [how many, half the box, half its height, size, fall, wind x, wind y, glow]
	Flakes.Reset();
	if (const TArray<double> Fall = ReadNumbers(*Take, TEXT("flakes")); Fall.Num() >= 8)
	{
		UStaticMesh* Ball = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));
		UMaterialInterface* White = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
		AActor* Stand = World->SpawnActor<AActor>();
		Snow = NewObject<UInstancedStaticMeshComponent>(Stand);
		Stand->SetRootComponent(Snow);
		Snow->SetMobility(EComponentMobility::Movable);
		Snow->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Snow->SetCastShadow(false);
		Snow->bAffectDynamicIndirectLighting = false;
		Snow->bAffectDistanceFieldLighting = false;
		Snow->SetStaticMesh(Ball);
		Snow->bDisallowNanite = true;
		if (UMaterialInstanceDynamic* Paint = UMaterialInstanceDynamic::Create(White, Snow))
		{
			Paint->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.9f, 0.93f, 1.f) * static_cast<float>(Fall[7]));
			Snow->SetMaterial(0, Paint);
		}
		Snow->RegisterComponent();
		Props.Add(Stand);
		FlakeBox = FVector(Fall[1], Fall[1], Fall[2]);
		TArray<FTransform> Places;
		for (int32 i = 0; i < static_cast<int32>(Fall[0]); ++i)
		{
			FFlake Flake;
			Flake.Place = FVector(FMath::FRandRange(-1.f, 1.f), FMath::FRandRange(-1.f, 1.f), FMath::FRandRange(-1.f, 1.f)) * FlakeBox;
			Flake.Drift = FVector(Fall[5], Fall[6], -Fall[4]) * FMath::FRandRange(0.6f, 1.4f);
			Flake.Size = static_cast<float>(Fall[3]) * FMath::FRandRange(0.45f, 1.5f);
			Flake.Phase = FMath::FRandRange(0.f, 100.f);
			Flakes.Add(Flake);
			Places.Add(FTransform(FQuat::Identity, FVector::ZeroVector, FVector(Flake.Size / 100.f)));
		}
		Snow->AddInstances(Places, false, true);
		Snow->SetHasPerInstancePrevTransforms(true);
	}

	// what has to be ready before the camera rolls
	if (Take->TryGetArrayField(TEXT("before"), List))
	{
		for (const TSharedPtr<FJsonValue>& One : *List)
		{
			RunCue(One->AsString(), -1.0);
		}
	}
	MoveCamera(0.0);
	IStreamingManager::Get().StreamAllResources(2.f);
	Say(FString::Printf(TEXT("%d frames"), Frames));
}

void UBFFilmSubsystem::ClearTake()
{
	UWorld* World = GetGameInstance()->GetWorld();
	World->GetWorldSettings()->SetTimeDilation(1.f);
	for (TFunction<void()>& Back : Undo)
	{
		Back();
	}
	Undo.Reset();
	for (AActor* Each : Props)
	{
		if (Each)
		{
			Each->Destroy();
		}
	}
	Props.Reset();
	Glows.Reset();
	Flakes.Reset();
	Rises.Reset();
	Pans.Reset();
	Snow = nullptr;
	if (Drone)
	{
		Drone->Destroy();
		Drone = nullptr;
	}
	for (TActorIterator<ABFImpactEffect> It(World); It; ++It)
	{
		It->Destroy();
	}
	for (const FPlayer& Each : Crew)
	{
		if (Each.Operator.IsValid() && Each.Operator->Weapon)
		{
			Each.Operator->Weapon->SetTrigger(false);
		}
	}
	Crew.Reset();
}

// ---------------------------------------------------------------------------------------------
// a picture
// ---------------------------------------------------------------------------------------------
void UBFFilmSubsystem::ApplyFrame(double Time)
{
	UWorld* World = GetGameInstance()->GetWorld();
	const TArray<double> Pace = Speed.At(Time);
	const float Dilation = Pace.IsEmpty() ? 1.f : FMath::Clamp(static_cast<float>(Pace[0]), 0.001f, 4.f);
	World->GetWorldSettings()->SetTimeDilation(Dilation);
	Clock += Frame > 0 ? Step * Dilation : 0.0;
	while (NextCue < Cues.Num() && Cues[NextCue].Time <= Time + 1.0e-6)
	{
		RunCue(Cues[NextCue++].Command, Time);
	}
	for (int32 i = Rises.Num() - 1; i >= 0; --i)
	{
		const FRise& Rise = Rises[i];
		const double Alpha = (Time - Rise.Start) / Rise.Seconds;
		if (!Rise.Wall.IsValid())
		{
			Rises.RemoveAt(i);
		}
		else if (Alpha >= 1.0)
		{
			Rise.Wall->IsBarricade() ? Rise.Wall->PutUp() : Rise.Wall->Reinforce(Rise.Toward);
			Rises.RemoveAt(i);
		}
		else
		{
			Rise.Wall->ShowRise(Rise.Toward, static_cast<float>(FMath::Max(0.0, Alpha)));
		}
	}
	for (const FPan& Pan : Pans)
	{
		if (Pan.Eye.IsValid() && Time < Pan.End)
		{
			Pan.Eye->Turn(Pan.Right * static_cast<float>(Step), Pan.Up * static_cast<float>(Step));
		}
	}
	for (FGlow& Glow : Glows)
	{
		if (ULocalLightComponent* Light = Glow.Light.Get())
		{
			bool bOn = Time >= Glow.Start && Time < Glow.End;
			if (bOn && Glow.Strobe > 0.f)
			{
				bOn = FMath::Frac((Time - Glow.Start) * Glow.Strobe) < 0.45;
			}
			Light->SetIntensity(!bOn ? 0.f : Glow.Fade > 0.f ? Glow.Strength * FMath::Exp(-Glow.Fade * static_cast<float>(Time - Glow.Start)) : Glow.Strength);
		}
	}
	MoveCast(Clock);
	MoveDrone(Time);
	MoveCamera(Time);
	MoveFlakes();
	if (Frame % Every == 0)
	{
		Wanted = Frame;
		FScreenshotRequest::RequestScreenshot(FPaths::Combine(OutDir, TEXT("frame.png")), bWithInterface, false);
	}
}

bool UBFFilmSubsystem::WhereToLook(const FPlayer& Each, FRotator& Out) const
{
	const ABFCharacter* Operator = Each.Operator.Get();
	const TArray<double>* Now = nullptr;
	for (const TArray<double>& Key : Each.Eyes)
	{
		if (Key.Num() > 1 && (!Now || Key[0] <= Clock))
		{
			Now = &Key;
		}
	}
	if (!Now || !Operator)
	{
		return false;
	}
	FVector Goal = FVector::ZeroVector;
	if (Now->Num() >= 4)
	{
		Goal = FVector((*Now)[1], (*Now)[2], (*Now)[3]);
	}
	else if (const int32 Who = FMath::RoundToInt((*Now)[1]); Crew.IsValidIndex(Who) && Crew[Who].Operator.IsValid())
	{
		Goal = Crew[Who].Operator->GetChest();
	}
	FVector Eye;
	FRotator View;
	Operator->GetActorEyesViewPoint(Eye, View);
	Out = (Goal - Eye).Rotation();
	return true;
}

/** Their seconds are those of the picture: in slow motion they run, turn and shoot slowly too. */
void UBFFilmSubsystem::MoveCast(double Time)
{
	const float Passed = static_cast<float>(Step) * GetGameInstance()->GetWorld()->GetWorldSettings()->TimeDilation;
	for (FPlayer& Each : Crew)
	{
		ABFCharacter* Operator = Each.Operator.Get();
		if (!Operator || Operator->IsDown())
		{
			continue;
		}
		AController* Mind = Operator->GetController();
		auto Face = [Operator, Mind](const FRotator& View)
		{
			if (Mind)
			{
				Mind->SetControlRotation(View);
			}
			if (!Operator->IsLocalPlayer())
			{
				Operator->SetActorRotation(FRotator(0.0, View.Yaw, 0.0));
			}
		};
		// eyes: on somebody or on a place, as a hand would bring them there; the recoil pushes them away and they come back
		FRotator Goal;
		if (WhereToLook(Each, Goal) && Mind)
		{
			const TArray<double> Miss = ReadNumbers(*Each.Part, TEXT("miss"));
			if (Miss.Num() >= 2)
			{
				Goal += FRotator(Miss[1], Miss[0], 0.0);
			}
			const FRotator Now = Mind->GetControlRotation();
			const float Quick = static_cast<float>(Number(*Each.Part, TEXT("quick"), 9.0));
			const FRotator Left = (Goal - Now).GetNormalized();
			FRotator View = Time < 0.0 ? Goal : Now + Left * (1.f - FMath::Exp(-Quick * Passed));
			View.Pitch = FMath::Clamp(FRotator::NormalizeAxis(View.Pitch), -80.f, 80.f);
			View.Roll = 0.f;
			Face(View);
		}
		// turn: [t, yaw, pitch]; walk: [t, forwards, right] of where they look
		const TArray<double> Turn = ReadTrack(*Each.Part, TEXT("turn")).At(FMath::Max(0.0, Time));
		if (Turn.Num() >= 2)
		{
			Face(FRotator(Turn[1], Turn[0], 0.0));
		}
		if (Time < 0.0)
		{
			continue;
		}
		if (!Each.Path.IsEmpty() && !Operator->IsVaulting() && !Operator->IsOnRope())
		{
			// along the path at its pace; what is missing is made up little by little
			const TArray<double> At = Each.Path.At(Time);
			const TArray<double> Soon = Each.Path.At(Time + 0.05);
			const FVector Here = Operator->GetActorLocation();
			const FVector Way = (FVector(Soon[0] - At[0], Soon[1] - At[1], 0.0) / 0.05 + FVector(At[0] - Here.X, At[1] - Here.Y, 0.0) * 5.0).GetClampedToMaxSize(620.0);
			UCharacterMovementComponent* Move = Operator->GetCharacterMovement();
			if (Way.Size() > 12.0)
			{
				Operator->AddMovementInput(Way.GetSafeNormal(), 1.f, true);
				Move->MaxWalkSpeed = Move->MaxWalkSpeedCrouched = static_cast<float>(Way.Size());
				if (Move->IsMovingOnGround())
				{
					Move->Velocity = FVector(Way.X, Way.Y, Move->Velocity.Z);
				}
				if (Each.Eyes.IsEmpty() && Turn.IsEmpty())
				{
					Face(FMath::RInterpTo(FRotator(0.0, Operator->GetActorRotation().Yaw, 0.0), FRotator(0.0, Way.Rotation().Yaw, 0.0), Passed, 10.f));
				}
			}
		}
		FTrack Walk = ReadTrack(*Each.Part, TEXT("walk"));
		Walk.bLinear = true;
		if (const TArray<double> Pace = Walk.At(Time); Pace.Num() >= 2)
		{
			const FRotator Facing(0.0, Mind ? Mind->GetControlRotation().Yaw : Operator->GetActorRotation().Yaw, 0.0);
			Operator->AddMovementInput(Facing.Vector(), static_cast<float>(Pace[0]), true);
			Operator->AddMovementInput(FRotationMatrix(Facing).GetUnitAxis(EAxis::Y), static_cast<float>(Pace[1]), true);
			if (Pace.Num() >= 3)
			{
				Operator->GetCharacterMovement()->MaxWalkSpeed = static_cast<float>(Pace[2]);
			}
		}
		if (const TArray<TSharedPtr<FJsonValue>>* Bursts = nullptr; Each.Part->TryGetArrayField(TEXT("fire"), Bursts))
		{
			bool bHeld = false;
			for (const TSharedPtr<FJsonValue>& One : *Bursts)
			{
				bHeld |= Time >= One->AsArray()[0]->AsNumber() && Time < One->AsArray()[1]->AsNumber();
			}
			if (Operator->Weapon && Operator->Weapon->IsTriggerHeld() != bHeld)
			{
				Operator->Weapon->SetTrigger(bHeld);
			}
		}
	}
}

/** do <who of the cast> down [dx dy dz] | vault | crouch | stand | aim | hip | lean -1/0/1 | reload | melee | rope | free | over | push x y z */
void UBFFilmSubsystem::Direct(const TArray<FString>& Part)
{
	const int32 Who = Part.IsValidIndex(1) ? FCString::Atoi(*Part[1]) : INDEX_NONE;
	ABFCharacter* Operator = Crew.IsValidIndex(Who) ? Crew[Who].Operator.Get() : nullptr;
	if (!Operator || Part.Num() < 3)
	{
		Say(TEXT("nobody to do it"));
		return;
	}
	auto N = [&Part](int32 Index, double Otherwise = 0.0) { return Part.IsValidIndex(Index) ? FCString::Atod(*Part[Index]) : Otherwise; };
	const FString& What = Part[2];
	if (What == TEXT("down"))
	{
		FHitResult Hit(Operator, nullptr, Operator->GetChest(), FVector::ZeroVector);
		Hit.BoneName = TEXT("head"); // out at once, not on the floor waiting for help
		Operator->Weapon->SetTrigger(false);
		Operator->SetCanBeDamaged(true);
		UGameplayStatics::ApplyPointDamage(Operator, 1000.f, FVector(N(3, 1.0), N(4), N(5)).GetSafeNormal(), Hit, nullptr, nullptr, UDamageType::StaticClass());
		if (!Operator->IsDown())
		{
			Say(TEXT("nobody falls"));
		}
	}
	else if (What == TEXT("vault"))
	{
		if (!Operator->TryVault())
		{
			Say(TEXT("nobody can go over"));
		}
	}
	else if (What == TEXT("crouch")) { Operator->Crouch(); }
	else if (What == TEXT("stand")) { Operator->UnCrouch(); }
	else if (What == TEXT("aim")) { Operator->SetAiming(true); }
	else if (What == TEXT("hip")) { Operator->SetAiming(false); }
	else if (What == TEXT("lean")) { Operator->SetLeanInput(FMath::RoundToInt(N(3))); }
	else if (What == TEXT("reload")) { Operator->Weapon->Reload(); }
	else if (What == TEXT("melee")) { Operator->TryMelee(); }
	else if (What == TEXT("rope")) { Operator->SetRope(ABFRopeWall::Nearest(Operator->GetWorld(), Operator->GetActorLocation(), 300.f)); }
	else if (What == TEXT("free")) { Operator->SetRope(nullptr); }
	else if (What == TEXT("over")) { Operator->SetUpsideDown(N(3, 1.0) > 0.0); }
	else if (What == TEXT("push")) { Operator->LaunchCharacter(FVector(N(3), N(4), N(5)), true, true); }
	else
	{
		Say(TEXT("not a cue"));
	}
}

void UBFFilmSubsystem::MoveDrone(double Time)
{
	ACharacter* Moved = Drone;
	if (!Moved && !DronePath.IsEmpty() && Take->HasField(TEXT("owndrone")))
	{
		const APlayerController* Player = GetGameInstance()->GetFirstLocalPlayerController();
		Moved = Player ? Cast<ABFDrone>(Player->GetPawn()) : nullptr;
	}
	if (!Moved || DronePath.IsEmpty())
	{
		return;
	}
	const TArray<double> Now = DronePath.At(Time);
	const TArray<double> Soon = DronePath.At(Time + 0.05);
	UCharacterMovementComponent* Move = Moved->GetCharacterMovement();
	if (StageTime <= Step * 1.5 && Stage == EStage::Settle)
	{
		Moved->SetActorLocation(FVector(Now[0], Now[1], Now[2]), false, nullptr, ETeleportType::TeleportPhysics);
	}
	// what is missing to the path is made up little by little; the height is its own: steps, jumps
	const FVector Here = Moved->GetActorLocation();
	const FVector2D Along((Soon[0] - Now[0]) / 0.05, (Soon[1] - Now[1]) / 0.05);
	const FVector2D Off(Now[0] - Here.X, Now[1] - Here.Y);
	const FVector2D Way = Stage == EStage::Roll ? Along + Off * 6.0 : FVector2D::ZeroVector;
	Move->Velocity.X = Way.X;
	Move->Velocity.Y = Way.Y;
	if (Along.Size() > 20.0)
	{
		const double Yaw = FMath::RadiansToDegrees(FMath::Atan2(Along.Y, Along.X));
		const FRotator Turned = FMath::RInterpTo(Moved->GetActorRotation(), FRotator(0.0, Yaw, 0.0), static_cast<float>(Step), 14.f);
		Moved->SetActorRotation(Turned);
		if (AController* Mind = Moved->GetController())
		{
			Mind->SetControlRotation(FRotator(Now.IsValidIndex(3) ? Now[3] : 0.0, Turned.Yaw, 0.0));
		}
	}
}

void UBFFilmSubsystem::MoveCamera(double Time)
{
	UCameraComponent* Lens = Camera ? Camera->GetCameraComponent() : nullptr;
	if (!Lens)
	{
		return;
	}
	FVector Where = Camera->GetActorLocation();
	FRotator View = Camera->GetActorRotation();
	float Field = 60.f;
	AActor* Led = Drone ? static_cast<AActor*>(Drone.Get()) : Crew.Num() > 0 && Crew[0].Operator.IsValid() ? static_cast<AActor*>(Crew[0].Operator.Get()) : nullptr;
	if (const TArray<double> K = CameraKeys.At(Time); K.Num() >= 7)
	{
		Where = FVector(K[0], K[1], K[2]);
		View = FRotator(K[4], K[3], K[5]);
		Field = static_cast<float>(K[6]);
	}
	else if (const TArray<double> F = FollowKeys.At(Time); F.Num() >= 7 && Led)
	{
		// behind or beside something that moves: [forwards, right, up] of the camera, then of the point it looks at, and the lens
		const FRotator Heading(0.0, Led->GetActorRotation().Yaw, 0.0);
		FollowYaw = bFollowing ? FMath::RInterpTo(FollowYaw, Heading, static_cast<float>(Step), 3.2f) : Heading;
		const FVector Base = Led->GetActorLocation();
		const FVector Goal = Base + FollowYaw.RotateVector(FVector(F[0], F[1], F[2]));
		Where = bFollowing ? FMath::VInterpTo(Where, Goal, static_cast<float>(Step), 12.f) : Goal;
		View = (Base + FollowYaw.RotateVector(FVector(F[3], F[4], F[5])) - Where).Rotation();
		Field = static_cast<float>(F[6]);
		bFollowing = true;
	}
	const double T = Time + 11.0;
	if (Hand > 0.f)
	{
		Where += FVector(Waver(T, 1.0), Waver(T, 5.0), Waver(T, 9.0)) * 1.6 * Hand;
		View += FRotator(Waver(T, 13.0) * 0.55, Waver(T, 17.0) * 0.6, Waver(T, 21.0) * 0.45) * Hand;
	}
	if (Jolt > 0.001f)
	{
		Where += FVector(Waver(T * 9.0, 2.0), Waver(T * 9.0, 6.0), Waver(T * 9.0, 10.0)) * 5.0 * Jolt;
		View += FRotator(Waver(T * 10.0, 14.0) * 2.2, Waver(T * 10.0, 18.0) * 1.8, Waver(T * 10.0, 22.0) * 2.4) * Jolt;
		if (Stage == EStage::Roll)
		{
			Jolt *= FMath::Exp(-5.f * static_cast<float>(Step));
		}
	}
	Camera->SetActorLocationAndRotation(Where, View, false, nullptr, ETeleportType::TeleportPhysics);
	Lens->SetFieldOfView(Field);
	if (const TArray<double> D = Focus.At(Time); D.Num() >= 2 && D[0] > 0.0)
	{
		Lens->PostProcessSettings.bOverride_DepthOfFieldFocalDistance = true;
		Lens->PostProcessSettings.DepthOfFieldFocalDistance = static_cast<float>(D[0]);
		Lens->PostProcessSettings.bOverride_DepthOfFieldFstop = true;
		Lens->PostProcessSettings.DepthOfFieldFstop = static_cast<float>(D[1]);
		Lens->PostProcessSettings.bOverride_DepthOfFieldSensorWidth = true;
		Lens->PostProcessSettings.DepthOfFieldSensorWidth = 36.f;
	}
	if (const TArray<double> E = Exposure.At(Time); E.Num() >= 1)
	{
		// the exposure is the one of the script: no eye that gets used to the dark in the middle of a cut
		Lens->PostProcessSettings.bOverride_AutoExposureMinBrightness = true;
		Lens->PostProcessSettings.AutoExposureMinBrightness = static_cast<float>(E[0]);
		Lens->PostProcessSettings.bOverride_AutoExposureMaxBrightness = true;
		Lens->PostProcessSettings.AutoExposureMaxBrightness = static_cast<float>(E[0]);
	}
	if (Stage == EStage::Roll)
	{
		const APlayerController* Player = GetGameInstance()->GetFirstLocalPlayerController();
		const AActor* Eye = Player ? Player->GetViewTarget() : nullptr;
		const bool bOwn = Eye && Eye != Camera;
		const FVector At = bOwn ? Eye->GetActorLocation() : Where;
		const double Pace = Led ? Led->GetVelocity().Size() : 0.0;
		ViewLog += FString::Printf(TEXT("%s,%d,%.0f,%.0f,%.0f,%.1f,%.1f,%.0f\n"), *TakeName, Frame, At.X, At.Y, At.Z, bOwn ? Player->GetControlRotation().Yaw : View.Yaw, View.Pitch, Pace);
	}
}

void UBFFilmSubsystem::MoveFlakes()
{
	if (!Snow || Flakes.IsEmpty())
	{
		return;
	}
	const UWorld* World = GetGameInstance()->GetWorld();
	const APlayerController* Player = GetGameInstance()->GetFirstLocalPlayerController();
	const FVector Eye = Player && Player->GetViewTarget() ? Player->GetViewTarget()->GetActorLocation() : FVector::ZeroVector;
	const double Passed = Step * World->GetWorldSettings()->TimeDilation;
	TArray<FTransform> Now;
	TArray<FTransform> Before;
	Now.Reserve(Flakes.Num());
	Before.Reserve(Flakes.Num());
	for (FFlake& Flake : Flakes)
	{
		// the box goes with the camera, the flakes stay where they are in the world: who leaves on one side comes back on the other
		const FVector Was = Flake.Place;
		Flake.Phase += static_cast<float>(Passed);
		Flake.Place += (Flake.Drift + FVector(FMath::Sin(Flake.Phase * 1.3), FMath::Cos(Flake.Phase * 1.1), 0.0) * Flake.Drift.Size() * 0.35) * Passed;
		bool bJumped = false;
		for (int32 Axis = 0; Axis < 3; ++Axis)
		{
			const double Rel = Flake.Place[Axis] - Eye[Axis];
			if (FMath::Abs(Rel) > FlakeBox[Axis])
			{
				Flake.Place[Axis] = Eye[Axis] + FMath::Fmod(FMath::Fmod(Rel + FlakeBox[Axis], 2.0 * FlakeBox[Axis]) + 2.0 * FlakeBox[Axis], 2.0 * FlakeBox[Axis]) - FlakeBox[Axis];
				bJumped = true;
			}
		}
		// one that passes right in front of the lens would be a ball
		const FVector Size(Flake.Size / 100.0 * FMath::SmoothStep(50.0 * Flake.Size, 150.0 * Flake.Size, FVector::Dist(Flake.Place, Eye)));
		Now.Add(FTransform(FQuat::Identity, Flake.Place, Size));
		Before.Add(FTransform(FQuat::Identity, bJumped ? Flake.Place : Was, Size));
	}
	Snow->BatchUpdateInstancesTransforms(0, Now, Before, true, true, false);
}

// ---------------------------------------------------------------------------------------------
// what happens
// ---------------------------------------------------------------------------------------------
ABFWall* UBFFilmSubsystem::FindPanel(const FVector& Where, bool bBoards) const
{
	ABFWall* Best = nullptr;
	double Near = 250.0;
	for (TActorIterator<ABFWall> It(GetGameInstance()->GetWorld()); It; ++It)
	{
		const bool bIsBoards = It->IsBarricade() || It->Kind == EBFPanel::Hatch;
		const double Far = FVector::Dist(It->GetMiddle(), Where);
		if (bIsBoards == bBoards && Far < Near)
		{
			Near = Far;
			Best = *It;
		}
	}
	return Best;
}

void UBFFilmSubsystem::AddFlash(const FVector& Where, float Candelas, const FLinearColor& Color, float Radius, float Fade, double Time)
{
	AActor* Stand = GetGameInstance()->GetWorld()->SpawnActor<AActor>();
	UPointLightComponent* Light = NewObject<UPointLightComponent>(Stand);
	Stand->SetRootComponent(Light);
	Light->SetMobility(EComponentMobility::Movable);
	Light->SetIntensityUnits(ELightUnits::Candelas);
	Light->SetLightColor(Color);
	Light->SetAttenuationRadius(Radius);
	Light->SetSourceRadius(12.f);
	Light->SetIntensity(Candelas);
	Light->RegisterComponent();
	Stand->SetActorLocation(Where);
	FGlow Glow;
	Glow.Light = Light;
	Glow.Strength = Candelas;
	Glow.Start = Time;
	Glow.Fade = Fade;
	Glow.End = Time + 6.0 / FMath::Max(Fade, 0.1f);
	Glows.Add(Glow);
	Props.Add(Stand);
}

void UBFFilmSubsystem::ThrowPieces(const FVector& Where, const FVector& Way, float Size, int32 Count)
{
	const UBFGadgetLibrary* Library = UBFGadgetLibrary::Get();
	if (!Library || Library->BoardPieces.IsEmpty())
	{
		return;
	}
	UMaterialInterface* White = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	AActor* Stand = GetGameInstance()->GetWorld()->SpawnActor<AActor>();
	Stand->SetRootComponent(NewObject<USceneComponent>(Stand));
	Stand->GetRootComponent()->RegisterComponent();
	Props.Add(Stand);
	UMaterialInstanceDynamic* Plaster = UMaterialInstanceDynamic::Create(White, Stand);
	Plaster->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.5f, 0.48f, 0.44f));
	for (int32 i = 0; i < Count; ++i)
	{
		UStaticMeshComponent* Piece = NewObject<UStaticMeshComponent>(Stand);
		Piece->SetStaticMesh(Library->BoardPieces[FMath::RandHelper(Library->BoardPieces.Num())]);
		Piece->SetMobility(EComponentMobility::Movable);
		Piece->SetCanEverAffectNavigation(false);
		Piece->SetCollisionEnabled(ECollisionEnabled::PhysicsOnly);
		Piece->SetCollisionObjectType(ECC_PhysicsBody);
		Piece->SetCollisionResponseToAllChannels(ECR_Ignore);
		Piece->SetCollisionResponseToChannel(ECC_WorldStatic, ECR_Block);
		const bool bPlaster = i % 3 != 0;
		if (bPlaster)
		{
			for (int32 Slot = 0; Slot < Piece->GetNumMaterials(); ++Slot)
			{
				Piece->SetMaterial(Slot, Plaster);
			}
		}
		const float Scale = FMath::FRandRange(0.35f, 0.95f);
		const FVector Side = FVector::CrossProduct(Way, FVector::UpVector).GetSafeNormal();
		const FVector Place = Where + Side * FMath::FRandRange(-60.f, 60.f) * Size + FVector(0.f, 0.f, FMath::FRandRange(-85.f, 95.f)) + Way * FMath::FRandRange(12.f, 34.f);
		Piece->SetWorldTransform(FTransform(FRotator(FMath::FRandRange(-180.f, 180.f), FMath::FRandRange(-180.f, 180.f), FMath::FRandRange(-180.f, 180.f)), Place,
			FVector(Scale, Scale * FMath::FRandRange(0.6f, 1.2f), Scale * FMath::FRandRange(0.7f, 1.3f))));
		Piece->RegisterComponent();
		Piece->SetSimulatePhysics(true);
		Piece->SetMassOverrideInKg(NAME_None, 1.2f, true);
		Piece->AddImpulse(FMath::VRandCone(Way, 0.62f) * FMath::FRandRange(170.f, 820.f) + FVector(0.f, 0.f, FMath::FRandRange(0.f, 170.f)), NAME_None, true);
		Piece->AddAngularImpulseInDegrees(FMath::VRand() * FMath::FRandRange(100.f, 800.f), NAME_None, true);
	}
}

void UBFFilmSubsystem::RunCue(const FString& Command, double Time)
{
	UWorld* World = GetGameInstance()->GetWorld();
	APlayerController* Player = GetGameInstance()->GetFirstLocalPlayerController(World);
	TArray<FString> Part;
	Command.ParseIntoArrayWS(Part);
	if (Part.IsEmpty())
	{
		return;
	}
	const FString What = Part[0];
	auto N = [&Part](int32 Index, double Otherwise = 0.0) { return Part.IsValidIndex(Index) ? FCString::Atod(*Part[Index]) : Otherwise; };
	const FVector At(N(1), N(2), N(3));
	const FVector Way = FVector(N(4), N(5), N(6)).GetSafeNormal();
	Say(Command);

	if (What == TEXT("blast"))
	{
		// blast x y z radius hard dx dy dz [size]: the opening, and what comes out of it along (dx, dy, dz)
		const FVector Out = FVector(N(6), N(7), N(8)).GetSafeNormal();
		const int32 Walls = ABFWall::BlastAround(World, At, static_cast<float>(N(4, 55.0)), N(5) > 0.0);
		const float Size = static_cast<float>(N(9, 1.0));
		ABFImpactEffect::SpawnBlast(World, At, Out, Size);
		ThrowPieces(At, Out, Size, FMath::RoundToInt(26.f * Size));
		AddFlash(At + Out * 30.0, 9000.f * Size, FLinearColor(1.f, 0.62f, 0.3f), 1600.f * Size, 11.f, Time);
		Jolt = FMath::Max(Jolt, Size);
		Say(FString::Printf(TEXT("%d panels"), Walls));
	}
	else if (What == TEXT("beam"))
	{
		// beam x y z dx dy dz candelas: the light that comes through a hole
		AActor* Stand = World->SpawnActor<AActor>();
		USpotLightComponent* Light = NewObject<USpotLightComponent>(Stand);
		Stand->SetRootComponent(Light);
		Light->SetMobility(EComponentMobility::Movable);
		Light->SetIntensityUnits(ELightUnits::Candelas);
		Light->SetInnerConeAngle(0.7f);
		Light->SetOuterConeAngle(1.7f);
		Light->SetLightColor(FLinearColor(1.f, 0.8f, 0.56f));
		Light->SetAttenuationRadius(900.f);
		Light->SetVolumetricScatteringIntensity(10.f);
		Light->SetCastShadows(false);
		Light->SetIntensity(static_cast<float>(N(7, 500.0)));
		Light->RegisterComponent();
		Stand->SetActorLocationAndRotation(At, Way.Rotation());
		Props.Add(Stand);
	}
	else if (What == TEXT("puff"))
	{
		ABFImpactEffect::SpawnBlast(World, At, Way, static_cast<float>(N(7, 0.5)));
	}
	else if (What == TEXT("jolt"))
	{
		Jolt = FMath::Max(Jolt, static_cast<float>(N(1, 0.5)));
	}
	else if (What == TEXT("flash"))
	{
		// flash x y z candelas r g b radius fade
		AddFlash(At, static_cast<float>(N(4, 1000.0)), FLinearColor(N(5, 1.0), N(6, 0.7), N(7, 0.4)), static_cast<float>(N(8, 900.0)), static_cast<float>(N(9, 14.0)), Time);
	}
	else if (What == TEXT("break") || What == TEXT("putup") || What == TEXT("punch") || What == TEXT("steel") || What == TEXT("rise"))
	{
		// break / punch x y z dx dy dz; steel x y z tx ty tz (the side it stands on); rise x y z tx ty tz seconds
		const bool bBoards = What == TEXT("break") || What == TEXT("putup") || (Part.Num() > 8 && Part.Last() == TEXT("boards"));
		if (ABFWall* Wall = FindPanel(At, bBoards))
		{
			if (What == TEXT("break"))
			{
				Wall->BreakDown(Way);
				ABFImpactEffect::SpawnBlast(World, Wall->GetMiddle(), Way, static_cast<float>(N(7, 0.35)));
			}
			else if (What == TEXT("putup")) { Wall->PutUp(); }
			else if (What == TEXT("punch")) { Wall->Punch(At, Way); }
			else if (What == TEXT("steel")) { Wall->Reinforce(FVector(N(4), N(5), N(6))); }
			else
			{
				if (Wall->IsBarricade()) { Wall->Reset(); }
				Rises.Add({ Wall, FVector(N(4), N(5), N(6)), FMath::Max(0.0, Time), FMath::Max(0.05, N(7, 1.0)) });
			}
			Say(Wall->GetName());
		}
		else
		{
			Say(TEXT("no panel there"));
		}
	}
	else if (What == TEXT("glass"))
	{
		if (ABFBreakableGlass* Glass = Nearest<ABFBreakableGlass>(World, At))
		{
			Glass->Break(At, Way);
		}
	}
	else if (What == TEXT("door"))
	{
		if (ABFDoor* Door = Nearest<ABFDoor>(World, At))
		{
			Door->SetOpenState(static_cast<int32>(N(4, 1.0)));
		}
	}
	else if (What == TEXT("switch"))
	{
		if (ABFLightSwitch* Switch = Nearest<ABFLightSwitch>(World, At))
		{
			Switch->Interact(nullptr);
		}
	}
	else if (What == TEXT("lamps"))
	{
		// lamps x y z radius on(1) or off(0)
		for (TActorIterator<ABFLamp> It(World); It; ++It)
		{
			if (FVector::Dist(It->GetActorLocation(), At) < N(4, 500.0) && It->IsLightOn() != (N(5) > 0.0))
			{
				const bool bWas = It->IsLightOn();
				TWeakObjectPtr<ABFLamp> Weak = *It;
				Undo.Add([Weak, bWas] { if (Weak.IsValid()) { Weak->SetLightOn(bWas); } });
				It->SetLightOn(!bWas);
			}
		}
	}
	else if (What == TEXT("shot"))
	{
		// shot x y z dx dy dz [flash]: a rifle bullet from there, with all that the game makes of it
		for (TActorIterator<ABFCharacter> It(World); It; ++It)
		{
			if (It->Weapon && !It->IsDown())
			{
				It->Weapon->ShootAll(At, Way, static_cast<float>(N(8, 0.6)));
				break;
			}
		}
		if (N(7, 1.0) > 0.0)
		{
			AddFlash(At, 260.f, FLinearColor(1.f, 0.68f, 0.36f), 700.f, 60.f, Time);
			if (const UBFGadgetLibrary* Library = UBFGadgetLibrary::Get(); Library && Library->Shots.Num() > 0)
			{
				NoteSound(Library->Shots[FMath::RandHelper(Library->Shots.Num())], At, 1.f, FMath::FRandRange(0.96f, 1.04f), 9000.f);
			}
		}
	}
	else if (What == TEXT("bomb"))
	{
		if (ABFBomb* Bomb = Nearest<ABFBomb>(World, At))
		{
			for (TActorIterator<ABFBomb> It(World); It; ++It) { It->SetArmed(*It == Bomb, 0); }
		}
	}
	else if (What == TEXT("defuser"))
	{
		for (TActorIterator<ABFDefuser> It(World); It; ++It)
		{
			It->Plant(Nearest<ABFBomb>(World, At), nullptr);
		}
	}
	else if (What == TEXT("defused"))
	{
		for (TActorIterator<ABFDefuser> It(World); It; ++It)
		{
			It->Finish();
		}
	}
	else if (What == TEXT("hop") && Drone)
	{
		Drone->GetCharacterMovement()->Velocity.Z = N(1, 345.0);
		Drone->GetCharacterMovement()->SetMovementMode(MOVE_Falling);
	}
	else if (What == TEXT("wreck") && Drone)
	{
		UGameplayStatics::ApplyDamage(Drone, 100.f, nullptr, nullptr, nullptr);
	}
	else if (What == TEXT("pan"))
	{
		// pan x y z right up seconds: the security camera there turns, with its light on, as if somebody looked through it
		if (ABFSecurityCamera* Eye = Nearest<ABFSecurityCamera>(World, At))
		{
			Eye->AddWatcher(1);
			Undo.Add([Weak = TWeakObjectPtr<ABFSecurityCamera>(Eye)] { if (Weak.IsValid()) { Weak->AddWatcher(-1); } });
			Pans.Add({ Eye, static_cast<float>(N(4)), static_cast<float>(N(5)), Time + N(6, 1.0) });
		}
	}
	else if (What == TEXT("do"))
	{
		Direct(Part);
	}
	else if (What == TEXT("casing"))
	{
		ABFImpactEffect::SpawnCasing(World, FTransform(FRotator(FMath::FRandRange(-40.f, 40.f), FMath::FRandRange(0.f, 360.f), 0.f), At), FVector(N(4), N(5), N(6)));
	}
	else if (What == TEXT("exec") && Player)
	{
		Player->ConsoleCommand(Command.Mid(5), true);
	}
	else
	{
		Say(TEXT("not a cue"));
	}
}

void UBFFilmSubsystem::ApplyLook(const FJsonObject& Look)
{
	FPostProcessSettings& Film = Camera->GetCameraComponent()->PostProcessSettings;
	auto Set = [&Look](const TCHAR* Name, float& Value, double Otherwise)
	{
		Value = static_cast<float>(Number(Look, Name, Otherwise));
		return true;
	};
	Film.bOverride_AutoExposureBias = Set(TEXT("bias"), Film.AutoExposureBias, 0.0);
	Film.bOverride_VignetteIntensity = Set(TEXT("vignette"), Film.VignetteIntensity, 0.45);
	Film.bOverride_BloomIntensity = Set(TEXT("bloom"), Film.BloomIntensity, 0.75);
	Film.bOverride_FilmGrainIntensity = Set(TEXT("grain"), Film.FilmGrainIntensity, 0.0);
	Film.bOverride_SceneFringeIntensity = Set(TEXT("fringe"), Film.SceneFringeIntensity, 0.25);
	Film.bOverride_WhiteTemp = Set(TEXT("temp"), Film.WhiteTemp, 5200.0);
	Film.bOverride_MotionBlurAmount = Set(TEXT("blur"), Film.MotionBlurAmount, 0.5);
	Film.bOverride_MotionBlurTargetFPS = true;
	Film.MotionBlurTargetFPS = 0; // half of the time between two pictures, in slow motion too
	Film.bOverride_MotionBlurMax = true;
	Film.MotionBlurMax = 5.f;
	const float Contrast = static_cast<float>(Number(Look, TEXT("contrast"), 1.12));
	const float Colour = static_cast<float>(Number(Look, TEXT("saturation"), 0.95));
	Film.bOverride_ColorContrast = true;
	Film.ColorContrast = FVector4(Contrast, Contrast, Contrast, 1.0);
	Film.bOverride_ColorSaturation = true;
	Film.ColorSaturation = FVector4(Colour, Colour, Colour, 1.0);
	// cold in the shade, warm in the light
	const double Split = Number(Look, TEXT("split"), 0.06);
	Film.bOverride_ColorGainShadows = true;
	Film.ColorGainShadows = FVector4(1.0 - Split, 1.0, 1.0 + Split * 1.6, 1.0);
	Film.bOverride_ColorGainHighlights = true;
	Film.ColorGainHighlights = FVector4(1.0 + Split * 0.6, 1.0, 1.0 - Split * 0.6, 1.0);
	// a film has darker corners than a game: less light lifted out of the shade
	Film.bOverride_LocalExposureShadowContrastScale = Set(TEXT("shade"), Film.LocalExposureShadowContrastScale, 0.8);
	Film.bOverride_LocalExposureHighlightContrastScale = Set(TEXT("lights"), Film.LocalExposureHighlightContrastScale, 0.7);
}
