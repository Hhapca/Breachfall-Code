#include "Player/BFMenuPlayerController.h"

#include "Breachfall.h"
#include "Camera/CameraActor.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Game/BFGameUserSettings.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetSystemLibrary.h"
#include "UI/SBFMainMenu.h"
#include "UI/SBFMenuFilm.h"
#include "UI/SBFPauseMenu.h"
#include "World/BFLobbyOperator.h"

namespace BFMenuView
{
	const FName LobbyCamera(TEXT("BFLobbyCamera"));
	constexpr float BlendSeconds = 0.55f;
	/** Frames a second while only the film and the menu are drawn: two for each picture of the film. */
	constexpr float FilmFrames = 120.f;
}

ABFMenuPlayerController::ABFMenuPlayerController()
{
	bShowMouseCursor = true;
	bAutoManageActiveCameraTarget = false;
}

void ABFMenuPlayerController::BeginPlay()
{
	Super::BeginPlay();
	if (!IsLocalController())
	{
		return;
	}
	GAreScreenMessagesEnabled = GAreScreenMessagesEnabled && GIsEditor; // the engine's notes to developers stay off the game
	if (AActor* Camera = FindCamera(BFMenuView::LobbyCamera))
	{
		SetViewTarget(Camera);
	}
	ShowMenu();
	if (const UBFGameUserSettings* GameSettings = UBFGameUserSettings::Get())
	{
		GameSettings->ApplyAudio();
	}
}

void ABFMenuPlayerController::PlayerTick(float DeltaTime)
{
	Super::PlayerTick(DeltaTime);
	if (!Film.IsValid())
	{
		return;
	}
	// a fixed camera that photographs the scene without the interface (tools/screenshot.ps1) wants the scene
	const AActor* Target = GetViewTarget();
	const bool bPhotographed = Target && Target->ActorHasTag(TEXT("BFShot")) && !Target->ActorHasTag(TEXT("UI"));
	Film->SetShown(Focused == INDEX_NONE && !bPhotographed);
	SetSceneHidden(Film->IsCovering());
}

void ABFMenuPlayerController::SetSceneHidden(bool bHide)
{
	if (UGameViewportClient* Viewport = GetWorld() ? GetWorld()->GetGameViewport() : nullptr)
	{
		Viewport->bDisableWorldRendering = bHide;
	}
	const UBFGameUserSettings* GameSettings = UBFGameUserSettings::Get();
	if (!GEngine || !GameSettings || (!bHide && !bSceneHidden))
	{
		return;
	}
	bSceneHidden = bHide;
	const float Chosen = GameSettings->GetFrameRateLimit(); // 0: no limit
	const float Wanted = bHide && (Chosen <= 0.f || Chosen > BFMenuView::FilmFrames) ? BFMenuView::FilmFrames : Chosen;
	if (!FMath::IsNearlyEqual(GEngine->GetMaxFPS(), Wanted))
	{
		GEngine->SetMaxFPS(Wanted);
	}
}

bool ABFMenuPlayerController::IsSquadBehindMenu() const
{
	return !Film.IsValid() || Film->HasFailed();
}

void ABFMenuPlayerController::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	SetSceneHidden(false); // the viewport is the same for the mission: it has to draw it
	if (UGameViewportClient* Viewport = GetWorld() ? GetWorld()->GetGameViewport() : nullptr)
	{
		if (Film.IsValid())
		{
			Viewport->RemoveViewportWidgetContent(Film.ToSharedRef());
		}
		if (Settings.IsValid())
		{
			Viewport->RemoveViewportWidgetContent(Settings.ToSharedRef());
		}
		if (Menu.IsValid())
		{
			Viewport->RemoveViewportWidgetContent(Menu.ToSharedRef());
		}
	}
	Settings.Reset();
	Menu.Reset();
	Film.Reset();
	Super::EndPlay(EndPlayReason);
}

AActor* ABFMenuPlayerController::FindCamera(FName Tag) const
{
	for (TActorIterator<ACameraActor> It(GetWorld()); It; ++It)
	{
		if (It->ActorHasTag(Tag))
		{
			return *It;
		}
	}
	return nullptr;
}

void ABFMenuPlayerController::FocusOperator(int32 Index)
{
	Focused = Index;
	AActor* Camera = nullptr;
	if (Squad.IsValidIndex(Index) && Squad[Index].IsValid())
	{
		Camera = FindCamera(FName(*FString::Printf(TEXT("BFOperatorCamera_%d"), Squad[Index]->SquadSlot)));
	}
	if (!Camera)
	{
		Camera = FindCamera(BFMenuView::LobbyCamera);
	}
	if (Camera)
	{
		SetViewTargetWithBlend(Camera, BFMenuView::BlendSeconds, VTBlend_EaseInOut, 2.5f);
	}
}

void ABFMenuPlayerController::ShowMenu()
{
	UGameViewportClient* Viewport = GetWorld() ? GetWorld()->GetGameViewport() : nullptr;
	if (!Viewport || Menu.IsValid())
	{
		return;
	}

	TArray<ABFLobbyOperator*> Found;
	for (TActorIterator<ABFLobbyOperator> It(GetWorld()); It; ++It)
	{
		Found.Add(*It);
	}
	Found.Sort([](const ABFLobbyOperator& A, const ABFLobbyOperator& B) { return A.SquadSlot < B.SquadSlot; });
	Squad.Reset();
	for (ABFLobbyOperator* Operator : Found)
	{
		Squad.Add(Operator);
	}

	SAssignNew(Film, SBFMenuFilm);
	Viewport->AddViewportWidgetContent(Film.ToSharedRef(), 5);
	SetSceneHidden(Film->IsCovering()); // from the first frame

	SAssignNew(Menu, SBFMainMenu)
		.Owner(TWeakObjectPtr<APlayerController>(this))
		.Squad(Squad)
		.SquadInView(TAttribute<bool>::CreateWeakLambda(this, [this]() { return IsSquadBehindMenu(); }))
		.OnDeploy(FSimpleDelegate::CreateUObject(this, &ABFMenuPlayerController::Deploy))
		.OnSettings(FSimpleDelegate::CreateUObject(this, &ABFMenuPlayerController::OpenSettings))
		.OnFocusOperator(FBFFocusOperator::CreateUObject(this, &ABFMenuPlayerController::FocusOperator));
	Viewport->AddViewportWidgetContent(Menu.ToSharedRef(), 10);
	FocusTopWidget();
}

void ABFMenuPlayerController::Deploy()
{
	if (UBFGameUserSettings* GameSettings = UBFGameUserSettings::Get())
	{
		GameSettings->SaveSettings();
	}
	// the side, the rules of the kind of match chosen and its choices; every round starts with the choices of the
	// operators, the objective and the way in
	const FString Options = Menu.IsValid() ? Menu->GetDeployOptions() : TEXT("Side=Random?Mode=Ranked?Pick=1");
	const FString Map = Menu.IsValid() ? Menu->GetDeployMap() : DeployMap;
	UE_LOG(LogBreachfall, Display, TEXT("Menu: deploying to %s with %s"), *Map, *Options);
	UGameplayStatics::OpenLevel(this, FName(*Map), true, Options);
}

void ABFMenuPlayerController::OpenSettings()
{
	UGameViewportClient* Viewport = GetWorld() ? GetWorld()->GetGameViewport() : nullptr;
	if (!Viewport || Settings.IsValid())
	{
		return;
	}
	SAssignNew(Settings, SBFPauseMenu)
		.InLobby(true)
		.OnResume(FSimpleDelegate::CreateUObject(this, &ABFMenuPlayerController::CloseSettings))
		.OnQuit(FSimpleDelegate::CreateUObject(this, &ABFMenuPlayerController::QuitToDesktop));
	Viewport->AddViewportWidgetContent(Settings.ToSharedRef(), 20);
	// the settings page replaces the menu (top bar, tiles, name plates): only the film stays behind it
	if (Menu.IsValid())
	{
		Menu->SetVisibility(EVisibility::Collapsed);
	}
	FocusTopWidget();
}

void ABFMenuPlayerController::CloseSettings()
{
	if (!Settings.IsValid())
	{
		return;
	}
	if (UGameViewportClient* Viewport = GetWorld() ? GetWorld()->GetGameViewport() : nullptr)
	{
		Viewport->RemoveViewportWidgetContent(Settings.ToSharedRef());
	}
	Settings.Reset();
	if (Menu.IsValid())
	{
		Menu->SetVisibility(EVisibility::Visible);
	}
	if (UBFGameUserSettings* GameSettings = UBFGameUserSettings::Get())
	{
		GameSettings->SaveSettings();
	}
	FocusTopWidget();
}

void ABFMenuPlayerController::BFMenuSettings(int32 bOpen)
{
	if (bOpen != 0)
	{
		OpenSettings();
	}
	else
	{
		CloseSettings();
	}
}

void ABFMenuPlayerController::BFMenuOption(int32 Index)
{
	OpenSettings();
	if (Settings.IsValid())
	{
		Settings->SelectOption(Index);
	}
}

void ABFMenuPlayerController::BFMenuTab(int32 Index)
{
	CloseSettings();
	if (Menu.IsValid())
	{
		Menu->SelectTab(Index);
	}
}

void ABFMenuPlayerController::BFMenuOperator(int32 Index)
{
	BFMenuTab(SBFMainMenu::Tab_Operators);
	if (Menu.IsValid())
	{
		Menu->SelectOperator(Index);
	}
}

void ABFMenuPlayerController::QuitToDesktop()
{
	if (UBFGameUserSettings* GameSettings = UBFGameUserSettings::Get())
	{
		GameSettings->SaveSettings();
	}
	UKismetSystemLibrary::QuitGame(this, this, EQuitPreference::Quit, false);
}

void ABFMenuPlayerController::FocusTopWidget()
{
	FInputModeUIOnly Mode;
	if (Settings.IsValid())
	{
		Mode.SetWidgetToFocus(Settings);
	}
	else if (Menu.IsValid())
	{
		Mode.SetWidgetToFocus(Menu);
	}
	Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
	SetInputMode(Mode);
	SetShowMouseCursor(true);
}
