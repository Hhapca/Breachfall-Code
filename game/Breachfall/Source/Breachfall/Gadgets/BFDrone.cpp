#include "Gadgets/BFDrone.h"

#include "Breachfall.h"
#include "Camera/CameraComponent.h"
#include "Camera/CameraTypes.h"
#include "Components/AudioComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Game/BFMatchState.h"
#include "Game/BFPlayerState.h"
#include "Gadgets/BFGadgetLibrary.h"
#include "Gadgets/BFObservationTool.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Net/UnrealNetwork.h"
#include "Player/BFPlayerController.h"
#include "Weapons/BFImpactEffect.h"

#define LOCTEXT_NAMESPACE "BFDrone"

namespace BFDroneShape
{
	constexpr float Radius = 10.f;
	/** The movement component keeps every capsule about two centimetres off the floor: the wheels have to touch it. */
	constexpr float FloorGap = 2.1f;
	constexpr float WheelRadius = 4.2f;
	/** Axles, from the middle of the body (the same numbers as tools/blender/make_gadgets.py). */
	constexpr float AxleX = 6.6f;
	constexpr float AxleY = 7.4f;
	/** A hand's breadth behind the nose: against a wall or a step the picture has to stay whole. */
	const FVector EyeOffset(5.f, 0.f, 2.f);
}

ABFDrone::ABFDrone(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer.DoNotCreateDefaultSubobject(ACharacter::MeshComponentName))
{
	PrimaryActorTick.bCanEverTick = true;

	GetCapsuleComponent()->InitCapsuleSize(BFDroneShape::Radius, BFDroneShape::Radius);
	// nobody trips over it and it does not push anybody; bullets find it
	GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
	GetCapsuleComponent()->SetCollisionResponseToChannel(BFCollision::Projectile, ECR_Block);

	bUseControllerRotationYaw = true;
	bUseControllerRotationPitch = false;
	bUseControllerRotationRoll = false;

	Eye = CreateDefaultSubobject<UCameraComponent>(TEXT("Eye"));
	Eye->SetupAttachment(GetCapsuleComponent());
	Eye->SetRelativeLocation(BFDroneShape::EyeOffset);
	Eye->bUsePawnControlRotation = true;
	Eye->SetFieldOfView(96.f);
	// a small wide-angle camera: darker edges, a little colour fringing and grain, cold tint
	FPostProcessSettings& Look = Eye->PostProcessSettings;
	Look.bOverride_VignetteIntensity = true;
	Look.VignetteIntensity = 0.75f;
	Look.bOverride_SceneFringeIntensity = true;
	Look.SceneFringeIntensity = 0.7f;
	Look.bOverride_FilmGrainIntensity = true;
	Look.FilmGrainIntensity = 0.45f;
	Look.bOverride_ColorSaturation = true;
	Look.ColorSaturation = FVector4(0.72f, 0.80f, 0.90f, 1.f);
	Look.bOverride_SceneColorTint = true;
	Look.SceneColorTint = FLinearColor(0.90f, 0.98f, 1.06f);
	// the sensor gets used to a dark room at once, an eye would need seconds
	Look.bOverride_AutoExposureSpeedUp = true;
	Look.AutoExposureSpeedUp = 20.f;
	Look.bOverride_AutoExposureSpeedDown = true;
	Look.AutoExposureSpeedDown = 20.f;
	Look.bOverride_MotionBlurAmount = true;
	Look.MotionBlurAmount = 0.2f;

	Chassis = CreateDefaultSubobject<USceneComponent>(TEXT("Chassis"));
	Chassis->SetupAttachment(GetCapsuleComponent());
	Chassis->SetRelativeLocation(FVector(0.f, 0.f, -BFDroneShape::Radius - BFDroneShape::FloorGap));

	auto MakePart = [this](const TCHAR* Name)
	{
		UStaticMeshComponent* Part = CreateDefaultSubobject<UStaticMeshComponent>(Name);
		Part->SetupAttachment(Chassis);
		Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Part->SetGenerateOverlapEvents(false);
		Part->bAffectDistanceFieldLighting = false; // see BFOperatorBody: it moves all the time
		Part->bAffectDynamicIndirectLighting = false;
		// the eye is inside the body: who drives it does not see wheels and bumper, only their shadow
		Part->SetOwnerNoSee(true);
		Part->SetCastHiddenShadow(true);
		return Part;
	};
	Body = MakePart(TEXT("Body"));
	for (int32 Index = 0; Index < 4; ++Index)
	{
		UStaticMeshComponent* Wheel = MakePart(*FString::Printf(TEXT("Wheel%d"), Index));
		const float Side = Index % 2 == 0 ? -1.f : 1.f;
		Wheel->SetRelativeLocation(FVector(Index < 2 ? BFDroneShape::AxleX : -BFDroneShape::AxleX, Side * BFDroneShape::AxleY, BFDroneShape::WheelRadius));
		Wheel->SetRelativeRotation(FRotator(0.f, Side > 0.f ? 0.f : 180.f, 0.f));
		Wheels.Add(Wheel);
	}

	Glow = CreateDefaultSubobject<UPointLightComponent>(TEXT("Glow"));
	Glow->SetupAttachment(Chassis);
	Glow->SetRelativeLocation(FVector(3.f, 0.f, 15.f));
	Glow->SetIntensityUnits(ELightUnits::Candelas);
	Glow->SetIntensity(0.12f);
	Glow->SetLightColor(FLinearColor(0.16f, 0.58f, 1.f));
	Glow->SetAttenuationRadius(70.f);
	Glow->SetCastShadows(false);

	Motor = CreateDefaultSubobject<UAudioComponent>(TEXT("Motor"));
	Motor->SetupAttachment(GetCapsuleComponent());
	Motor->bAutoActivate = false;

	UCharacterMovementComponent* Move = GetCharacterMovement();
	Move->MaxWalkSpeed = CruiseSpeed;
	Move->MaxAcceleration = 1300.f;
	Move->BrakingDecelerationWalking = 900.f;
	Move->GroundFriction = 5.f;
	Move->JumpZVelocity = 345.f; // about 60 cm: a step, the seat of a sofa
	Move->AirControl = 0.35f;
	Move->MaxStepHeight = 5.f;
	Move->SetWalkableFloorAngle(50.f);
	Move->bRunPhysicsWithNoController = true; // it lands and stops by itself after a throw
	Move->bEnablePhysicsInteraction = false;
	Move->Mass = 1.4f;
}

void ABFDrone::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ABFDrone, Kit);
	DOREPLIFETIME(ABFDrone, Unit);
	DOREPLIFETIME_CONDITION(ABFDrone, Boost, COND_SkipOwner); // the driver's machine counts for itself
	DOREPLIFETIME(ABFDrone, bWrecked);
}

void ABFDrone::Setup(UBFDroneKit* InKit, int32 InUnit, const FBFDroneBoost& InBoost)
{
	Kit = InKit;
	Unit = InUnit;
	Boost = InBoost;
}

void ABFDrone::BeginPlay()
{
	Super::BeginPlay();
	EyeRotation = GetActorRotation();
	if (const UBFGadgetLibrary* Library = UBFGadgetLibrary::Get())
	{
		Body->SetStaticMesh(Library->DroneBody);
		for (UStaticMeshComponent* Wheel : Wheels)
		{
			Wheel->SetStaticMesh(Library->DroneWheel);
		}
		if (Library->DroneMotor)
		{
			Motor->SetSound(Library->DroneMotor);
			Motor->AttenuationSettings = UBFGadgetLibrary::QuietAttenuation();
			Motor->SetVolumeMultiplier(0.f);
			Motor->Play();
		}
	}
}

// ---------------------------------------------------------------------------------------------
// driving
// ---------------------------------------------------------------------------------------------
void ABFDrone::PawnClientRestart()
{
	Super::PawnClientRestart();
	if (ABFPlayerController* Player = Cast<ABFPlayerController>(GetController()))
	{
		Player->GetObservationTool()->TakeKeys();
	}
}

void ABFDrone::UnPossessed()
{
	EyeRotation = GetControlRotation();
	bBoostHeld = false;
	Super::UnPossessed();
}

void ABFDrone::Drive(const FVector2D& Axis)
{
	if (bWrecked || !Controller)
	{
		return;
	}
	const FRotationMatrix Facing(FRotator(0.f, GetControlRotation().Yaw, 0.f));
	AddMovementInput(Facing.GetUnitAxis(EAxis::X), Axis.Y);
	AddMovementInput(Facing.GetUnitAxis(EAxis::Y), Axis.X);
}

void ABFDrone::Hop()
{
	if (!bWrecked)
	{
		Jump();
	}
}

void ABFDrone::SetBoostHeld(bool bHeld)
{
	bBoostHeld = bHeld;
	if (!HasAuthority())
	{
		Server_SetBoostHeld(bHeld);
	}
}

void ABFDrone::Server_SetBoostHeld_Implementation(bool bHeld)
{
	bBoostHeld = bHeld;
}

void ABFDrone::OnJumped_Implementation()
{
	Super::OnJumped_Implementation();
	if (const UBFGadgetLibrary* Library = UBFGadgetLibrary::Get())
	{
		UBFGadgetLibrary::PlayQuietAt(this, Library->DroneJump, GetActorLocation(), 0.5f);
	}
}

void ABFDrone::Landed(const FHitResult& Hit)
{
	Super::Landed(Hit);
	const float FallSpeed = FMath::Abs(static_cast<float>(LastVelocity.Z));
	BounceVelocity -= FMath::Min(FallSpeed * 0.10f, 42.f);
	if (FallSpeed > 120.f)
	{
		if (const UBFGadgetLibrary* Library = UBFGadgetLibrary::Get())
		{
			UBFGadgetLibrary::PlayQuietAt(this, Library->DroneLand, GetActorLocation(), FMath::Clamp(FallSpeed / 600.f, 0.2f, 0.8f));
		}
	}
}

void ABFDrone::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	if (!bWrecked && (HasAuthority() || IsLocallyControlled()))
	{
		// the reserve is spent only while the wheels are really pushed
		const ABFMatchState* Match = ABFMatchState::Get(this);
		const double Now = Match ? Match->GetServerWorldTimeSeconds() : GetWorld()->GetTimeSeconds();
		const bool bPushing = !GetCharacterMovement()->GetCurrentAcceleration().IsNearlyZero();
		const bool bWas = bBoosting;
		bBoosting = Boost.Advance(Now, DeltaSeconds, bBoostHeld && bPushing);
		if (bBoosting && !bWas)
		{
			if (const UBFGadgetLibrary* Library = UBFGadgetLibrary::Get())
			{
				UBFGadgetLibrary::PlayQuietAt(this, Library->DroneBoost, GetActorLocation(), 0.45f);
			}
		}
		GetCharacterMovement()->MaxWalkSpeed = bBoosting ? BoostSpeed : CruiseSpeed;
	}
	UpdateChassis(DeltaSeconds);
	LastVelocity = GetVelocity();
}

void ABFDrone::UpdateChassis(float DeltaSeconds)
{
	const FVector Velocity = GetActorRotation().UnrotateVector(GetVelocity());
	const float Speed = static_cast<float>(Velocity.Size2D());
	if (bWrecked)
	{
		return;
	}
	if (DeltaSeconds > UE_SMALL_NUMBER)
	{
		const FVector Pull = GetActorRotation().UnrotateVector(GetVelocity() - LastVelocity) / DeltaSeconds;
		const FVector2D Target(FMath::Clamp(Pull.X / 1300.f, -1.0, 1.0), FMath::Clamp(Pull.Y / 1300.f, -1.0, 1.0));
		Lean = FMath::Vector2DInterpTo(Lean, Target, DeltaSeconds, 9.f);
	}
	BounceVelocity += (-Bounce * 420.f - BounceVelocity * 18.f) * DeltaSeconds;
	Bounce += BounceVelocity * DeltaSeconds;
	// small wheels on tiles and grass: the body shivers a little with the speed
	RollingPhase += Speed * DeltaSeconds * 0.35f;
	const float Shiver = GetCharacterMovement()->IsMovingOnGround() ? FMath::Sin(RollingPhase) * 0.10f * FMath::Min(Speed / CruiseSpeed, 1.5f) : 0.f;

	Chassis->SetRelativeLocation(FVector(0.f, 0.f, -BFDroneShape::Radius - BFDroneShape::FloorGap + FMath::Max(Bounce, -2.f) + Shiver));
	Chassis->SetRelativeRotation(FRotator(Lean.X * 5.f, 0.f, -Lean.Y * 5.f));

	// forwards the wheels roll; sideways they steer, like on casters
	const float Along = FMath::Abs(Velocity.X) > 5.f ? static_cast<float>(Velocity.X) : Speed * FMath::Sign(static_cast<float>(Velocity.X));
	WheelAngle = FMath::Fmod(WheelAngle + FMath::RadiansToDegrees(Along * DeltaSeconds / BFDroneShape::WheelRadius), 360.f);
	for (int32 Index = 0; Index < Wheels.Num(); ++Index)
	{
		const bool bRight = Index % 2 != 0;
		// the left wheels are turned half way round: they spin the other way in their own frame
		Wheels[Index]->SetRelativeRotation(FRotator(bRight ? -WheelAngle : WheelAngle, bRight ? 0.f : 180.f, 0.f));
	}

	if (Motor->IsPlaying())
	{
		const float Push = FMath::Min(Speed / CruiseSpeed, 2.f);
		Motor->SetVolumeMultiplier(FMath::FInterpTo(Motor->VolumeMultiplier, FMath::Clamp(Push, 0.f, 1.f) * 0.42f, DeltaSeconds, 8.f));
		Motor->SetPitchMultiplier(FMath::FInterpTo(Motor->PitchMultiplier, 0.75f + 0.35f * Push, DeltaSeconds, 6.f));
	}
}

void ABFDrone::CalcCamera(float DeltaTime, FMinimalViewInfo& OutResult)
{
	Super::CalcCamera(DeltaTime, OutResult);
	if (!Controller)
	{
		OutResult.Rotation = EyeRotation;
	}
	const float Speed = static_cast<float>(GetVelocity().Size2D());
	const float Push = FMath::Min(Speed / CruiseSpeed, 2.f);
	OutResult.Location.Z += FMath::Max(Bounce, -3.f) + FMath::Sin(RollingPhase * 0.7f) * 0.12f * Push;
	OutResult.Rotation.Pitch += Lean.X * 1.2f;
	OutResult.Rotation.Roll += Lean.Y * 1.5f;
	OutResult.PerspectiveNearClipPlane = 1.f; // the nose touches the walls: without this they would open up
	if (bWrecked)
	{
		OutResult.Rotation.Roll += 24.f;
	}
}

FTransform ABFDrone::GetEyeTransform() const
{
	return FTransform(Controller ? GetControlRotation() : EyeRotation, Eye->GetComponentLocation());
}

// ---------------------------------------------------------------------------------------------
// damage, pick up
// ---------------------------------------------------------------------------------------------
float ABFDrone::TakeDamage(float DamageAmount, const FDamageEvent& DamageEvent, AController* EventInstigator, AActor* DamageCauser)
{
	const float Damage = Super::TakeDamage(DamageAmount, DamageEvent, EventInstigator, DamageCauser);
	if (HasAuthority() && !bWrecked && DamageAmount > 0.f)
	{
		Wreck();
	}
	return Damage;
}

void ABFDrone::Wreck()
{
	bWrecked = true;
	bBoosting = false;
	if (Kit)
	{
		Kit->NoteDestroyed(this);
	}
	if (ABFMatchState* Match = ABFMatchState::Get(this))
	{
		Match->Unmark(this);
	}
	OnRep_Wrecked();
	ForceNetUpdate();
}

void ABFDrone::OnRep_Wrecked()
{
	if (!bWrecked)
	{
		return;
	}
	Motor->Stop();
	Glow->SetVisibility(false);
	GetCapsuleComponent()->SetCollisionResponseToChannel(BFCollision::Projectile, ECR_Ignore);
	GetCharacterMovement()->StopMovementImmediately();
	GetCharacterMovement()->MaxWalkSpeed = 0.f;
	Chassis->SetRelativeRotation(FRotator(-11.f, 0.f, 24.f));
	if (Wheels.Num() > 0)
	{
		Wheels[0]->AddRelativeLocation(FVector(7.f, -6.f, 0.f)); // one wheel comes off
		Wheels[0]->SetRelativeRotation(FRotator(0.f, 0.f, 82.f));
	}
	if (const UBFGadgetLibrary* Library = UBFGadgetLibrary::Get())
	{
		UBFGadgetLibrary::PlayQuietAt(this, Library->DeviceBreak, GetActorLocation(), 0.9f);
		if (Library->DroneWreckMaterial)
		{
			Body->SetMaterialByName(TEXT("Luce"), Library->DroneWreckMaterial);
		}
	}
	ABFImpactEffect::SpawnBurst(GetWorld(), GetActorLocation(), FVector::UpVector, EBFImpact::Electric);
}

FText ABFDrone::GetDeviceName() const
{
	return FText::Format(LOCTEXT("DroneName", "DRONE {0}"), FText::AsNumber(Unit + 1));
}

FText ABFDrone::GetInteractPrompt(const ACharacter* User) const
{
	return LOCTEXT("PickUp", "Riprendi il drone");
}

bool ABFDrone::CanInteract(const ACharacter* User) const
{
	const ABFPlayerState* Player = User ? User->GetPlayerState<ABFPlayerState>() : nullptr;
	return Player && !bWrecked && Kit && Player->Drones == Kit;
}

void ABFDrone::Interact(ACharacter* User)
{
	if (CanInteract(User))
	{
		if (const UBFGadgetLibrary* Library = UBFGadgetLibrary::Get())
		{
			UBFGadgetLibrary::PlayQuietAt(User, Library->DronePickUp, GetActorLocation(), 0.6f);
		}
		Kit->PickUp(this);
	}
}

#undef LOCTEXT_NAMESPACE
