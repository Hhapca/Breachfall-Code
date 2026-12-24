#include "Player/BFCharacter.h"

#include "AI/BFBotController.h"
#include "Audio/BFSoundLibrary.h"
#include "Breachfall.h"
#include "Characters/BFFirstPersonView.h"
#include "Characters/BFOperatorBody.h"
#include "Camera/CameraComponent.h"
#include "Camera/CameraTypes.h"
#include "Comms/BFCommsTool.h"
#include "Comms/BFReplay.h"
#include "Comms/BFWatchTool.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "UObject/ConstructorHelpers.h"
#include "Engine/CollisionProfile.h"
#include "Engine/DamageEvents.h"
#include "Engine/LocalPlayer.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "Game/BFGameMode.h"
#include "Game/BFGameUserSettings.h"
#include "Game/BFMatchState.h"
#include "Game/BFOperators.h"
#include "Game/BFPlayerState.h"
#include "Gadgets/BFDrone.h"
#include "Gadgets/BFDroneKit.h"
#include "Gadgets/BFObservationTool.h"
#include "GameFramework/DamageType.h"
#include "GameFramework/PlayerController.h"
#include "Input/BFInputConfig.h"
#include "InputActionValue.h"
#include "Kismet/GameplayStatics.h"
#include "Net/UnrealNetwork.h"
#include "PhysicalMaterials/PhysicalMaterial.h"
#include "Player/BFPlayerController.h"
#include "Weapons/BFExplosionDamage.h"
#include "Weapons/BFWeaponCatalog.h"
#include "Weapons/BFWeaponComponent.h"
#include "World/BFHostage.h"
#include "World/BFInteractable.h"
#include "World/BFRopeWall.h"
#include "World/BFWall.h"

#define LOCTEXT_NAMESPACE "BFCharacter"

ABFCharacter::ABFCharacter(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer.SetDefaultSubobjectClass<UBFCharacterMovement>(ACharacter::CharacterMovementComponentName))
{
	PrimaryActorTick.bCanEverTick = true;

	GetCapsuleComponent()->InitCapsuleSize(34.f, 92.f);
	GetCapsuleComponent()->SetCollisionResponseToChannel(BFCollision::Projectile, ECR_Block);

	bUseControllerRotationYaw = true;
	bUseControllerRotationPitch = false;
	bUseControllerRotationRoll = false;

	FirstPersonCamera = CreateDefaultSubobject<UCameraComponent>(TEXT("FirstPersonCamera"));
	FirstPersonCamera->SetupAttachment(GetCapsuleComponent());
	FirstPersonCamera->SetRelativeLocation(FVector(0.f, 0.f, EyeHeightStanding));
	FirstPersonCamera->bUsePawnControlRotation = true;
	FirstPersonCamera->SetFieldOfView(HipFOV);

	Weapon = CreateDefaultSubobject<UBFWeaponComponent>(TEXT("Weapon"));
	Body = CreateDefaultSubobject<UBFOperatorBody>(TEXT("Body"));
	Body->SetupAttachment(GetCapsuleComponent());
	FirstPerson = CreateDefaultSubobject<UBFFirstPersonView>(TEXT("FirstPerson"));
	FirstPerson->SetupAttachment(GetCapsuleComponent());
	RopeLine = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("RopeLine"));
	RopeLine->SetupAttachment(GetCapsuleComponent());
	RopeLine->SetUsingAbsoluteLocation(true);
	RopeLine->SetUsingAbsoluteRotation(true);
	RopeLine->SetUsingAbsoluteScale(true);
	RopeLine->SetCollisionProfileName(UCollisionProfile::NoCollision_ProfileName);
	RopeLine->SetVisibility(false);
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Line(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	if (Line.Succeeded())
	{
		RopeLine->SetStaticMesh(Line.Object);
	}

	UCharacterMovementComponent* Move = GetCharacterMovement();
	Move->MaxWalkSpeed = WalkSpeed;
	Move->MaxWalkSpeedCrouched = CrouchSpeed;
	// quick to set off and to stop: at full pace in two tenths of a second, still again in one and a half
	Move->MaxAcceleration = 2300.f;
	Move->BrakingDecelerationWalking = 1900.f;
	Move->GroundFriction = 8.f;
	Move->JumpZVelocity = 360.f;
	Move->AirControl = 0.15f;
	Move->NavAgentProps.bCanCrouch = true;
	Move->bCanWalkOffLedgesWhenCrouching = true;
	Move->SetCrouchedHalfHeight(58.f);

	EyeZ = EyeHeightStanding;
	CurrentFOV = HipFOV;
	LastCapsuleHalfHeight = 92.f;
}

UBFCharacterMovement* ABFCharacter::GetBFMovement() const
{
	return Cast<UBFCharacterMovement>(GetCharacterMovement());
}

EBFStance ABFCharacter::GetStance() const
{
	const UBFCharacterMovement* Move = GetBFMovement();
	return Move ? Move->GetStance() : EBFStance::Standing;
}

void ABFCharacter::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME_CONDITION(ABFCharacter, bIsProne, COND_SimulatedOnly);
	DOREPLIFETIME(ABFCharacter, Side);
	DOREPLIFETIME(ABFCharacter, Callsign);
	DOREPLIFETIME(ABFCharacter, Health);
	DOREPLIFETIME(ABFCharacter, Life);
	DOREPLIFETIME(ABFCharacter, Blood);
	DOREPLIFETIME(ABFCharacter, bPressingWound);
	DOREPLIFETIME(ABFCharacter, bBeingRevived);
	DOREPLIFETIME(ABFCharacter, bArmorPlate);
	DOREPLIFETIME(ABFCharacter, LastHitDirection);
	DOREPLIFETIME(ABFCharacter, Work);
	DOREPLIFETIME(ABFCharacter, Rope);
	DOREPLIFETIME(ABFCharacter, bUpsideDown);
}

// ---------------------------------------------------------------------------------------------
// mission: who they are, wounds
// ---------------------------------------------------------------------------------------------
void ABFCharacter::BeginPlay()
{
	Super::BeginPlay();
	StartPlace = GetActorLocation();
}

void ABFCharacter::PossessedBy(AController* NewController)
{
	Super::PossessedBy(NewController);
	const ABFPlayerState* Who = GetPlayerState<ABFPlayerState>();
	if (Who && Side == EBFSide::None && Who->GetSide() != EBFSide::None)
	{
		Side = Who->GetSide();
		Callsign = Who->GetCallsign();
		LastHealth = Health = GetMaxHealth(); // the build of the operator
		Weapon->Give(Who->GetPrimary(), BFWeaponCatalog::Pistol(Callsign));
		OnRep_Callsign();
	}
}

void ABFCharacter::OnRep_Callsign()
{
	Weapon->Arm();
	// a recruit wears the face and the uniform of an operator of the side
	const FName Look = BFOperators::BodyOf(Callsign, Side);
	Body->Dress(Look);
	if (IsLocalPlayer())
	{
		FirstPerson->Dress(Look);
	}
}

// ---------------------------------------------------------------------------------------------
// the replay and the comrades who watch
// ---------------------------------------------------------------------------------------------
void ABFCharacter::DressFirstPerson()
{
	if (!FirstPerson->IsDressed() && !Callsign.IsNone())
	{
		FirstPerson->Dress(BFOperators::BodyOf(Callsign, Side));
	}
}

void ABFCharacter::ReplayShot()
{
	FirstPerson->Shoot(true);
	Weapon->PlayShotSound();
}

void ABFCharacter::BecomeStandIn(const ABFCharacter* Of)
{
	bStandIn = true;
	SetReplicates(false);
	SetCanBeDamaged(false);
	SetActorEnableCollision(false);
	AutoPossessAI = EAutoPossessAI::Disabled;
	GetCharacterMovement()->SetComponentTickEnabled(false);
	GetCharacterMovement()->DefaultLandMovementMode = MOVE_None;
}

void ABFCharacter::DressStandIn(const ABFCharacter* Of)
{
	GetCharacterMovement()->SetMovementMode(MOVE_None);
	if (Of && !Of->Callsign.IsNone())
	{
		Body->Dress(BFOperators::BodyOf(Of->Callsign, Of->Side));
	}
}

void ABFCharacter::PoseStandIn(const FVector& Where, const FRotator& View, float HalfHeight, const FVector& Pace)
{
	SetActorLocationAndRotation(Where, FRotator(0.f, View.Yaw, 0.f), false, nullptr, ETeleportType::TeleportPhysics);
	GetCapsuleComponent()->SetCapsuleHalfHeight(HalfHeight, false);
	SetIsCrouched(HalfHeight < 80.f);
	GetCharacterMovement()->Velocity = Pace;
	Shown.bOn = true;
	Shown.View = View;
}

bool ABFCharacter::IsLocalPlayer() const
{
	const APlayerController* Player = Cast<APlayerController>(Controller);
	return Player && Player->IsLocalController();
}

float ABFCharacter::GetWoundAge() const
{
	return GetWorld() ? static_cast<float>(GetWorld()->GetTimeSeconds() - WoundTime) : 1000.f;
}

float ABFCharacter::TakeDamage(float DamageAmount, const FDamageEvent& DamageEvent, AController* EventInstigator, AActor* DamageCauser)
{
	const float Damage = Super::TakeDamage(DamageAmount, DamageEvent, EventInstigator, DamageCauser);
	if (ABFBotController* Bot = Cast<ABFBotController>(Controller); Bot && Damage > 0.f && DamageCauser)
	{
		Bot->NoteHurt(DamageCauser->GetActorLocation());
	}
	ABFPlayerState* Shooter = EventInstigator && EventInstigator != Controller ? EventInstigator->GetPlayerState<ABFPlayerState>() : nullptr;
	if (!HasAuthority() || IsOut() || Damage <= 0.f)
	{
		return 0.f;
	}
	if (Shooter && Side != EBFSide::None && Shooter->GetSide() == Side)
	{
		// a comrade: without friendly fire bullets of one's own side do no harm; with it they do, and after a comrade
		// taken out they go back to whoever shot
		const ABFMatchState* Match = ABFMatchState::Get(this);
		if (!Match || !Match->GetRules().bFriendlyFire)
		{
			return 0.f;
		}
		if (Shooter->HasReverseFire())
		{
			ABFCharacter* Back = Cast<ABFCharacter>(EventInstigator->GetPawn());
			if (Back && Back != this)
			{
				Back->TakeDamage(Damage, FDamageEvent(), nullptr, DamageCauser);
			}
			return 0.f;
		}
	}
	else if (Shooter)
	{
		HurtBy.AddUnique(Shooter);
	}
	bLastHitHead = false;
	if (DamageEvent.IsOfType(FPointDamageEvent::ClassID))
	{
		const FPointDamageEvent& Point = static_cast<const FPointDamageEvent&>(DamageEvent);
		LastHitDirection = Point.ShotDirection;
		bLastHitHead = Point.HitInfo.BoneName == TEXT("head");
	}
	const bool bBlast = DamageEvent.DamageTypeClass && DamageEvent.DamageTypeClass->IsChildOf(UBFExplosionDamage::StaticClass());
	if (const ABFMatchState* Match = ABFMatchState::Get(this); Match && Match->GetRules().bHeadshotsOnly && !bLastHitHead && !bBlast && Shooter)
	{
		return 0.f; // heads only: the rest of the body takes nothing
	}
	if (IsDowned())
	{
		// on the floor what is left is the blood: one more bullet is enough
		Blood = FMath::Max(0.f, Blood - Damage);
		WoundTime = GetWorld()->GetTimeSeconds();
		if (Blood <= 0.f || bLastHitHead || bBlast)
		{
			Die(EventInstigator);
		}
		return Damage;
	}
	const float Before = Health;
	Health = FMath::Max(0.f, Health - Damage);
	OnRep_Health();
	if (Health <= 0.f)
	{
		// a bullet in the head is the end; so are an explosion and a hit far past the health left, unless a plate holds.
		// In a deathmatch nobody stays on the floor: they come back in a few seconds anyway
		const ABFMatchState* Match = ABFMatchState::Get(this);
		const bool bNoFloor = Match && Match->GetRules().IsDeathmatch();
		const bool bAtOnce = bNoFloor || bLastHitHead || (!bArmorPlate && (bBlast || Damage - Before >= Overkill));
		if (bAtOnce)
		{
			Die(EventInstigator);
		}
		else
		{
			GoDown(EventInstigator);
		}
	}
	return Damage;
}

float ABFCharacter::GetMaxHealth() const
{
	// without an operator (the map opened on its own) everybody has the 100 of old
	const float Build = Callsign.IsNone() ? 100.f : BFOperators::HealthOf(Callsign);
	return Build + (bArmorPlate ? PlateHealth : 0.f);
}

float ABFCharacter::GetBleedSecondsLeft() const
{
	if (!IsDowned())
	{
		return 0.f;
	}
	const float Rate = DownedBlood / BleedSeconds * (bPressingWound ? 0.5f : 1.f) * (bArmorPlate ? 0.5f : 1.f);
	return Blood / Rate;
}

FVector ABFCharacter::GetChest() const
{
	return Body && Body->IsDressed() ? Body->GetChest() : GetActorLocation();
}

void ABFCharacter::GoDown(AController* By)
{
	StopWork();
	if (UBFReplayRecorder* Recorder = GetWorld()->GetSubsystem<UBFReplayRecorder>())
	{
		Recorder->Prepare(this, By);
	}
	Life = EBFLife::Down;
	Health = 0.f;
	Blood = DownedBlood;
	bPressingWound = false;
	bBeingRevived = false;
	Reviver = nullptr;
	DownedBy = By;
	OnRep_Life();
	ForceNetUpdate();
	// whoever was looking through a camera or a drone from this body is back in it, on the floor
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		const ABFPlayerController* Player = Cast<ABFPlayerController>(It->Get());
		UBFObservationTool* Tool = Player ? Player->GetObservationTool() : nullptr;
		if (Tool && Tool->IsOpen() && Tool->GetOperator() == this)
		{
			Tool->Close();
		}
	}
	if (ABFGameMode* Mode = GetWorld()->GetAuthGameMode<ABFGameMode>())
	{
		Mode->NoteOperatorDowned(this, By);
	}
}

void ABFCharacter::Die(AController* By)
{
	if (!HasAuthority() || IsOut())
	{
		return;
	}
	StopWork();
	// when the blood runs out the kill goes to whoever put them on the floor
	AController* Killer = By ? By : DownedBy.Get();
	// the blood that runs out shows the hit that put them on the floor; anything else, this one
	if (UBFReplayRecorder* Recorder = GetWorld()->GetSubsystem<UBFReplayRecorder>(); Recorder && (By || Life == EBFLife::Up))
	{
		Recorder->Prepare(this, By);
	}
	Life = EBFLife::Out;
	Health = 0.f;
	Blood = 0.f;
	bPressingWound = false;
	bBeingRevived = false;
	Reviver = nullptr;
	OnRep_Life();
	ForceNetUpdate();
	if (ABFGameMode* Mode = GetWorld()->GetAuthGameMode<ABFGameMode>())
	{
		Mode->NoteOperatorDown(this, Killer, bLastHitHead);
	}
}

void ABFCharacter::KnockDown(AController* By)
{
	if (HasAuthority() && !IsDown())
	{
		Health = 0.f;
		OnRep_Health();
		GoDown(By);
	}
}

void ABFCharacter::UpdateBleeding(float DeltaSeconds)
{
	// the hands of a comrade on the wound stop the blood; so does the end of the round
	const ABFMatchState* Match = ABFMatchState::Get(this);
	const EBFPhase Phase = Match ? Match->GetPhase() : EBFPhase::Free;
	if (bBeingRevived || !(Phase == EBFPhase::Free || Phase == EBFPhase::Action || Phase == EBFPhase::Planted))
	{
		return;
	}
	const float Rate = DownedBlood / BleedSeconds * (bPressingWound ? 0.5f : 1.f) * (bArmorPlate ? 0.5f : 1.f);
	Blood = FMath::Max(0.f, Blood - Rate * DeltaSeconds);
	if (Blood <= 0.f)
	{
		Die(nullptr);
	}
}

void ABFCharacter::PressWound(bool bPress)
{
	if (HasAuthority() && IsDowned() && bPressingWound != bPress)
	{
		bPressingWound = bPress;
		ForceNetUpdate();
	}
}

void ABFCharacter::Server_PressWound_Implementation(bool bPress)
{
	PressWound(bPress);
}

void ABFCharacter::Revive(ACharacter* By)
{
	if (!HasAuthority() || !IsDowned())
	{
		return;
	}
	Life = EBFLife::Up;
	LastHealth = Health = FMath::Min(ReviveHealth, GetMaxHealth());
	Blood = 0.f;
	bPressingWound = false;
	bBeingRevived = false;
	Reviver = nullptr;
	DownedBy = nullptr;
	OnRep_Health();
	OnRep_Life();
	ForceNetUpdate();
	if (ABFGameMode* Mode = GetWorld()->GetAuthGameMode<ABFGameMode>())
	{
		Mode->NoteOperatorRevived(this, Cast<ABFCharacter>(By));
	}
}

void ABFCharacter::WearArmorPlate()
{
	if (!HasAuthority() || IsDown() || bArmorPlate)
	{
		return;
	}
	bArmorPlate = true;
	Health = FMath::Min(Health + PlateHealth, GetMaxHealth());
	OnRep_Health();
	ForceNetUpdate();
}

int32 ABFCharacter::BlastAround(UWorld* World, const FVector& Where, float Radius, float Damage, AController* By, AActor* Causer)
{
	int32 Hurt = 0;
	if (!World || Radius <= 0.f || Damage <= 0.f)
	{
		return 0;
	}
	const AActor* Spare = Causer && Causer->IsA<ABFCharacter>() ? Causer : nullptr;
	for (TActorIterator<ABFCharacter> It(World); It; ++It)
	{
		ABFCharacter* Operator = *It;
		const FVector Centre = Operator->GetActorLocation();
		const float Distance = static_cast<float>(FVector::Dist(Where, Centre));
		if (Operator == Spare || Operator->IsOut() || Distance > Radius)
		{
			continue;
		}
		// whole at the heart of the blast, nothing at the edge; a wall or a table in between keeps some of it away
		float Share = 1.f - FMath::SmoothStep(0.3f * Radius, Radius, Distance);
		const FVector Way = (Centre - Where).GetSafeNormal();
		FCollisionQueryParams Params(SCENE_QUERY_STAT(BFBlastSight), false, Operator);
		if (World->LineTraceTestByChannel(Where + Way * 20.f, Centre, ECC_Visibility, Params))
		{
			Share *= 0.6f;
		}
		if (Share <= 0.01f)
		{
			continue;
		}
		const FHitResult Hit(Operator, Operator->GetCapsuleComponent(), Centre, -Way);
		const FPointDamageEvent Event(Damage * Share, Hit, Way, UBFExplosionDamage::StaticClass());
		Operator->TakeDamage(Damage * Share, Event, By, Causer);
		++Hurt;
	}
	return Hurt;
}

// ---- a comrade on the floor, helped up with the key held ----
FText ABFCharacter::GetInteractPrompt(const ACharacter* User) const
{
	return FText::Format(LOCTEXT("Revive", "TIENI PREMUTO: RIALZA {0}"), FText::FromName(Callsign));
}

bool ABFCharacter::CanInteract(const ACharacter* User) const
{
	const ABFCharacter* Comrade = Cast<ABFCharacter>(User);
	return IsDowned() && Comrade && Comrade != this && !Comrade->IsDown() && Comrade->GetSide() == Side
		&& (!Reviver.IsValid() || Reviver.Get() == User);
}

void ABFCharacter::Interact(ACharacter* User)
{
	Revive(User);
}

FText ABFCharacter::GetHoldText(const ACharacter* User) const
{
	return FText::Format(LOCTEXT("Reviving", "RIALZO {0}"), FText::FromName(Callsign));
}

void ABFCharacter::OnHoldStarted(ACharacter* User)
{
	Reviver = User;
	bBeingRevived = true;
	ForceNetUpdate();
}

void ABFCharacter::OnHoldEnded(ACharacter* User, bool bDone)
{
	if (Reviver.Get() == User)
	{
		Reviver = nullptr;
		bBeingRevived = false;
		ForceNetUpdate();
	}
}

void ABFCharacter::OnRep_Health()
{
	if (Health < LastHealth)
	{
		WoundTime = GetWorld()->GetTimeSeconds();
		if (IsLocalPlayer())
		{
			// the head goes with the blow: away from where it came from, more for a heavier one
			const FVector Blow = GetControlRotation().UnrotateVector(LastHitDirection);
			const float Force = FMath::Clamp((LastHealth - Health) / 40.f, 0.35f, 1.4f);
			ViewKnockSpeed += FVector(-Blow.X * 26.0 + 10.0, Blow.Y * 24.0, Blow.Y * 60.0) * Force;
		}
		if (const UBFSoundLibrary* Library = UBFSoundLibrary::Get())
		{
			PlayBodySound(Library->Cloth, 0.9f);
		}
	}
	LastHealth = Health;
}

void ABFCharacter::OnRep_Life()
{
	if (Life == LifeShown)
	{
		return;
	}
	const EBFLife Was = LifeShown;
	LifeShown = Life;
	switch (Life)
	{
	case EBFLife::Down:
		FallToFloor();
		break;
	case EBFLife::Up:
		if (Was == EBFLife::Down)
		{
			GetUp();
		}
		break;
	case EBFLife::Out:
		FallDown();
		break;
	}
}

void ABFCharacter::FallToFloor()
{
	ReleaseInput();
	if (UBFCharacterMovement* Move = GetBFMovement())
	{
		Move->bWantsToCrouch = false;
		Move->bWantsToProne = true;
	}
	// the others walk over the body; the bullets still find it
	GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
	Weapon->Holster(true);
	Body->Collapse(LastHitDirection);
	FirstPerson->Hide();
	RecoilPending = RecoilToRecover = FVector2D::ZeroVector;
	if (const UBFSoundLibrary* Library = UBFSoundLibrary::Get())
	{
		PlayBodySound(Library->Cloth, 1.f);
	}
}

void ABFCharacter::GetUp()
{
	if (UBFCharacterMovement* Move = GetBFMovement())
	{
		Move->bWantsToProne = false;
		Move->bWantsToCrouch = false;
	}
	GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
	GetUpLeft = GetUpSeconds;
	Weapon->Holster(false);
	Body->Rise();
	if (IsLocalPlayer())
	{
		FirstPerson->Show();
	}
	if (const UBFSoundLibrary* Library = UBFSoundLibrary::Get())
	{
		PlayBodySound(Library->Cloth, 0.9f);
	}
}

void ABFCharacter::FallDown()
{
	if (bFallen)
	{
		return;
	}
	bFallen = true;
	ReleaseInput();
	if (UBFCharacterMovement* Move = GetBFMovement())
	{
		Move->bWantsToProne = false;
		Move->StopMovementImmediately();
		Move->DisableMovement();
	}
	// bullets and comrades pass over the body
	GetCapsuleComponent()->SetCollisionResponseToChannel(BFCollision::Projectile, ECR_Ignore);
	GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
	Weapon->Disarm();
	Body->Fall(LastHitDirection);
	FirstPerson->Hide();
}

bool ABFCharacter::ResolveBullet(const FVector& From, const FVector& Direction, FVector& OutPoint, bool& bOutHead, bool* bOutLegs) const
{
	if (bOutLegs)
	{
		*bOutLegs = false;
	}
	const FVector Lean = GetLeanOffset();
	// the body inside the capsule: a ball for the head, a thick line for the trunk, one for the legs
	const float HalfHeight = GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	const float Scale = HalfHeight / 92.f;
	const FVector Feet = GetActorLocation() - FVector(0.f, 0.f, HalfHeight);
	const FVector Ahead = GetActorForwardVector();
	const FVector End = From + Direction * 10000.f;

	const auto At = [this, Scale](float Height) { return FVector(0.f, 0.f, (bUpsideDown ? 184.f - Height : Height) * Scale); }; // head down on a rope
	const FVector Head = Feet + At(170.f) + Ahead * 5.f + Lean;
	const FVector OnLine = FMath::ClosestPointOnSegment(Head, From, End);
	if (FVector::Dist(OnLine, Head) <= 12.f)
	{
		OutPoint = OnLine;
		bOutHead = true;
		return true;
	}
	bOutHead = false;
	const struct { float Bottom, Top, Radius; } Parts[] = { { 95.f, 148.f, 21.f }, { 8.f, 95.f, 17.f } };
	for (const auto& Part : Parts)
	{
		const bool bLegs = Part.Bottom < 50.f;
		FVector OnShot;
		FVector OnBody;
		FMath::SegmentDistToSegmentSafe(From, End, Feet + At(Part.Bottom), Feet + At(Part.Top) + (bLegs ? FVector::ZeroVector : 0.75 * Lean), OnShot, OnBody);
		if (FVector::Dist(OnShot, OnBody) <= Part.Radius)
		{
			OutPoint = OnShot;
			if (bOutLegs)
			{
				*bOutLegs = bLegs;
			}
			return true;
		}
	}
	return false;
}

FVector ABFCharacter::GetLeanOffset() const
{
	return FMath::IsNearlyZero(LeanAlpha, 0.01f) ? FVector::ZeroVector : FRotationMatrix(FRotator(0.f, GetActorRotation().Yaw, 0.f)).GetUnitAxis(EAxis::Y) * (LeanDistance * LeanAlpha);
}

void ABFCharacter::GetActorEyesViewPoint(FVector& OutLocation, FRotator& OutRotation) const
{
	// the real eyes: the height of the stance, not the engine's fixed one
	OutLocation = FirstPersonCamera->GetComponentLocation();
	OutRotation = bStandIn ? Shown.View : Controller ? GetControlRotation() : GetActorRotation();
}

void ABFCharacter::ReleaseInput()
{
	bWantsSprint = false;
	bWantsSlow = false;
	bWantsAim = false;
	LeanInput = 0;
	LastMoveInput = FVector2D::ZeroVector;
	FocusedInteractable = nullptr;
	StopJumping();
	SprintBuild = 0.f;
	Weapon->SetTrigger(false);
	if (UCharacterMovementComponent* Move = GetCharacterMovement(); Move && Move->IsMovingOnGround())
	{
		Move->StopMovementImmediately();
	}
}

void ABFCharacter::AddRecoil(float Up, float Right)
{
	RecoilPending += FVector2D(Up, Right);
}

void ABFCharacter::OnRep_IsProne()
{
	if (UBFCharacterMovement* Move = GetBFMovement())
	{
		Move->SetCrouchedHalfHeight(bIsProne ? Move->ProneHalfHeight : Move->CrouchHalfHeight);
		if (bIsCrouched)
		{
			Move->Crouch(true);
		}
	}
}

// ---------------------------------------------------------------------------------------------
// input
// ---------------------------------------------------------------------------------------------
void ABFCharacter::EnsureInputConfig()
{
	if (!InputConfig)
	{
		InputConfig = UBFInputConfig::Create(this);
	}
}

void ABFCharacter::PawnClientRestart()
{
	Super::PawnClientRestart();
	AddDefaultMappingContext();
}

void ABFCharacter::AddDefaultMappingContext()
{
	EnsureInputConfig();
	if (const APlayerController* PC = Cast<APlayerController>(GetController()))
	{
		if (const ULocalPlayer* LP = PC->GetLocalPlayer())
		{
			if (UEnhancedInputLocalPlayerSubsystem* Subsystem = LP->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>())
			{
				Subsystem->ClearAllMappings();
				Subsystem->AddMappingContext(InputConfig->Context, 0);
			}
		}
	}
}

void ABFCharacter::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{
	Super::SetupPlayerInputComponent(PlayerInputComponent);
	EnsureInputConfig();

	UEnhancedInputComponent* EIC = Cast<UEnhancedInputComponent>(PlayerInputComponent);
	if (!EIC)
	{
		UE_LOG(LogBreachfall, Error, TEXT("Enhanced Input component missing: check DefaultInput.ini"));
		return;
	}

	const UBFInputConfig* C = InputConfig;
	EIC->BindAction(C->Move, ETriggerEvent::Triggered, this, &ABFCharacter::Input_Move);
	EIC->BindAction(C->Move, ETriggerEvent::Completed, this, &ABFCharacter::Input_MoveStop);
	EIC->BindAction(C->Look, ETriggerEvent::Triggered, this, &ABFCharacter::Input_Look);
	EIC->BindAction(C->Jump, ETriggerEvent::Started, this, &ABFCharacter::Input_Jump);
	EIC->BindAction(C->Jump, ETriggerEvent::Completed, this, &ABFCharacter::Input_JumpStop);
	EIC->BindAction(C->Sprint, ETriggerEvent::Started, this, &ABFCharacter::Input_SprintOn);
	EIC->BindAction(C->Sprint, ETriggerEvent::Completed, this, &ABFCharacter::Input_SprintOff);
	EIC->BindAction(C->SlowWalk, ETriggerEvent::Started, this, &ABFCharacter::Input_SlowOn);
	EIC->BindAction(C->SlowWalk, ETriggerEvent::Completed, this, &ABFCharacter::Input_SlowOff);
	EIC->BindAction(C->Aim, ETriggerEvent::Started, this, &ABFCharacter::Input_AimOn);
	EIC->BindAction(C->Aim, ETriggerEvent::Completed, this, &ABFCharacter::Input_AimOff);
	EIC->BindAction(C->LeanLeft, ETriggerEvent::Started, this, &ABFCharacter::Input_LeanLeftOn);
	EIC->BindAction(C->LeanLeft, ETriggerEvent::Completed, this, &ABFCharacter::Input_LeanLeftOff);
	EIC->BindAction(C->LeanRight, ETriggerEvent::Started, this, &ABFCharacter::Input_LeanRightOn);
	EIC->BindAction(C->LeanRight, ETriggerEvent::Completed, this, &ABFCharacter::Input_LeanRightOff);
	EIC->BindAction(C->Crouch, ETriggerEvent::Started, this, &ABFCharacter::Input_CrouchPressed);
	EIC->BindAction(C->Crouch, ETriggerEvent::Completed, this, &ABFCharacter::Input_CrouchReleased);
	EIC->BindAction(C->Prone, ETriggerEvent::Started, this, &ABFCharacter::Input_Prone);
	EIC->BindAction(C->Interact, ETriggerEvent::Started, this, &ABFCharacter::Input_Interact);
	EIC->BindAction(C->Interact, ETriggerEvent::Completed, this, &ABFCharacter::Input_InteractStop);
	EIC->BindAction(C->Melee, ETriggerEvent::Started, this, &ABFCharacter::Input_Melee);
	EIC->BindAction(C->Pause, ETriggerEvent::Started, this, &ABFCharacter::Input_Pause);
	EIC->BindAction(C->Fire, ETriggerEvent::Started, this, &ABFCharacter::Input_FireOn);
	EIC->BindAction(C->Fire, ETriggerEvent::Completed, this, &ABFCharacter::Input_FireOff);
	EIC->BindAction(C->Reload, ETriggerEvent::Started, this, &ABFCharacter::Input_Reload);
	EIC->BindAction(C->Primary, ETriggerEvent::Started, this, &ABFCharacter::Input_Primary);
	EIC->BindAction(C->Sidearm, ETriggerEvent::Started, this, &ABFCharacter::Input_Sidearm);
	EIC->BindAction(C->OtherWeapon, ETriggerEvent::Started, this, &ABFCharacter::Input_OtherWeapon);
	EIC->BindAction(C->Devices, ETriggerEvent::Started, this, &ABFCharacter::Input_Devices);
	EIC->BindAction(C->ThrowDrone, ETriggerEvent::Started, this, &ABFCharacter::Input_ThrowDrone);
	EIC->BindAction(C->Ping, ETriggerEvent::Started, this, &ABFCharacter::Input_Ping);
	EIC->BindAction(C->Wheel, ETriggerEvent::Started, this, &ABFCharacter::Input_WheelOn);
	EIC->BindAction(C->Wheel, ETriggerEvent::Completed, this, &ABFCharacter::Input_WheelOff);
	EIC->BindAction(C->Confirm, ETriggerEvent::Started, this, &ABFCharacter::Input_Confirm);
}

void ABFCharacter::Input_Ping(const FInputActionValue& Value)
{
	if (const ABFPlayerController* Player = Cast<ABFPlayerController>(Controller))
	{
		Player->GetCommsTool()->RequestPing();
	}
}

void ABFCharacter::Input_WheelOn(const FInputActionValue& Value)
{
	if (const ABFPlayerController* Player = Cast<ABFPlayerController>(Controller))
	{
		Player->GetCommsTool()->OpenWheel();
	}
}

void ABFCharacter::Input_WheelOff(const FInputActionValue& Value)
{
	if (const ABFPlayerController* Player = Cast<ABFPlayerController>(Controller))
	{
		Player->GetCommsTool()->CloseWheel();
	}
}

void ABFCharacter::Lean(int32 Direction)
{
	const ABFPlayerController* Player = Cast<ABFPlayerController>(Controller);
	if (IsOut() && Player)
	{
		Player->GetWatchTool()->RequestStep(Direction);
		return;
	}
	LeanInput = Direction;
}

void ABFCharacter::Input_FireOn(const FInputActionValue& Value)
{
	if (IsOut())
	{
		return;
	}
	Weapon->SetTrigger(true);
}

void ABFCharacter::Input_FireOff(const FInputActionValue& Value)
{
	Weapon->SetTrigger(false);
}

void ABFCharacter::Input_Reload(const FInputActionValue& Value)
{
	Weapon->Reload();
}

void ABFCharacter::Input_Primary(const FInputActionValue& Value)
{
	Weapon->Swap(false);
}

void ABFCharacter::Input_Sidearm(const FInputActionValue& Value)
{
	Weapon->Swap(true);
}

void ABFCharacter::Input_OtherWeapon(const FInputActionValue& Value)
{
	if (const ABFPlayerController* Player = Cast<ABFPlayerController>(Controller); Player && Player->GetCommsTool()->IsWheelOpen())
	{
		Player->GetCommsTool()->TurnPage(); // the hand is on the phrases, not on the rifle
		return;
	}
	Weapon->Swap(!Weapon->IsSidearmOut());
}

void ABFCharacter::Input_Devices(const FInputActionValue& Value)
{
	if (const ABFPlayerController* Player = Cast<ABFPlayerController>(Controller); Player && Side != EBFSide::None)
	{
		Player->GetObservationTool()->Toggle();
	}
}

void ABFCharacter::Input_ThrowDrone(const FInputActionValue& Value)
{
	if (const ABFPlayerController* Player = Cast<ABFPlayerController>(Controller))
	{
		Player->GetObservationTool()->RequestThrow();
	}
}

void ABFCharacter::Input_Confirm(const FInputActionValue& Value)
{
	if (ABFPlayerController* Player = Cast<ABFPlayerController>(Controller))
	{
		Player->ConfirmPlayAgain();
	}
}

void ABFCharacter::Input_Move(const FInputActionValue& Value)
{
	const FVector2D Axis = Value.Get<FVector2D>();
	LastMoveInput = Axis;
	if (Controller && IsOnRope() && !IsDown())
	{
		// up and down, and along the wall towards the side of the picture the key is for
		const FVector Along = Rope->GetActorRightVector();
		const FVector Right = FRotationMatrix(FRotator(0.f, Controller->GetControlRotation().Yaw, 0.f)).GetUnitAxis(EAxis::Y);
		AddMovementInput(FVector::UpVector, Axis.Y);
		AddMovementInput(FVector::DotProduct(Right, Along) >= 0.0 ? Along : -Along, Axis.X);
		return;
	}
	if (Controller && !IsOut()) // on the floor it crawls
	{
		const FRotator YawRotation(0.f, Controller->GetControlRotation().Yaw, 0.f);
		const FRotationMatrix YawMatrix(YawRotation);
		AddMovementInput(YawMatrix.GetUnitAxis(EAxis::X), Axis.Y);
		AddMovementInput(YawMatrix.GetUnitAxis(EAxis::Y), Axis.X);
	}
}

void ABFCharacter::Input_MoveStop(const FInputActionValue& Value)
{
	LastMoveInput = FVector2D::ZeroVector;
}

void ABFCharacter::Input_Look(const FInputActionValue& Value)
{
	const FVector2D Axis = Value.Get<FVector2D>();
	if (const ABFPlayerController* Player = Cast<ABFPlayerController>(Controller); Player && Player->GetCommsTool()->IsWheelOpen())
	{
		Player->GetCommsTool()->MoveWheel(Axis);
		return;
	}
	const float Scale = LookSensitivity * (bWantsAim ? AimFOV / HipFOV : 1.f);
	AddControllerYawInput(Axis.X * Scale);
	AddControllerPitchInput(Axis.Y * Scale);
}

void ABFCharacter::SetWantsCrouch(bool bWants)
{
	if (UCharacterMovementComponent* Move = GetCharacterMovement())
	{
		Move->bWantsToCrouch = bWants;
	}
}

void ABFCharacter::Input_Jump(const FInputActionValue& Value)
{
	if (const ABFPlayerController* Player = Cast<ABFPlayerController>(Controller); Player && IsOut())
	{
		Player->GetWatchTool()->RequestSkip();
		return;
	}
	if (IsWorking() || IsDown() || IsVaulting())
	{
		return;
	}
	if (TryVault() || IsOnRope())
	{
		return;
	}
	UBFCharacterMovement* Move = GetBFMovement();
	if (Move && Move->bWantsToProne)
	{
		Move->bWantsToProne = false; // jump while prone: get up to a crouch
		SetWantsCrouch(true);
		return;
	}
	if (Move && Move->bWantsToCrouch)
	{
		SetWantsCrouch(false); // jump while crouched: stand up
		return;
	}
	if (LandSlow > 0.25f || bExhausted)
	{
		return; // no hopping about: the legs need a moment, and some breath
	}
	Stamina = FMath::Max(0.f, Stamina - 0.1f);
	StaminaRegenDelay = FMath::Max(StaminaRegenDelay, 0.8f);
	Jump();
}

bool ABFCharacter::IsVaulting() const
{
	const UBFCharacterMovement* Move = GetBFMovement();
	return Move && Move->IsVaulting();
}

float ABFCharacter::GetVaultAlpha() const
{
	const UBFCharacterMovement* Move = GetBFMovement();
	return Move ? Move->GetVaultAlpha() : 0.f;
}

bool ABFCharacter::TryVault()
{
	UBFCharacterMovement* Move = GetBFMovement();
	FBFVault Way;
	if (!Move || IsDown() || IsWorking() || Weapon->IsReloading() || !Move->FindVault(Way))
	{
		return false;
	}
	Weapon->SetTrigger(false);
	Move->bWantsToVault = true;
	if (const UBFSoundLibrary* Library = UBFSoundLibrary::Get())
	{
		PlayBodySound(Library->Cloth, 0.9f);
	}
	return true;
}

FText ABFCharacter::GetVaultPrompt() const
{
	return bVaultRoof ? LOCTEXT("OntoRoof", "SALI SUL TETTO") : bVaultWindow ? LOCTEXT("ThroughWindow", "ENTRA DALLA FINESTRA") : LOCTEXT("Vault", "SCAVALCA");
}

// ---------------------------------------------------------------------------------------------
// the rope
// ---------------------------------------------------------------------------------------------
void ABFCharacter::SetRope(ABFRopeWall* Wall)
{
	if (!HasAuthority() || Rope == Wall)
	{
		return;
	}
	Rope = Wall;
	bUpsideDown = false;
	Weapon->SetTrigger(false);
	OnRep_Rope();
	ForceNetUpdate();
}

void ABFCharacter::OnRep_Rope()
{
	if (UBFCharacterMovement* Move = GetBFMovement())
	{
		Move->SetRope(Rope);
	}
	if (Rope && Rope->RopeMaterial)
	{
		RopeLine->SetMaterial(0, Rope->RopeMaterial);
	}
	if (const UBFSoundLibrary* Library = UBFSoundLibrary::Get())
	{
		PlayBodySound(Library->Cloth, 1.f);
		if (const FBFSurfaceSounds* Metal = Library->FindSurfaceByName(TEXT("Metal")); Metal && Rope)
		{
			UBFSoundLibrary::PlayAt(this, UBFSoundLibrary::Pick(Metal->Impacts), GetActorLocation(), 0.35f, 1.7f); // the snap hook
		}
	}
}

void ABFCharacter::SetUpsideDown(bool bDown)
{
	if (HasAuthority() && IsOnRope() && bUpsideDown != bDown)
	{
		bUpsideDown = bDown;
		PlayBodySound(UBFSoundLibrary::Get() ? UBFSoundLibrary::Get()->Cloth : TArray<TObjectPtr<USoundBase>>(), 0.6f);
		ForceNetUpdate();
	}
}

void ABFCharacter::Server_TurnOver_Implementation(bool bDown)
{
	SetUpsideDown(bDown);
}

void ABFCharacter::UpdateRopeLine()
{
	const bool bShow = Rope && !IsDown();
	if (RopeLine->IsVisible() != bShow)
	{
		RopeLine->SetVisibility(bShow);
	}
	if (bShow)
	{
		const FVector Belt = GetActorLocation() + Rope->GetOut() * -16.f;
		const FVector Local = Rope->GetActorTransform().InverseTransformPosition(Belt);
		const FVector Edge = Rope->GetActorTransform().TransformPosition(FVector(12.0, Local.Y, Rope->Height));
		RopeLine->SetWorldTransform(FTransform(FRotationMatrix::MakeFromZ(Edge - Belt).ToQuat(), (Edge + Belt) * 0.5, FVector(0.014, 0.014, FMath::Max(1.0, FVector::Dist(Edge, Belt)) / 100.0)));
	}
}

bool ABFCharacter::IsWeaponUp() const
{
	return RaiseLeft <= 0.f && !IsVaulting();
}

void ABFCharacter::FeelBullet(float Strength)
{
	if (ABFBotController* Bot = Cast<ABFBotController>(Controller))
	{
		Bot->NoteBullet(Strength);
	}
	else if (Controller)
	{
		Client_BulletPassed(Strength);
	}
}

void ABFCharacter::Client_BulletPassed_Implementation(float Strength)
{
	// a flinch, not enough to move the aim
	const float Way = FMath::RandBool() ? 1.f : -1.f;
	ViewKnockSpeed += FVector(-4.0, 5.0 * Way, 16.0 * Way) * FMath::Clamp(Strength, 0.f, 1.f);
}

void ABFCharacter::Input_JumpStop(const FInputActionValue& Value)
{
	StopJumping();
}

void ABFCharacter::Input_CrouchPressed(const FInputActionValue& Value)
{
	UBFCharacterMovement* Move = GetBFMovement();
	if (!Move || IsDown())
	{
		return;
	}
	if (IsOnRope())
	{
		Server_TurnOver(!bUpsideDown);
		return;
	}
	if (Move->bWantsToProne)
	{
		Move->bWantsToProne = false; // prone -> crouch
		SetWantsCrouch(true);
		return;
	}
	SetWantsCrouch(bHoldToCrouch ? true : !Move->bWantsToCrouch);
}

void ABFCharacter::Input_CrouchReleased(const FInputActionValue& Value)
{
	const UBFCharacterMovement* Move = GetBFMovement();
	if (bHoldToCrouch && Move && !Move->bWantsToProne && !IsDown())
	{
		SetWantsCrouch(false);
	}
}

void ABFCharacter::Input_Prone(const FInputActionValue& Value)
{
	UBFCharacterMovement* Move = GetBFMovement();
	if (!Move || IsDown() || IsOnRope())
	{
		return;
	}
	if (Move->bWantsToProne)
	{
		Move->bWantsToProne = false; // prone key again: stand up (stays down while there is no room)
		SetWantsCrouch(false);
	}
	else
	{
		Move->bWantsToProne = true;
	}
}

void ABFCharacter::Input_Interact(const FInputActionValue& Value)
{
	if (IsDowned())
	{
		Server_PressWound(true); // on the floor the key presses on the wound
		return;
	}
	if (AActor* Target = FocusedInteractable.Get())
	{
		Server_Interact(Target);
	}
}

void ABFCharacter::Server_Interact_Implementation(AActor* Target)
{
	// the server re-checks reach: the client only proposes what it is looking at
	IBFInteractable* Interactable = Cast<IBFInteractable>(Target);
	if (!Interactable || IsDown() || IsWorking() || (IsOnRope() && Target != Rope))
	{
		return;
	}
	const float Reach = Interactable->GetReach() > 0.f ? Interactable->GetReach() : InteractRange;
	if (FVector::Dist(Target->GetActorLocation(), GetActorLocation()) > Reach + 250.f || !Interactable->CanInteract(this))
	{
		return;
	}
	if (Interactable->GetHoldSeconds(this) > 0.f)
	{
		StartWork(Target);
	}
	else
	{
		Interactable->Interact(this);
	}
}

void ABFCharacter::Input_InteractStop(const FInputActionValue& Value)
{
	if (IsDowned())
	{
		Server_PressWound(false);
		return;
	}
	if (IsWorking())
	{
		Server_StopWork();
	}
}

void ABFCharacter::Server_StopWork_Implementation()
{
	StopWork();
}

bool ABFCharacter::StartWork(AActor* Target)
{
	IBFInteractable* Interactable = Cast<IBFInteractable>(Target);
	const AGameStateBase* State = GetWorld()->GetGameState();
	if (!HasAuthority() || !Interactable || !State || IsDown() || IsWorking() || !Interactable->CanInteract(this))
	{
		return false;
	}
	Work.Target = Target;
	Work.Seconds = FMath::Max(0.1f, Interactable->GetHoldSeconds(this));
	Work.Start = State->GetServerWorldTimeSeconds();
	if (UCharacterMovementComponent* Move = GetCharacterMovement())
	{
		Move->StopMovementImmediately();
	}
	Weapon->SetTrigger(false);
	Interactable->OnHoldStarted(this);
	ForceNetUpdate();
	return true;
}

void ABFCharacter::StopWork()
{
	if (!HasAuthority() || !Work.Target)
	{
		return;
	}
	AActor* Target = Work.Target;
	Work = FBFWork();
	if (IBFInteractable* Interactable = Cast<IBFInteractable>(Target))
	{
		Interactable->OnHoldEnded(this, false);
	}
	ForceNetUpdate();
}

void ABFCharacter::UpdateWork()
{
	AActor* Target = Work.Target;
	IBFInteractable* Interactable = Cast<IBFInteractable>(Target);
	const float Reach = Interactable && Interactable->GetReach() > 0.f ? Interactable->GetReach() : InteractRange;
	if (!Interactable || IsDown() || !Interactable->CanInteract(this) || FVector::Dist(Target->GetActorLocation(), GetActorLocation()) > Reach + 250.f)
	{
		StopWork();
		return;
	}
	if (GetWorkProgress() >= 1.f)
	{
		Work = FBFWork();
		ForceNetUpdate();
		Interactable->Interact(this);
		Interactable->OnHoldEnded(this, true);
	}
}

float ABFCharacter::GetWorkProgress() const
{
	const AGameStateBase* State = GetWorld() ? GetWorld()->GetGameState() : nullptr;
	if (!Work.Target || !State || Work.Seconds <= 0.f)
	{
		return 0.f;
	}
	return FMath::Clamp(static_cast<float>(State->GetServerWorldTimeSeconds() - Work.Start) / Work.Seconds, 0.f, 1.f);
}

FText ABFCharacter::GetWorkText() const
{
	const IBFInteractable* Interactable = Cast<IBFInteractable>(Work.Target);
	return Interactable ? Interactable->GetHoldText(this) : FText::GetEmpty();
}

void ABFCharacter::Input_Melee(const FInputActionValue& Value)
{
	TryMelee();
}

bool ABFCharacter::TryMelee()
{
	const UWorld* World = GetWorld();
	if (!World || IsDown() || IsWorking() || GetStance() == EBFStance::Prone || World->GetTimeSeconds() - LastMeleeTime < MeleeCooldown)
	{
		return false;
	}
	LastMeleeTime = World->GetTimeSeconds();
	MeleeKick = 1.f;
	if (const UBFSoundLibrary* Library = UBFSoundLibrary::Get())
	{
		PlayBodySound(Library->MeleeSwing, 0.7f);
	}
	Server_Melee(FirstPersonCamera->GetComponentLocation(), GetControlRotation().Vector());
	return true;
}

void ABFCharacter::Server_Melee_Implementation(FVector_NetQuantize Start, FVector_NetQuantizeNormal Direction)
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	// trust the client's eye position only when it is close to where the server sees the eyes
	FVector From = Start;
	const FVector Eyes = GetActorLocation() + FVector(0.f, 0.f, EyeZ);
	if (FVector::Dist(From, Eyes) > 120.f)
	{
		From = Eyes;
	}
	const FVector Dir = FVector(Direction).GetSafeNormal();

	FCollisionQueryParams Params(SCENE_QUERY_STAT(BFMelee), false, this);
	Params.bReturnPhysicalMaterial = true;
	FHitResult Hit;
	const bool bHit = World->SweepSingleByChannel(Hit, From, From + Dir * MeleeRange, FQuat::Identity, ECC_Visibility, FCollisionShape::MakeSphere(9.f), Params);
	FVector OnBoards;
	if (ABFWall* Boards = ABFWall::FindBoardsAhead(World, From, Dir, MeleeRange, OnBoards); Boards && (!bHit || (Hit.GetActor() != Boards && FVector::Dist(From, OnBoards) < Hit.Distance + 9.f)))
	{
		const FName Wood = Boards->GetSurfaceAt(OnBoards);
		Boards->Punch(OnBoards, Dir);
		Multicast_MeleeImpact(OnBoards, Wood, false);
		return;
	}
	if (!bHit)
	{
		return;
	}

	bool bDamagedSomething = false;
	FName Surface = UBFSoundLibrary::SurfaceNameOf(Hit.PhysMaterial.Get());
	if (ABFWall* Wall = Cast<ABFWall>(Hit.GetActor()))
	{
		Surface = Wall->GetSurfaceAt(Hit.ImpactPoint);
		Wall->Punch(Hit.ImpactPoint, Dir); // a hole as large as a fist, through both skins
	}
	else if (AActor* HitActor = Hit.GetActor())
	{
		UGameplayStatics::ApplyPointDamage(HitActor, MeleeDamage, Dir, Hit, GetController(), this, UDamageType::StaticClass());
		bDamagedSomething = HitActor->IsA<APawn>();
	}
	if (UPrimitiveComponent* Component = Hit.GetComponent())
	{
		if (Component->IsSimulatingPhysics())
		{
			Component->AddImpulseAtLocation(Dir * 18000.f, Hit.ImpactPoint);
		}
	}
	Multicast_MeleeImpact(Hit.ImpactPoint, Surface, bDamagedSomething);
}

void ABFCharacter::Multicast_MeleeImpact_Implementation(FVector_NetQuantize Location, FName Surface, bool bDamagedSomething)
{
	if (const UBFSoundLibrary* Library = UBFSoundLibrary::Get())
	{
		if (const FBFSurfaceSounds* Sounds = Library->FindSurfaceByName(Surface))
		{
			UBFSoundLibrary::PlayAt(this, UBFSoundLibrary::Pick(Sounds->Impacts), Location, 0.9f, FMath::FRandRange(0.93f, 1.05f));
		}
	}
	if (bDamagedSomething && IsLocalPlayer())
	{
		ShowHitMarker(false);
	}
}

void ABFCharacter::Input_Pause(const FInputActionValue& Value)
{
	if (ABFPlayerController* PC = Cast<ABFPlayerController>(Controller))
	{
		PC->TogglePauseMenu();
	}
}

// ---------------------------------------------------------------------------------------------
// stance, speed, stamina
// ---------------------------------------------------------------------------------------------
void ABFCharacter::OnStartCrouch(float HalfHeightAdjust, float ScaledHalfHeightAdjust)
{
	Super::OnStartCrouch(HalfHeightAdjust, ScaledHalfHeightAdjust);
	SyncEyeWithCapsule();
}

void ABFCharacter::OnEndCrouch(float HalfHeightAdjust, float ScaledHalfHeightAdjust)
{
	Super::OnEndCrouch(HalfHeightAdjust, ScaledHalfHeightAdjust);
	SyncEyeWithCapsule();
}

void ABFCharacter::SyncEyeWithCapsule()
{
	// on the ground the feet stay put, so the capsule centre moved by the change in half height:
	// keep the eye where it was for this frame, then let it glide to the new stance height
	const float NewHalfHeight = GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight();
	const UCharacterMovementComponent* Move = GetCharacterMovement();
	if (Move && Move->IsMovingOnGround())
	{
		EyeZ += LastCapsuleHalfHeight - NewHalfHeight;
	}
	LastCapsuleHalfHeight = NewHalfHeight;
	FirstPersonCamera->SetRelativeLocation(FVector(0.f, 0.f, EyeZ + LandDip));
}

float ABFCharacter::GetDesiredSpeed() const
{
	if (IsDowned())
	{
		// on the floor: a slow crawl, not while the hand is on the wound or a comrade is helping
		return bPressingWound || bBeingRevived ? 0.f : CrawlSpeed;
	}
	if (IsWorking() || GetUpLeft > 0.f)
	{
		return 0.f; // both hands on the work; still getting up
	}
	const EBFStance Stance = GetStance();
	float Speed = WalkSpeed;
	if (Stance == EBFStance::Prone)
	{
		// getting down takes a moment: no crawling until the body is on the ground
		Speed = FMath::Abs(EyeZ - EyeHeightProne) > 12.f ? 0.f : ProneSpeed;
	}
	else if (Stance == EBFStance::Crouching)
	{
		Speed = CrouchSpeed;
	}
	else if (bWantsSlow)
	{
		Speed = SlowWalkSpeed;
	}
	else if (WantsToSprint())
	{
		Speed = FMath::Lerp(WalkSpeed, SprintSpeed, FMath::Clamp(0.25f + SprintBuild, 0.f, 1.f)); // a few steps to full speed
	}
	if (Stance != EBFStance::Prone && !LastMoveInput.IsNearlyZero())
	{
		// backwards one is slower than forwards, sideways a little
		const FVector2D Way = LastMoveInput.GetSafeNormal();
		Speed *= Way.Y < 0.0 ? FMath::Lerp(0.93f, 0.8f, static_cast<float>(-Way.Y)) : FMath::Lerp(0.93f, 1.f, static_cast<float>(Way.Y));
	}
	Speed *= 1.f - 0.4f * LandSlow;
	// the heavier the armour, the slower the operator; lying down everybody crawls alike
	if (Stance != EBFStance::Prone && !Callsign.IsNone())
	{
		Speed *= BFOperators::SpeedScaleOf(Callsign);
	}
	if (Stance != EBFStance::Prone && AimAlpha > 0.f)
	{
		const float Aimed = Stance == EBFStance::Standing ? FMath::Min(Speed, AimSpeed) : Speed * AimSpeedMultiplier;
		Speed = FMath::Lerp(Speed, Aimed, AimAlpha);
	}
	return Speed;
}

bool ABFCharacter::WantsToSprint() const
{
	return bWantsSprint && !bWantsSlow && !bExhausted && !bWantsAim && LeanInput == 0 && LastMoveInput.Y > 0.5f && !Weapon->IsTriggerHeld()
		&& GetStance() == EBFStance::Standing && !IsWorking() && !IsDown();
}

void ABFCharacter::UpdateStamina(float DeltaSeconds, float Speed2D, bool bGrounded)
{
	const bool bSprinting = bGrounded && Speed2D > WalkSpeed + 25.f;
	if (bSprinting)
	{
		Stamina = FMath::Max(0.f, Stamina - DeltaSeconds / FMath::Max(SprintEndurance, 0.1f));
		StaminaRegenDelay = 1.2f;
		if (Stamina <= 0.f)
		{
			bExhausted = true; // out of breath: no sprint until a third of the bar is back
		}
	}
	else
	{
		StaminaRegenDelay -= DeltaSeconds;
		if (StaminaRegenDelay <= 0.f)
		{
			Stamina = FMath::Min(1.f, Stamina + DeltaSeconds / FMath::Max(StaminaRecoveryTime, 0.1f));
		}
		if (bExhausted && Stamina >= 0.35f)
		{
			bExhausted = false;
		}
	}
}

float ABFCharacter::ComputeLeanClearance(float Direction) const
{
	if (FMath::IsNearlyZero(Direction) || !GetWorld())
	{
		return 1.f;
	}
	const FRotator YawRotation(0.f, GetControlRotation().Yaw, 0.f);
	const FVector Right = FRotationMatrix(YawRotation).GetUnitAxis(EAxis::Y);
	const FVector Start = FirstPersonCamera->GetComponentLocation();
	const FVector End = Start + Right * (LeanDistance * Direction + 10.f * FMath::Sign(Direction));

	FCollisionQueryParams Params(SCENE_QUERY_STAT(BFLean), false, this);
	FHitResult Hit;
	if (GetWorld()->SweepSingleByChannel(Hit, Start, End, FQuat::Identity, ECC_Camera, FCollisionShape::MakeSphere(12.f), Params))
	{
		return FMath::Clamp(Hit.Time, 0.f, 1.f);
	}
	return 1.f;
}

// ---------------------------------------------------------------------------------------------
// footsteps and body sounds
// ---------------------------------------------------------------------------------------------
float ABFCharacter::StrideLengthForSpeed(float Speed)
{
	// cadence rises with speed: ~2 steps/s walking slowly, ~3.2 steps/s sprinting
	const float StepsPerSecond = FMath::Clamp(1.5f + Speed / 330.f, 1.4f, 3.2f);
	return FMath::Max(Speed, 1.f) / StepsPerSecond;
}

bool ABFCharacter::TraceGround(FHitResult& OutHit) const
{
	const UWorld* World = GetWorld();
	if (!World)
	{
		return false;
	}
	const FVector Start = GetActorLocation();
	const FVector End = Start - FVector(0.f, 0.f, GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + 40.f);
	FCollisionQueryParams Params(SCENE_QUERY_STAT(BFFootstep), false, this);
	Params.bReturnPhysicalMaterial = true;
	return World->LineTraceSingleByChannel(OutHit, Start, End, ECC_Visibility, Params);
}

void ABFCharacter::PlayFootstep(float Volume)
{
	FHitResult Hit;
	const UBFSoundLibrary* Library = UBFSoundLibrary::Get();
	if (!Library || !TraceGround(Hit))
	{
		return;
	}
	if (const FBFSurfaceSounds* Sounds = Library->FindSurface(Hit.PhysMaterial.Get()))
	{
		const bool bSelf = IsLocalPlayer(); // own steps: no 3D panning, a little quieter
		UBFSoundLibrary::PlayAt(this, UBFSoundLibrary::Pick(Sounds->Footsteps), Hit.ImpactPoint,
			Volume * Sounds->Volume * (bSelf ? 0.55f : 1.f), Sounds->Pitch * FMath::FRandRange(0.94f, 1.06f), bSelf);
	}
}

void ABFCharacter::PlayBodySound(const TArray<TObjectPtr<USoundBase>>& List, float Volume)
{
	UBFSoundLibrary::PlayAt(this, UBFSoundLibrary::Pick(List), GetActorLocation(), Volume, FMath::FRandRange(0.94f, 1.06f), IsLocalPlayer());
}

void ABFCharacter::UpdateFootsteps(float DeltaSeconds, float Speed2D, bool bGrounded)
{
	const float Stride = StrideLengthForSpeed(Speed2D);
	if (!bGrounded)
	{
		return;
	}
	if (Speed2D < 25.f)
	{
		StepDistance = Stride * 0.55f; // the first step comes soon after setting off
		return;
	}

	StepDistance += Speed2D * DeltaSeconds;
	if (StepDistance >= Stride)
	{
		StepDistance = FMath::Fmod(StepDistance, Stride);
		++StepCount;
		const EBFStance Stance = GetStance();
		if (Stance == EBFStance::Prone)
		{
			if (const UBFSoundLibrary* Library = UBFSoundLibrary::Get())
			{
				PlayBodySound(Library->Cloth, 0.3f); // crawling: fabric on the floor, no footsteps
			}
		}
		else
		{
			float Volume = FMath::GetMappedRangeValueClamped(FVector2D(SlowWalkSpeed, SprintSpeed), FVector2D(0.25f, 1.f), Speed2D);
			if (Stance == EBFStance::Crouching)
			{
				Volume *= 0.6f;
			}
			PlayFootstep(Volume);
			if (HasAuthority() && Volume > 0.3f)
			{
				// who walks slowly or crouching is not heard
				ABFBotController::HearStep(GetWorld(), GetActorLocation(), Side, Volume);
			}
		}
	}
	// head bob in step with the feet: one bounce per step, one sway per stride
	BobPhase = PI * (StepCount + StepDistance / FMath::Max(Stride, 1.f));
}

void ABFCharacter::Landed(const FHitResult& Hit)
{
	Super::Landed(Hit);
	const float FallSpeed = MaxFallSpeed;
	MaxFallSpeed = 0.f;
	if (FallSpeed > 250.f)
	{
		LandDipVelocity -= FMath::Clamp(FallSpeed * 0.12f, 0.f, 140.f); // knees absorb the landing
		LandSlow = FMath::GetMappedRangeValueClamped(FVector2D(250.f, 700.f), FVector2D(0.6f, 1.f), FallSpeed);
		PlayFootstep(FMath::Clamp(FallSpeed / 700.f, 0.5f, 1.2f));
	}
}

// ---------------------------------------------------------------------------------------------
// interaction
// ---------------------------------------------------------------------------------------------
void ABFCharacter::UpdateInteractionFocus()
{
	FocusedInteractable = nullptr;
	const UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	if (Rope)
	{
		FocusedInteractable = Rope; // both hands are taken: only the rope can be let go
		return;
	}
	// a comrade on the floor: enough to be close and look at them
	if (ABFCharacter* Comrade = FindDownedComrade())
	{
		FocusedInteractable = Comrade;
		return;
	}
	const FVector Start = FirstPersonCamera->GetComponentLocation();
	// the hostage: the one who has them can let go at any moment; the others take them by looking at them from close by
	if (const ABFMatchState* Match = ABFMatchState::Get(this))
	{
		if (ABFHostage* Hostage = Match->GetHostage(); Hostage && Hostage->CanInteract(this))
		{
			const FVector To = Hostage->GetSightPoint() - Start;
			const float Angle = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(static_cast<float>(FVector::DotProduct(To.GetSafeNormal(), GetControlRotation().Vector())), -1.f, 1.f)));
			FCollisionQueryParams Clear(SCENE_QUERY_STAT(BFHostage), false, this);
			Clear.AddIgnoredActor(Hostage);
			if (Hostage->GetEscort() == this
				|| (To.Size() <= Hostage->GetReach() && Angle < 35.f && !World->LineTraceTestByChannel(Start, Hostage->GetSightPoint(), ECC_Visibility, Clear)))
			{
				FocusedInteractable = Hostage;
				return;
			}
		}
	}
	const FVector End = Start + GetControlRotation().Vector() * FMath::Max(InteractRange, 260.f);
	FCollisionQueryParams Params(SCENE_QUERY_STAT(BFInteract), false, this);
	FHitResult Hit;
	if (World->LineTraceSingleByChannel(Hit, Start, End, ECC_Visibility, Params))
	{
		AActor* HitActor = Hit.GetActor();
		const IBFInteractable* Interactable = Cast<IBFInteractable>(HitActor);
		const float Reach = Interactable && Interactable->GetReach() > 0.f ? Interactable->GetReach() : InteractRange;
		if (Interactable && Hit.Distance <= Reach && Interactable->CanInteract(this))
		{
			FocusedInteractable = HitActor;
			return;
		}
	}
	// an opening without its boards: there is nothing to touch yet, looking through it is enough
	for (TActorIterator<ABFWall> It(World); It; ++It)
	{
		if (!It->IsBarricade() || !It->IsGone())
		{
			continue;
		}
		const FVector To = It->GetMiddle() - Start;
		const FVector View = GetControlRotation().Vector();
		if (To.Size() > It->GetReach() + 25.f || FVector::DotProduct(To.GetSafeNormal2D(), View.GetSafeNormal2D()) < 0.85 || FMath::Abs(View.Z) > 0.75 || !It->CanInteract(this))
		{
			continue;
		}
		FCollisionQueryParams Clear(SCENE_QUERY_STAT(BFBoards), false, this);
		if (!World->LineTraceTestByChannel(Start, FVector(It->GetMiddle().X, It->GetMiddle().Y, Start.Z), ECC_Visibility, Clear))
		{
			FocusedInteractable = *It;
			return;
		}
	}
	for (TActorIterator<ABFRopeWall> It(World); It; ++It)
	{
		if (It->IsLookedAt(Start, GetControlRotation().Vector()) && It->CanInteract(this))
		{
			FocusedInteractable = *It;
			return;
		}
	}
	// the operator's own drones: no need to aim exactly at something as small as a shoe, only to be close and look there
	const ABFPlayerState* Who = GetPlayerState<ABFPlayerState>();
	float BestAngle = 24.f;
	for (ABFDrone* Drone : Who ? Who->Drones->GetDeployed() : TArray<ABFDrone*>())
	{
		const FVector To = Drone->GetActorLocation() - Start;
		const float Angle = FMath::RadiansToDegrees(FMath::Acos(FVector::DotProduct(To.GetSafeNormal(), GetControlRotation().Vector())));
		if (To.Size() > PickUpRange || Angle > BestAngle || !Drone->CanInteract(this))
		{
			continue;
		}
		FCollisionQueryParams Clear(SCENE_QUERY_STAT(BFPickUp), false, this);
		Clear.AddIgnoredActor(Drone);
		if (!World->LineTraceTestByChannel(Start, Drone->GetActorLocation(), ECC_Visibility, Clear))
		{
			BestAngle = Angle;
			FocusedInteractable = Drone;
		}
	}
}

ABFCharacter* ABFCharacter::FindDownedComrade() const
{
	UWorld* World = GetWorld();
	const FVector Eye = FirstPersonCamera->GetComponentLocation();
	const FVector Look = GetControlRotation().Vector();
	ABFCharacter* Best = nullptr;
	float BestAngle = 35.f;
	for (TActorIterator<ABFCharacter> It(World); It; ++It)
	{
		ABFCharacter* Other = *It;
		if (Other == this || !Other->CanInteract(this))
		{
			continue;
		}
		// the body lies along the floor: its middle and its chest both count
		for (const FVector& Spot : { Other->GetActorLocation(), Other->GetChest() })
		{
			const FVector To = Spot - Eye;
			const float Angle = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(static_cast<float>(FVector::DotProduct(To.GetSafeNormal(), Look)), -1.f, 1.f)));
			if (To.Size() > Other->GetReach() || Angle >= BestAngle)
			{
				continue;
			}
			FCollisionQueryParams Clear(SCENE_QUERY_STAT(BFRevive), false, this);
			Clear.AddIgnoredActor(Other);
			if (!World->LineTraceTestByChannel(Eye, Spot, ECC_Visibility, Clear))
			{
				BestAngle = Angle;
				Best = Other;
			}
		}
	}
	return Best;
}

FText ABFCharacter::GetFocusedPrompt() const
{
	// with the round decided there is nothing left to do with the hands
	const ABFMatchState* Match = ABFMatchState::Get(this);
	if (Match && (Match->GetPhase() == EBFPhase::RoundOver || Match->GetPhase() == EBFPhase::Ended))
	{
		return FText::GetEmpty();
	}
	if (const IBFInteractable* Interactable = Cast<IBFInteractable>(FocusedInteractable.Get()))
	{
		return Interactable->GetInteractPrompt(this);
	}
	return FText::GetEmpty();
}

void ABFCharacter::ApplyUserSettings()
{
	if (const UBFGameUserSettings* Settings = UBFGameUserSettings::Get())
	{
		LookSensitivity = Settings->MouseSensitivity;
		HipFOV = Settings->FieldOfView;
		AimFOV = Settings->FieldOfView * 0.75f;
		bHoldToCrouch = Settings->bHoldToCrouch;
	}
}

// ---------------------------------------------------------------------------------------------
// per frame
// ---------------------------------------------------------------------------------------------
void ABFCharacter::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	const bool bLocal = IsLocalPlayer();
	if (bLocal)
	{
		ApplyUserSettings();
		// recoil: quick up, and when the trigger is let go two fifths of it comes back by itself
		const FVector2D Push = RecoilPending * FMath::Min(1.f, DeltaSeconds * 26.f);
		RecoilPending -= Push;
		RecoilToRecover += Push * 0.4f;
		FVector2D Back = FVector2D::ZeroVector;
		if (!Weapon->IsTriggerHeld())
		{
			Back = RecoilToRecover * FMath::Min(1.f, DeltaSeconds * 7.f);
			RecoilToRecover -= Back;
		}
		if (!Push.IsNearlyZero() || !Back.IsNearlyZero())
		{
			FRotator View = Controller->GetControlRotation();
			View.Pitch = FMath::Clamp(FRotator::NormalizeAxis(View.Pitch) + Push.X - Back.X, -85.f, 85.f);
			View.Yaw += Push.Y - Back.Y;
			Controller->SetControlRotation(View);
		}
	}
	DownAlpha = FMath::FInterpTo(DownAlpha, IsOut() ? 1.f : 0.f, DeltaSeconds, 5.f);
	FloorAlpha = FMath::FInterpTo(FloorAlpha, IsDowned() ? 1.f : 0.f, DeltaSeconds, 4.f);
	GetUpLeft = FMath::Max(0.f, GetUpLeft - DeltaSeconds);
	if (HasAuthority() && IsDowned())
	{
		UpdateBleeding(DeltaSeconds);
	}

	// the sight comes up in the time of the weapon; after a sprint the weapon needs a moment before it can fire
	const bool bVault = IsVaulting();
	const bool bCanAim = bWantsAim && !Weapon->IsReloading() && !Weapon->IsSwapping() && !bVault;
	AimAlpha = FMath::FInterpConstantTo(AimAlpha, bCanAim && RaiseLeft <= 0.f ? 1.f : 0.f, DeltaSeconds, bCanAim ? 1.f / FMath::Max(Weapon->AimSeconds, 0.05f) : 7.f);
	const bool bRunning = WantsToSprint() && GetVelocity().SizeSquared2D() > FMath::Square(0.6f * WalkSpeed) && !bVault;
	if (bRunning)
	{
		SprintBuild = FMath::Min(1.f, SprintBuild + DeltaSeconds / 0.5f);
		RaiseLeft = SprintBuild > 0.35f ? Weapon->RaiseSeconds : 0.f;
	}
	else
	{
		SprintBuild = FMath::Max(0.f, SprintBuild - DeltaSeconds / 0.15f);
		RaiseLeft = bVault ? Weapon->RaiseSeconds : FMath::Max(0.f, RaiseLeft - DeltaSeconds);
	}
	LandSlow = FMath::Max(0.f, LandSlow - DeltaSeconds / 0.45f);
	ViewKnockSpeed += (-ViewKnock * 190.0 - ViewKnockSpeed * 17.0) * FMath::Min(DeltaSeconds, 0.05f);
	ViewKnock += ViewKnockSpeed * FMath::Min(DeltaSeconds, 0.05f);
	if (bLocal)
	{
		VaultCheck -= DeltaSeconds;
		if (VaultCheck <= 0.f)
		{
			VaultCheck = 0.1f;
			FBFVault Way;
			bCanVault = !IsDown() && !IsWorking() && !bVault && GetBFMovement() && GetBFMovement()->FindVault(Way);
			bVaultRoof = Way.bRoof;
			bVaultWindow = Way.bWindow;
		}
	}

	UCharacterMovementComponent* Move = GetCharacterMovement();
	const float Speed2D = GetVelocity().Size2D();
	const bool bGrounded = Move->IsMovingOnGround();
	const EBFStance Stance = GetStance();

	if (HasAuthority())
	{
		bIsProne = Stance == EBFStance::Prone;
	}
	if (Stance != LastStance)
	{
		if (const UBFSoundLibrary* Library = UBFSoundLibrary::Get())
		{
			PlayBodySound(Library->Cloth, Stance == EBFStance::Prone || LastStance == EBFStance::Prone ? 0.75f : 0.4f);
		}
		LastStance = Stance;
		AimAlpha *= 0.55f; // bobbing up and down in a duel costs the aim
	}

	UpdateStamina(DeltaSeconds, Speed2D, bGrounded);
	const float Desired = GetDesiredSpeed();
	Move->MaxWalkSpeed = Desired;
	Move->MaxWalkSpeedCrouched = Desired;

	// lean, limited by walls; not possible while lying down
	const float LeanDirection = Stance == EBFStance::Prone ? 0.f : static_cast<float>(LeanInput);
	LeanAlpha = FMath::FInterpTo(LeanAlpha, LeanDirection * ComputeLeanClearance(LeanDirection), DeltaSeconds, 9.f);

	// eye height glides to the stance height; going to or from the ground is slower
	const float EyeTarget = (bUpsideDown ? -62.f : Stance == EBFStance::Prone ? EyeHeightProne : (Stance == EBFStance::Crouching ? EyeHeightCrouched : EyeHeightStanding))
		- (bVault && Stance == EBFStance::Standing ? 42.f * FMath::Sin(UE_PI * GetVaultAlpha()) : 0.f); // gathered up, under the head of a window
	EyeZ = FMath::FInterpTo(EyeZ, EyeTarget, DeltaSeconds, FMath::Abs(EyeTarget - EyeZ) > 35.f ? 4.5f : 11.f);

	// landing dip: damped spring back to rest
	LandDipVelocity += (-LandDip * 120.f - LandDipVelocity * 16.f) * DeltaSeconds;
	LandDip += LandDipVelocity * DeltaSeconds;
	FirstPersonCamera->SetRelativeLocation(FVector(0.f, 0.f, EyeZ + LandDip));

	// field of view: aim narrows it, a sprint widens it a little
	const float SprintBoost = (bGrounded && Speed2D > WalkSpeed + 30.f) ? 4.f : 0.f;
	CurrentFOV = FMath::FInterpTo(CurrentFOV, bWantsAim ? AimFOV : HipFOV + SprintBoost, DeltaSeconds, 10.f);

	UpdateRopeLine();
	if (!bGrounded && !bVault && !IsOnRope())
	{
		MaxFallSpeed = FMath::Max(MaxFallSpeed, static_cast<float>(-GetVelocity().Z));
	}

	UpdateFootsteps(DeltaSeconds, Speed2D, bGrounded);
	BobWeight = FMath::FInterpTo(BobWeight, (bGrounded && Speed2D > 30.f) ? FMath::Clamp(Speed2D / SprintSpeed, 0.15f, 1.f) : 0.f, DeltaSeconds, 6.f);
	MeleeKick = FMath::FInterpTo(MeleeKick, 0.f, DeltaSeconds, 7.f);
	HitMarkerAlpha = FMath::Max(0.f, HitMarkerAlpha - DeltaSeconds * 2.5f);
	BreathPhase += DeltaSeconds * (bExhausted ? 2.6f : 1.1f);

	if (HasAuthority() && Work.Target)
	{
		UpdateWork();
	}
	if (bLocal && !IsDown())
	{
		UpdateInteractionFocus();
	}
	else
	{
		FocusedInteractable = nullptr;
	}
}

void ABFCharacter::CalcCamera(float DeltaTime, FMinimalViewInfo& OutResult)
{
	Super::CalcCamera(DeltaTime, OutResult);
	if (Shown.bOn)
	{
		// not now: what these eyes saw a few seconds ago
		ShownFOV = FMath::FInterpTo(ShownFOV, Shown.bAim ? AimFOV : HipFOV, DeltaTime, 10.f);
		OutResult.Location = Shown.Eye;
		OutResult.Rotation = Shown.View;
		OutResult.FOV = ShownFOV;
		OutResult.PostProcessBlendWeight = 1.f;
		OutResult.PostProcessSettings.bOverride_ColorSaturation = true;
		OutResult.PostProcessSettings.ColorSaturation = FVector4(1.f, 1.f, 1.f, 0.55f);
		OutResult.PostProcessSettings.bOverride_VignetteIntensity = true;
		OutResult.PostProcessSettings.VignetteIntensity = 0.75f;
		FirstPerson->Place(DeltaTime, OutResult);
		return;
	}
	ShownFOV = HipFOV;

	const FRotator YawRotation(0.f, OutResult.Rotation.Yaw, 0.f);
	const FVector Right = FRotationMatrix(YawRotation).GetUnitAxis(EAxis::Y);
	const bool bProne = GetStance() == EBFStance::Prone;

	const float Bob = HeadBobAmount * BobWeight * (bExhausted ? 1.35f : 1.f);
	// walking bounces once per step and sways once per stride; crawling rolls more than it bounces
	const FVector BobOffset = bProne
		? Right * (FMath::Sin(BobPhase) * 1.6f * Bob) + FVector(0.f, 0.f, FMath::Abs(FMath::Cos(BobPhase)) * 0.4f * Bob)
		: Right * (FMath::Sin(BobPhase) * 0.6f * Bob) + FVector(0.f, 0.f, FMath::Abs(FMath::Cos(BobPhase)) * 1.1f * Bob);
	// breathing: barely visible at rest, clear when out of breath
	const float Breath = FMath::Sin(BreathPhase) * (bExhausted ? 0.35f : 0.08f);

	OutResult.Location += Right * (LeanDistance * LeanAlpha) + FVector(0.f, 0.f, -FMath::Abs(LeanAlpha) * 5.f + Breath) + BobOffset;
	// a positive roll tips the head to the right and so turns the picture to the LEFT: leaning right has to turn
	// the picture to the right, like the body, or it feels as if the operator went the other way
	OutResult.Rotation.Roll += -LeanViewTilt * LeanAlpha + (bProne ? FMath::Sin(BobPhase) * 1.2f * BobWeight : 0.f);
	const float Climb = FMath::Sin(UE_PI * GetVaultAlpha());
	OutResult.Rotation.Pitch += -MeleeKick * 2.2f + Breath * 0.4f + ViewKnock.X - 5.f * Climb;
	OutResult.Rotation.Yaw += MeleeKick * 1.2f + ViewKnock.Y;
	OutResult.Rotation.Roll += ViewKnock.Z + 4.f * Climb;
	OutResult.FOV = CurrentFOV;
	if (FloorAlpha > 0.001f)
	{
		// on the floor and bleeding: lying on one side, and the colours go with the blood, at the pace of the heart
		const float Lost = 1.f - FMath::Clamp(Blood / DownedBlood, 0.f, 1.f);
		const float Beat = 0.5f + 0.5f * FMath::Sin(static_cast<float>(GetWorld()->GetTimeSeconds()) * (3.2f + 3.f * Lost));
		OutResult.Rotation.Roll += 16.f * FloorAlpha;
		OutResult.PostProcessBlendWeight = 1.f;
		OutResult.PostProcessSettings.bOverride_ColorSaturation = true;
		OutResult.PostProcessSettings.ColorSaturation = FVector4(1.f, 1.f, 1.f, 1.f - (0.35f + 0.45f * Lost) * FloorAlpha);
		OutResult.PostProcessSettings.bOverride_SceneColorTint = true;
		OutResult.PostProcessSettings.SceneColorTint = FMath::Lerp(FLinearColor::White, FLinearColor(1.f, 0.8f, 0.78f), FloorAlpha);
		OutResult.PostProcessSettings.bOverride_VignetteIntensity = true;
		OutResult.PostProcessSettings.VignetteIntensity = 0.4f + (0.55f + 0.25f * Lost + 0.15f * Beat) * FloorAlpha;
		OutResult.PostProcessSettings.bOverride_SceneFringeIntensity = true;
		OutResult.PostProcessSettings.SceneFringeIntensity = 2.5f * FloorAlpha * (0.4f + 0.6f * Lost);
	}
	if (DownAlpha > 0.001f)
	{
		// on the ground, on one side; the colours go away
		const float Floor = static_cast<float>(GetActorLocation().Z) - GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + 24.f;
		OutResult.Location.Z = FMath::Lerp(OutResult.Location.Z, static_cast<double>(Floor), static_cast<double>(DownAlpha));
		OutResult.Rotation.Roll += 62.f * DownAlpha;
		OutResult.PostProcessBlendWeight = 1.f;
		OutResult.PostProcessSettings.bOverride_ColorSaturation = true;
		OutResult.PostProcessSettings.ColorSaturation = FVector4(1.f, 1.f, 1.f, 1.f - 0.85f * DownAlpha);
		OutResult.PostProcessSettings.bOverride_VignetteIntensity = true;
		OutResult.PostProcessSettings.VignetteIntensity = 0.4f + 0.9f * DownAlpha;
	}
	// the arms and the rifle follow the finished view, so they never lag behind it
	FirstPerson->Place(DeltaTime, OutResult);
}

#undef LOCTEXT_NAMESPACE
