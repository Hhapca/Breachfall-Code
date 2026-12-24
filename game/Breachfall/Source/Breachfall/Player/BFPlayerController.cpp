#include "Player/BFPlayerController.h"

#include "Camera/PlayerCameraManager.h"
#include "Comms/BFCommsTool.h"
#include "Comms/BFWatchTool.h"
#include "Engine/DamageEvents.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "EnhancedInputComponent.h"
#include "Camera/CameraActor.h"
#include "EngineUtils.h"
#include "Framework/Application/SlateApplication.h"
#include "Game/BFCareer.h"
#include "Game/BFGameMode.h"
#include "Game/BFPlayerState.h"
#include "Game/BFGameUserSettings.h"
#include "Game/BFMatchState.h"
#include "Gadgets/BFGadgetLibrary.h"
#include "Gadgets/BFObservationTool.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Player/BFCharacter.h"
#include "TimerManager.h"
#include "Weapons/BFWeaponCatalog.h"
#include "Weapons/BFWeaponComponent.h"
#include "GameFramework/Pawn.h"
#include "UI/SBFHud.h"
#include "UI/SBFPauseMenu.h"
#include "UI/SBFPickScreen.h"
#include "Weapons/BFImpactEffect.h"
#include "World/BFBreakableGlass.h"
#include "World/BFWall.h"
#include "Breachfall.h"

#define LOCTEXT_NAMESPACE "BFPlayerController"

ABFPlayerController::ABFPlayerController()
{
	bShowMouseCursor = false;
	ObservationTool = CreateDefaultSubobject<UBFObservationTool>(TEXT("ObservationTool"));
	CommsTool = CreateDefaultSubobject<UBFCommsTool>(TEXT("CommsTool"));
	WatchTool = CreateDefaultSubobject<UBFWatchTool>(TEXT("WatchTool"));
}

void ABFPlayerController::SetupInputComponent()
{
	Super::SetupInputComponent();
	ObservationTool->BindKeys(Cast<UEnhancedInputComponent>(InputComponent));
}

// ---------------------------------------------------------------------------------------------
// messages
// ---------------------------------------------------------------------------------------------
void ABFPlayerController::ShowNotice(const FText& Text, EBFNotice Tone)
{
	Notice = Text;
	NoticeTone = Tone;
	NoticeTime = GetWorld()->GetTimeSeconds();
}

float ABFPlayerController::GetNoticeAge() const
{
	return static_cast<float>(GetWorld()->GetTimeSeconds() - NoticeTime);
}

void ABFPlayerController::Client_Identified_Implementation()
{
	IdentifiedTime = GetWorld()->GetTimeSeconds();
	ShowNotice(LOCTEXT("Identified", "SEI STATO IDENTIFICATO"), EBFNotice::Alert);
	if (const UBFGadgetLibrary* Library = UBFGadgetLibrary::Get())
	{
		UBFGadgetLibrary::Play2D(this, Library->Alert, 0.7f);
	}
}

void ABFPlayerController::Client_Notice_Implementation(const FText& Text, EBFNotice Tone)
{
	ShowNotice(Text, Tone);
	if (const UBFGadgetLibrary* Library = UBFGadgetLibrary::Get())
	{
		UBFGadgetLibrary::Play2D(this, Tone == EBFNotice::Alert ? Library->Alert : Library->PhaseStart, Tone == EBFNotice::Alert ? 0.6f : 0.45f);
	}
}

// ---------------------------------------------------------------------------------------------
// the choices before a round
// ---------------------------------------------------------------------------------------------
void ABFPlayerController::PickOperator(FName Callsign) { Server_PickOperator(Callsign); }
void ABFPlayerController::PickWeapon(int32 Weapon) { Server_PickWeapon(Weapon); }
void ABFPlayerController::PickSite(int32 Site) { Server_PickSite(Site); }
void ABFPlayerController::PickEntry(int32 Entry) { Server_PickEntry(Entry); }
void ABFPlayerController::PickCarrier() { Server_PickCarrier(); }
void ABFPlayerController::PickReady() { Server_PickReady(); }
void ABFPlayerController::PickBan(FName Callsign, bool bLock) { Server_PickBan(Callsign, bLock); }

void ABFPlayerController::Server_PickBan_Implementation(FName Callsign, bool bLock)
{
	if (ABFGameMode* Mode = GetWorld()->GetAuthGameMode<ABFGameMode>())
	{
		Mode->ChooseBan(this, Callsign, bLock);
	}
}

void ABFPlayerController::Server_PickOperator_Implementation(FName Callsign)
{
	if (ABFGameMode* Mode = GetWorld()->GetAuthGameMode<ABFGameMode>())
	{
		Mode->Choose(this, Callsign);
	}
}

void ABFPlayerController::Server_PickWeapon_Implementation(int32 Weapon)
{
	if (ABFGameMode* Mode = GetWorld()->GetAuthGameMode<ABFGameMode>())
	{
		Mode->ChooseWeapon(this, Weapon);
	}
}

void ABFPlayerController::BFWeapon(const FString& Weapon)
{
	Server_Weapon(FName(*Weapon));
}

void ABFPlayerController::Server_Weapon_Implementation(FName Weapon)
{
#if !UE_BUILD_SHIPPING
	const ABFCharacter* Operator = Cast<ABFCharacter>(GetPawn());
	if (Operator && BFWeaponCatalog::Find(Weapon))
	{
		Operator->Weapon->Give(Weapon, BFWeaponCatalog::Pistol(Operator->GetCallsign()));
	}
#endif
}

void ABFPlayerController::Server_PickSite_Implementation(int32 Site)
{
	if (ABFGameMode* Mode = GetWorld()->GetAuthGameMode<ABFGameMode>())
	{
		Mode->ChooseSite(this, Site);
	}
}

void ABFPlayerController::Server_PickEntry_Implementation(int32 Entry)
{
	if (ABFGameMode* Mode = GetWorld()->GetAuthGameMode<ABFGameMode>())
	{
		Mode->ChooseEntry(this, Entry);
	}
}

void ABFPlayerController::Server_PickCarrier_Implementation()
{
	if (ABFGameMode* Mode = GetWorld()->GetAuthGameMode<ABFGameMode>())
	{
		Mode->ChooseDefuserCarrier(this);
	}
}

void ABFPlayerController::Server_PickReady_Implementation()
{
	if (ABFGameMode* Mode = GetWorld()->GetAuthGameMode<ABFGameMode>())
	{
		Mode->LockIn(this);
	}
}

void ABFPlayerController::BFPick(int32 Operator)
{
	const ABFPlayerState* Me = GetPlayerState<ABFPlayerState>();
	if (Operator < 0)
	{
		PickReady();
	}
	else if (Me && ABFGameMode::GetOperators(Me->GetSide()).IsValidIndex(Operator))
	{
		PickOperator(ABFGameMode::GetOperators(Me->GetSide())[Operator]);
	}
}

void ABFPlayerController::BFScoreboard(int32 bShow)
{
	bScoreboardForced = bShow != 0;
}

void ABFPlayerController::UpdatePickScreen()
{
	const ABFMatchState* Match = ABFMatchState::Get(this);
	const ABFPlayerState* Me = GetPlayerState<ABFPlayerState>();
	const bool bWanted = Match && Me && (Match->GetPhase() == EBFPhase::Picking || Match->GetPhase() == EBFPhase::Banning) && Me->GetSide() != EBFSide::None;
	if (bWanted && !PickScreen.IsValid())
	{
		OpenPickScreen();
	}
	else if (!bWanted && PickScreen.IsValid())
	{
		ClosePickScreen();
	}
	if (bWanted && !PauseMenu.IsValid() && FSlateApplication::IsInitialized() && !PickScreen->HasKeyboardFocus())
	{
		FSlateApplication::Get().SetKeyboardFocus(PickScreen, EFocusCause::SetDirectly);
	}
}

void ABFPlayerController::OpenPickScreen()
{
	UGameViewportClient* Viewport = GetWorld() ? GetWorld()->GetGameViewport() : nullptr;
	if (!Viewport)
	{
		return;
	}
	SAssignNew(PickScreen, SBFPickScreen).Owner(TWeakObjectPtr<ABFPlayerController>(this));
	Viewport->AddViewportWidgetContent(PickScreen.ToSharedRef(), 8);
	FInputModeUIOnly Mode;
	Mode.SetWidgetToFocus(PickScreen);
	Mode.SetLockMouseToViewportBehavior(EMouseLockMode::LockAlways);
	SetInputMode(Mode);
	bShowMouseCursor = true;
	// the house from outside while the round is prepared (a camera of the map tagged BFPick, or the first picture of the tests)
	ACameraActor* View = nullptr;
	for (TActorIterator<ACameraActor> It(GetWorld()); It; ++It)
	{
		if (It->ActorHasTag(TEXT("BFPick")) || (!View && It->ActorHasTag(TEXT("01_exterior"))))
		{
			View = *It;
		}
	}
	if (View)
	{
		SetViewTargetWithBlend(View, 0.f);
	}
}

void ABFPlayerController::ClosePickScreen()
{
	if (UGameViewportClient* Viewport = GetWorld() ? GetWorld()->GetGameViewport() : nullptr)
	{
		Viewport->RemoveViewportWidgetContent(PickScreen.ToSharedRef());
	}
	PickScreen.Reset();
	if (!PauseMenu.IsValid())
	{
		SetInputMode(FInputModeGameOnly());
		bShowMouseCursor = false;
	}
}

void ABFPlayerController::PlayerTick(float DeltaTime)
{
	Super::PlayerTick(DeltaTime);
	if (!IsLocalController())
	{
		return;
	}
	bScoreboard = bScoreboardForced || (!PauseMenu.IsValid() && IsInputKeyDown(EKeys::Tab));
	UpdatePickScreen();
	const ABFMatchState* Match = ABFMatchState::Get(this);
	if (Match && Match->IsRanked() && Match->GetPhase() == EBFPhase::Ended && !bCareerRecorded)
	{
		RecordCareer(false);
	}
}

void ABFPlayerController::RecordCareer(bool bAbandoned)
{
	const ABFMatchState* Match = ABFMatchState::Get(this);
	const ABFPlayerState* Me = GetPlayerState<ABFPlayerState>();
	if (bCareerRecorded || !Match || !Me || !Match->IsRanked() || Match->GetRound() <= 0 || !IsLocalController())
	{
		return;
	}
	UBFCareer* Career = UBFCareer::Load();
	if (!Career)
	{
		return;
	}
	bCareerRecorded = true;
	bCareerPlacement = !Career->IsPlaced();
	CareerBefore = Career->Points;
	const int32 MyTeam = Me->GetTeam();
	const bool bWon = !bAbandoned && Match->GetMatchWinner() == MyTeam;
	CareerChange = Career->Record(bWon, bAbandoned, Match->GetScore(MyTeam), Match->GetScore(1 - MyTeam), Me->GetKills(), Me->GetDeaths(), Me->GetAssists());
	CareerPlacement = Career->Placement;
}

float ABFPlayerController::GetIdentifiedAge() const
{
	return static_cast<float>(GetWorld()->GetTimeSeconds() - IdentifiedTime);
}

void ABFPlayerController::ConfirmPlayAgain()
{
	const ABFMatchState* Match = ABFMatchState::Get(this);
	if (Match && Match->GetPhase() == EBFPhase::Ended)
	{
		Server_PlayAgain();
	}
}

void ABFPlayerController::Server_PlayAgain_Implementation()
{
	if (ABFGameMode* Mode = GetWorld()->GetAuthGameMode<ABFGameMode>())
	{
		Mode->PlayAgain();
	}
}

void ABFPlayerController::BeginPlay()
{
	Super::BeginPlay();

	if (IsLocalController())
	{
		GAreScreenMessagesEnabled = GAreScreenMessagesEnabled && GIsEditor; // the engine's notes to developers stay off the game
		SetInputMode(FInputModeGameOnly());
		if (PlayerCameraManager)
		{
			PlayerCameraManager->ViewPitchMin = -85.f;
			PlayerCameraManager->ViewPitchMax = 85.f;
		}
		if (const UBFGameUserSettings* Settings = UBFGameUserSettings::Get())
		{
			Settings->ApplyAudio();
		}
		if (UGameViewportClient* Viewport = GetWorld() ? GetWorld()->GetGameViewport() : nullptr)
		{
			SAssignNew(Hud, SBFHud).Owner(TWeakObjectPtr<APlayerController>(this));
			Viewport->AddViewportWidgetContent(Hud.ToSharedRef(), 5);
		}
		ABFImpactEffect::WarmUp(GetWorld());
	}
}

void ABFPlayerController::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (EndPlayReason == EEndPlayReason::Quit)
	{
		RecordCareer(true); // the window closed in the middle of a ranked match
	}
	if (UGameViewportClient* Viewport = GetWorld() ? GetWorld()->GetGameViewport() : nullptr)
	{
		if (PauseMenu.IsValid())
		{
			Viewport->RemoveViewportWidgetContent(PauseMenu.ToSharedRef());
		}
		if (PickScreen.IsValid())
		{
			Viewport->RemoveViewportWidgetContent(PickScreen.ToSharedRef());
		}
		if (Hud.IsValid())
		{
			Viewport->RemoveViewportWidgetContent(Hud.ToSharedRef());
		}
	}
	PauseMenu.Reset();
	PickScreen.Reset();
	Hud.Reset();
	Super::EndPlay(EndPlayReason);
}

void ABFPlayerController::TogglePauseMenu()
{
	if (PauseMenu.IsValid())
	{
		ClosePauseMenu();
	}
	else
	{
		OpenPauseMenu();
	}
}

void ABFPlayerController::OpenPauseMenu()
{
	UGameViewportClient* Viewport = GetWorld() ? GetWorld()->GetGameViewport() : nullptr;
	if (!IsLocalController() || PauseMenu.IsValid() || !Viewport)
	{
		return;
	}
	const ABFMatchState* Match = ABFMatchState::Get(this);
	const bool bRankedOn = Match && Match->IsRanked() && Match->GetPhase() != EBFPhase::Ended && !bCareerRecorded;
	SAssignNew(PauseMenu, SBFPauseMenu)
		.InLobby(false)
		.Warning(bRankedOn ? LOCTEXT("LeaveRanked", "USCIRE ORA DALLA CLASSIFICATA CONTA COME SCONFITTA") : FText::GetEmpty())
		.OnResume(FSimpleDelegate::CreateUObject(this, &ABFPlayerController::ClosePauseMenu))
		.OnReturnToBase(FSimpleDelegate::CreateUObject(this, &ABFPlayerController::ReturnToBase))
		.OnQuit(FSimpleDelegate::CreateUObject(this, &ABFPlayerController::QuitToDesktop));
	Viewport->AddViewportWidgetContent(PauseMenu.ToSharedRef(), 50);

	FInputModeUIOnly Mode;
	Mode.SetWidgetToFocus(PauseMenu);
	Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
	SetInputMode(Mode);
	SetShowMouseCursor(true);
	if (GetNetMode() == NM_Standalone)
	{
		SetPause(true);
	}
}

void ABFPlayerController::ClosePauseMenu()
{
	if (!PauseMenu.IsValid())
	{
		return;
	}
	if (UGameViewportClient* Viewport = GetWorld() ? GetWorld()->GetGameViewport() : nullptr)
	{
		Viewport->RemoveViewportWidgetContent(PauseMenu.ToSharedRef());
	}
	PauseMenu.Reset();

	if (PickScreen.IsValid())
	{
		FInputModeUIOnly Mode;
		Mode.SetWidgetToFocus(PickScreen);
		SetInputMode(Mode);
		SetShowMouseCursor(true);
	}
	else
	{
		SetInputMode(FInputModeGameOnly());
		SetShowMouseCursor(false);
	}
	if (IsPaused())
	{
		SetPause(false);
	}
	if (UBFGameUserSettings* Settings = UBFGameUserSettings::Get())
	{
		Settings->SaveSettings();
	}
}

void ABFPlayerController::BFPauseMenu(int32 bOpen)
{
	if (bOpen != 0)
	{
		OpenPauseMenu();
	}
	else
	{
		ClosePauseMenu();
	}
}

void ABFPlayerController::BFGoTo(float X, float Y, float Yaw, float Pitch)
{
	ClosePauseMenu();
	if (APawn* Operator = GetPawn())
	{
		Operator->TeleportTo(FVector(X, Y, Operator->GetActorLocation().Z), FRotator(0.f, Yaw, 0.f));
		SetControlRotation(FRotator(Pitch, Yaw, 0.f));
	}
}

void ABFPlayerController::BFPlace(float X, float Y, float Z, float Yaw, float Pitch)
{
	ClosePauseMenu();
	if (APawn* Driven = GetPawn())
	{
		Driven->TeleportTo(FVector(X, Y, Z), FRotator(0.f, Yaw, 0.f), false, true);
		SetControlRotation(FRotator(Pitch, Yaw, 0.f));
	}
}

void ABFPlayerController::BFPing()
{
	CommsTool->RequestPing();
}

void ABFPlayerController::BFSay(int32 Phrase)
{
	CommsTool->RequestSay(Phrase);
}

void ABFPlayerController::BFWheel(int32 bOpen)
{
	if (bOpen != 0)
	{
		CommsTool->OpenWheel();
		CommsTool->MoveWheel(FVector2D(5.0, -5.0));
	}
	else
	{
		CommsTool->CloseWheel();
	}
}

void ABFPlayerController::BFOut()
{
	Server_Out();
}

void ABFPlayerController::Server_Out_Implementation()
{
	ABFCharacter* Own = Cast<ABFCharacter>(GetPawn());
	ABFCharacter* Nearest = nullptr;
	for (TActorIterator<ABFCharacter> It(GetWorld()); It && Own; ++It)
	{
		if (It->GetSide() == BFMatch::Opponent(Own->GetSide()) && !It->IsDown()
			&& (!Nearest || FVector::Dist(It->GetActorLocation(), Own->GetActorLocation()) < FVector::Dist(Nearest->GetActorLocation(), Own->GetActorLocation())))
		{
			Nearest = *It;
		}
	}
	if (Nearest)
	{
		Own->TakeDamage(1000.f, FDamageEvent(), Nearest->GetController(), Nearest);
	}
}

void ABFPlayerController::BFClock(float Seconds)
{
	if (ABFGameMode* Mode = GetWorld()->GetAuthGameMode<ABFGameMode>())
	{
		Mode->SetTimeLeft(Seconds);
	}
}

void ABFPlayerController::BFBots(int32 bMove)
{
	if (ABFGameMode* Mode = GetWorld()->GetAuthGameMode<ABFGameMode>())
	{
		Mode->bFreezeBots = bMove == 0;
	}
}

void ABFPlayerController::BFHurt(float Damage)
{
	AActor* Device = GetObservationTool() ? GetObservationTool()->GetDevice() : nullptr;
	if (AActor* Target = Device ? Device : GetPawn())
	{
		UGameplayStatics::ApplyDamage(Target, Damage, nullptr, nullptr, nullptr);
	}
}

void ABFPlayerController::BFBlast(float Radius, int32 Hard)
{
	FVector Start;
	FRotator View;
	GetPlayerViewPoint(Start, View);
	Server_Blast(Start, View.Vector(), Radius, Hard != 0);
}

void ABFPlayerController::Server_Blast_Implementation(FVector_NetQuantize Start, FVector_NetQuantizeNormal Direction, float Radius, bool bHard)
{
	FHitResult Hit;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(BFBlast), true, GetPawn());
	if (!GetWorld()->LineTraceSingleByChannel(Hit, Start, Start + FVector(Direction) * 800.f, ECC_Visibility, Params))
	{
		return;
	}
	const int32 Walls = ABFWall::BlastAround(GetWorld(), Hit.ImpactPoint, Radius, bHard);
	// whoever is close is hurt too (not the player who set it off): out at once if it takes all the health
	const int32 Hurt = ABFCharacter::BlastAround(GetWorld(), Hit.ImpactPoint, FMath::Max(150.f, Radius * 3.f), 160.f, this, GetPawn());
	UE_LOG(LogBreachfall, Log, TEXT("BFBlast: %d wall sections, %d operators at %s"), Walls, Hurt, *Hit.ImpactPoint.ToCompactString());
}

void ABFPlayerController::BFPanel(int32 What, float Amount)
{
	FVector Start;
	FRotator View;
	GetPlayerViewPoint(Start, View);
	Server_Panel(Start, View.Vector(), What, Amount);
}

void ABFPlayerController::Server_Panel_Implementation(FVector_NetQuantize Start, FVector_NetQuantizeNormal Direction, int32 What, float Amount)
{
	// the panel whose face the look meets first, whether something of it is there or not
	ABFWall* Best = nullptr;
	double Nearest = 700.0;
	for (TActorIterator<ABFWall> It(GetWorld()); It; ++It)
	{
		const FVector P = It->GetActorTransform().InverseTransformPosition(Start);
		const FVector D = It->GetActorTransform().InverseTransformVectorNoScale(FVector(Direction));
		const double Far = FMath::Abs(D.X) > 0.02 ? -P.X / D.X : -1.0;
		const FVector At = P + D * Far;
		if (Far > 0.0 && Far < Nearest && FMath::Abs(At.Y) < It->Width * 0.5 && At.Z > 0.0 && At.Z < It->Height)
		{
			Nearest = Far;
			Best = *It;
		}
	}
	FHitResult Hit;
	const FCollisionQueryParams Params(SCENE_QUERY_STAT(BFPanel), true, GetPawn());
	if (What == 5 && GetWorld()->LineTraceSingleByChannel(Hit, Start, FVector(Start) + FVector(Direction) * 700.0, BFCollision::Projectile, Params))
	{
		UE_LOG(LogBreachfall, Log, TEXT("BFPanel 5: %s"), *GetNameSafe(Hit.GetActor()));
		if (ABFBreakableGlass* Glass = Cast<ABFBreakableGlass>(Hit.GetActor()))
		{
			Glass->Break(Hit.ImpactPoint, FVector(Direction));
		}
		return;
	}
	if (!Best)
	{
		UE_LOG(LogBreachfall, Warning, TEXT("BFPanel: nothing in front"));
		return;
	}
	const FVector Point = FVector(Start) + FVector(Direction) * (Nearest - Best->Thickness * 0.5);
	switch (What)
	{
	case 0: Best->Reset(); break;
	case 1: Best->IsBarricade() ? Best->PutUp() : Best->Reinforce(Start); break;
	case 2: Best->Punch(Point, FVector(Direction)); break;
	case 3: Best->BreakDown(FVector(Direction)); break;
	default: Best->ShowRise(Start, Amount); break;
	}
	UE_LOG(LogBreachfall, Log, TEXT("BFPanel %d: %s"), What, *Best->GetName());
}

void ABFPlayerController::BFDown(int32 Who)
{
	Server_Life(0, Who);
}

void ABFPlayerController::BFRevive(int32 Who)
{
	Server_Life(1, Who);
}

void ABFPlayerController::BFPlate(int32 Who)
{
	Server_Life(2, Who);
}

void ABFPlayerController::Server_Life_Implementation(int32 What, int32 Who)
{
	// the player's own operator, also while they look through a device
	ABFCharacter* Own = Cast<ABFCharacter>(GetPawn());
	if (!Own && GetObservationTool())
	{
		Own = GetObservationTool()->GetOperator();
	}
	ABFCharacter* Target = Who == 0 ? Own : nullptr;
	if (Who != 0 && Own)
	{
		float Best = TNumericLimits<float>::Max();
		for (TActorIterator<ABFCharacter> It(GetWorld()); It; ++It)
		{
			const bool bComrade = It->GetSide() == Own->GetSide();
			const float Distance = static_cast<float>(FVector::Dist(It->GetActorLocation(), Own->GetActorLocation()));
			if (*It != Own && !It->IsOut() && bComrade == (Who != 2) && Distance < Best)
			{
				Best = Distance;
				Target = *It;
			}
		}
	}
	if (!Target)
	{
		return;
	}
	if (Who == 3 && Target != Own)
	{
		// a step and a half ahead of the player, across the view
		const FVector Ahead = Own->GetActorForwardVector().GetSafeNormal2D();
		Target->SetActorLocationAndRotation(Own->GetActorLocation() + Ahead * 150.f, FRotator(0.f, Own->GetActorRotation().Yaw + 90.f, 0.f), false, nullptr, ETeleportType::TeleportPhysics);
	}
	switch (What)
	{
	case 0: Target->KnockDown(Target == Own ? nullptr : this); break;
	case 1: Target->Revive(Own); break;
	default: Target->WearArmorPlate(); break;
	}
}

void ABFPlayerController::BFSend(int32 Who, float X, float Y, float Z)
{
	Server_Send(Who, FVector(X, Y, Z));
}

void ABFPlayerController::Server_Send_Implementation(int32 Who, FVector Destination)
{
	ABFCharacter* Own = Cast<ABFCharacter>(GetPawn());
	if (!Own && GetObservationTool())
	{
		Own = GetObservationTool()->GetOperator();
	}
	if (!Own)
	{
		return;
	}
	ABFCharacter* Nearest = nullptr;
	float Best = TNumericLimits<float>::Max();
	for (TActorIterator<ABFCharacter> It(GetWorld()); It; ++It)
	{
		const bool bComrade = It->GetSide() == Own->GetSide();
		const float Distance = static_cast<float>(FVector::Dist(It->GetActorLocation(), Own->GetActorLocation()));
		if (*It != Own && !It->IsDown() && bComrade == (Who == 1) && Distance < Best)
		{
			Best = Distance;
			Nearest = *It;
		}
	}
	if (Nearest)
	{
		Nearest->SetActorLocation(Destination, false, nullptr, ETeleportType::TeleportPhysics);
	}
}

void ABFPlayerController::BFFire(float Seconds)
{
	Server_Fire(Seconds);
}

void ABFPlayerController::Server_Fire_Implementation(float Seconds)
{
	ABFCharacter* Operator = Cast<ABFCharacter>(GetPawn());
	if (!Operator || !Operator->Weapon)
	{
		return;
	}
	Operator->Weapon->SetTrigger(true);
	FTimerHandle Release;
	GetWorldTimerManager().SetTimer(Release, FTimerDelegate::CreateWeakLambda(Operator, [Operator] { Operator->Weapon->SetTrigger(false); }), FMath::Max(0.05f, Seconds), false);
}

void ABFPlayerController::ReturnToBase()
{
	RecordCareer(true); // leaving a ranked match before its end is a defeat
	if (UBFGameUserSettings* Settings = UBFGameUserSettings::Get())
	{
		Settings->SaveSettings();
	}
	UGameplayStatics::OpenLevel(this, FName(*LobbyMap));
}

void ABFPlayerController::QuitToDesktop()
{
	RecordCareer(true);
	if (UBFGameUserSettings* Settings = UBFGameUserSettings::Get())
	{
		Settings->SaveSettings();
	}
	UKismetSystemLibrary::QuitGame(this, this, EQuitPreference::Quit, false);
}

#undef LOCTEXT_NAMESPACE
