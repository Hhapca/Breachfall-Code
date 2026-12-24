#include "Player/BFCharacterMovement.h"

#include "Components/CapsuleComponent.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "World/BFBreakableGlass.h"
#include "Player/BFCharacter.h"
#include "World/BFDoor.h"
#include "World/BFRopeWall.h"
#include "World/BFWall.h"

namespace
{
	/** Saved move that also remembers the prone request, so replays and the server see it. */
	class FSavedMove_BF : public FSavedMove_Character
	{
	public:
		typedef FSavedMove_Character Super;

		uint8 bSavedWantsToProne : 1;
		uint8 bSavedWantsToVault : 1;

		FSavedMove_BF() : bSavedWantsToProne(0), bSavedWantsToVault(0) {}

		virtual void Clear() override
		{
			Super::Clear();
			bSavedWantsToProne = 0;
			bSavedWantsToVault = 0;
		}

		virtual uint8 GetCompressedFlags() const override
		{
			uint8 Flags = Super::GetCompressedFlags();
			if (bSavedWantsToProne)
			{
				Flags |= FLAG_Custom_0;
			}
			if (bSavedWantsToVault)
			{
				Flags |= FLAG_Custom_1;
			}
			return Flags;
		}

		virtual bool CanCombineWith(const FSavedMovePtr& NewMove, ACharacter* InCharacter, float MaxDelta) const override
		{
			const FSavedMove_BF* Next = static_cast<const FSavedMove_BF*>(NewMove.Get());
			if (bSavedWantsToProne != Next->bSavedWantsToProne || bSavedWantsToVault != Next->bSavedWantsToVault)
			{
				return false;
			}
			return Super::CanCombineWith(NewMove, InCharacter, MaxDelta);
		}

		virtual void SetMoveFor(ACharacter* C, float InDeltaTime, FVector const& NewAccel, FNetworkPredictionData_Client_Character& ClientData) override
		{
			Super::SetMoveFor(C, InDeltaTime, NewAccel, ClientData);
			if (const UBFCharacterMovement* Movement = Cast<UBFCharacterMovement>(C->GetCharacterMovement()))
			{
				bSavedWantsToProne = Movement->bWantsToProne;
				bSavedWantsToVault = Movement->bWantsToVault;
			}
		}

		virtual void PrepMoveFor(ACharacter* C) override
		{
			Super::PrepMoveFor(C);
			if (UBFCharacterMovement* Movement = Cast<UBFCharacterMovement>(C->GetCharacterMovement()))
			{
				Movement->bWantsToProne = bSavedWantsToProne;
				Movement->bWantsToVault = bSavedWantsToVault;
			}
		}
	};

	class FNetworkPredictionData_Client_BF : public FNetworkPredictionData_Client_Character
	{
	public:
		explicit FNetworkPredictionData_Client_BF(const UCharacterMovementComponent& ClientMovement)
			: FNetworkPredictionData_Client_Character(ClientMovement)
		{
		}

		virtual FSavedMovePtr AllocateNewMove() override
		{
			return FSavedMovePtr(new FSavedMove_BF());
		}
	};
}

UBFCharacterMovement::UBFCharacterMovement()
{
	bWantsToProne = false;
	bWantsToVault = false;
	NavAgentProps.bCanCrouch = true;
	SetCrouchedHalfHeight(CrouchHalfHeight);
}

FNetworkPredictionData_Client* UBFCharacterMovement::GetPredictionData_Client() const
{
	if (ClientPredictionData == nullptr)
	{
		UBFCharacterMovement* MutableThis = const_cast<UBFCharacterMovement*>(this);
		MutableThis->ClientPredictionData = new FNetworkPredictionData_Client_BF(*this);
	}
	return ClientPredictionData;
}

void UBFCharacterMovement::UpdateFromCompressedFlags(uint8 Flags)
{
	Super::UpdateFromCompressedFlags(Flags);
	bWantsToProne = (Flags & FSavedMove_Character::FLAG_Custom_0) != 0;
	bWantsToVault = (Flags & FSavedMove_Character::FLAG_Custom_1) != 0;
}

float UBFCharacterMovement::HalfHeightFor(EBFStance Stance) const
{
	switch (Stance)
	{
	case EBFStance::Prone:
		return ProneHalfHeight;
	case EBFStance::Crouching:
		return CrouchHalfHeight;
	default:
		break;
	}
	const ACharacter* Default = CharacterOwner ? CharacterOwner->GetClass()->GetDefaultObject<ACharacter>() : nullptr;
	return Default && Default->GetCapsuleComponent() ? Default->GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight() : 92.f;
}

EBFStance UBFCharacterMovement::GetStance() const
{
	if (!CharacterOwner || !CharacterOwner->GetCapsuleComponent() || !IsCrouching())
	{
		return EBFStance::Standing;
	}
	return CharacterOwner->GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight() <= ProneHalfHeight + 1.f
		? EBFStance::Prone : EBFStance::Crouching;
}

void UBFCharacterMovement::UpdateCharacterStateBeforeMovement(float DeltaSeconds)
{
	// replaces the engine's crouch-only logic; proxies receive their stance through replication
	if (!CharacterOwner || CharacterOwner->GetLocalRole() == ROLE_SimulatedProxy)
	{
		return;
	}

	if (bWantsToVault)
	{
		bWantsToVault = false;
		FBFVault Way;
		if (!IsVaulting() && FindVault(Way))
		{
			StartVault(Way);
		}
	}
	if (IsVaulting())
	{
		return; // the body keeps its height until it is on the other side
	}
	if (IsOnRope())
	{
		return;
	}

	EBFStance Target = EBFStance::Standing;
	if (CanCrouchInCurrentState())
	{
		if (bWantsToProne && IsMovingOnGround())
		{
			Target = EBFStance::Prone;
		}
		else if (bWantsToCrouch || bWantsToProne) // asked for prone in the air: crouch until landing
		{
			Target = EBFStance::Crouching;
		}
	}
	if (Target != GetStance())
	{
		TrySetStance(Target);
	}
}

bool UBFCharacterMovement::TrySetStance(EBFStance Target)
{
	if (Target == EBFStance::Standing)
	{
		UnCrouch(false); // grows from the current height, refuses when the head would hit something
		return !IsCrouching();
	}

	const float Previous = GetCrouchedHalfHeight();
	const float Wanted = HalfHeightFor(Target);
	SetCrouchedHalfHeight(Wanted);
	Crouch(false);
	const bool bChanged = FMath::IsNearlyEqual(CharacterOwner->GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight(), Wanted, 0.5f);
	if (!bChanged)
	{
		SetCrouchedHalfHeight(Previous); // no room (e.g. prone under a table asking to crouch): stay
	}
	return bChanged;
}

float UBFCharacterMovement::GetMaxSpeed() const
{
	const float Speed = Super::GetMaxSpeed();
	return (IsMovingOnGround() && IsProne()) ? FMath::Min(Speed, MaxProneSpeed) : Speed;
}

float UBFCharacterMovement::GetMaxBrakingDeceleration() const
{
	// a runner needs a step more to stop than somebody walking; aiming or walking one stops where one wants
	const float Braking = Super::GetMaxBrakingDeceleration();
	return IsMovingOnGround() && Velocity.SizeSquared2D() > FMath::Square(420.f) ? Braking * 0.6f : Braking;
}

bool UBFCharacterMovement::FindVault(FBFVault& Out) const
{
	const UWorld* World = GetWorld();
	if (IsOnRope())
	{
		return FindRopeWay(Out);
	}
	if (!World || !CharacterOwner || !UpdatedComponent || !IsMovingOnGround() || GetStance() == EBFStance::Prone)
	{
		return false;
	}
	const float Radius = CharacterOwner->GetCapsuleComponent()->GetScaledCapsuleRadius();
	const float Half = CharacterOwner->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	const FVector Centre = UpdatedComponent->GetComponentLocation();
	const double Floor = Centre.Z - Half;
	const FVector Ahead = FRotator(0.f, CharacterOwner->GetActorRotation().Yaw, 0.f).Vector();
	FCollisionQueryParams Params(SCENE_QUERY_STAT(BFVault), false, CharacterOwner);
	FBFVault Way;

	// what is in front, at some heights between the step and the chest; panes do not count
	double Face = UE_BIG_NUMBER;
	for (const float Height : { 52.f, 74.f, 96.f, 116.f })
	{
		const FVector From(Centre.X, Centre.Y, Floor + Height);
		for (int32 Layer = 0; Layer < 4; ++Layer)
		{
			FHitResult Hit;
			if (!World->SweepSingleByChannel(Hit, From, From + Ahead * (Radius + VaultReach), FQuat::Identity, ECC_Pawn, FCollisionShape::MakeSphere(11.f), Params))
			{
				break;
			}
			AActor* Thing = Hit.GetActor();
			if (Thing && Thing->IsA<ABFBreakableGlass>())
			{
				Params.AddIgnoredActor(Thing);
				Way.Panes.AddUnique(Thing);
				continue;
			}
			if (Hit.bStartPenetrating || !Thing || Thing->IsA<APawn>() || Thing->IsA<ABFDoor>())
			{
				return false;
			}
			if (FVector::DotProduct(Hit.ImpactNormal.GetSafeNormal2D(), Ahead) < -0.5 || FMath::Abs(Hit.ImpactNormal.Z) > 0.7)
			{
				Face = FMath::Min(Face, FVector::DotProduct(Hit.ImpactPoint - Centre, Ahead));
			}
			break;
		}
	}
	if (Face > Radius + VaultReach + 12.0)
	{
		return false;
	}

	// its top, all the way to the other side
	const FVector Line(Centre.X, Centre.Y, Floor);
	double Top = -UE_BIG_NUMBER;
	double Beyond = -1.0;
	constexpr double Deepest = 90.0;
	for (double Step = Face + 4.0; Step <= Face + Deepest; Step += 6.0)
	{
		const FVector At = Line + Ahead * Step;
		FHitResult Hit;
		const bool bHit = World->LineTraceSingleByChannel(Hit, At + FVector(0.0, 0.0, MaxVault + 4.0), At - FVector(0.0, 0.0, 170.0), ECC_Pawn, Params);
		if (Hit.bStartPenetrating)
		{
			return false; // it goes on higher up: a wall, the post of a window
		}
		const double Height = bHit ? Hit.ImpactPoint.Z - Floor : -170.0;
		if (Top > 0.0 && Height < Top - 30.0)
		{
			Beyond = Step;
			break;
		}
		Top = FMath::Max(Top, Height);
	}
	if (Top < MinVault || Top > MaxVault)
	{
		return false;
	}

	// where it ends: on the floor of the other side, or on top of something deep
	Way.bOnto = Beyond < 0.0;
	const double Landing = Way.bOnto ? Face + Radius + 8.0 : Beyond + Radius + 6.0;
	const FVector Over = Line + Ahead * Landing;
	FHitResult Ground;
	if (!World->LineTraceSingleByChannel(Ground, Over + FVector(0.0, 0.0, Top + 6.0), Over - FVector(0.0, 0.0, 170.0), ECC_Pawn, Params)
		|| Ground.bStartPenetrating || Ground.ImpactNormal.Z < 0.7f)
	{
		return false;
	}
	const auto HasRoom = [&](const FVector& Feet, float Wide, float Tall)
	{
		return !World->OverlapBlockingTestByChannel(Feet + FVector(0.0, 0.0, Tall + 3.0), FQuat::Identity, ECC_Pawn, FCollisionShape::MakeCapsule(Wide, Tall), Params);
	};
	const FVector End = Ground.ImpactPoint;
	if (!HasRoom(End, Radius - 1.f, HalfHeightFor(EBFStance::Standing)))
	{
		if (!HasRoom(End, Radius - 1.f, CrouchHalfHeight))
		{
			return false;
		}
		Way.bLow = true;
	}
	// a body gathered up has to pass above it
	const double Middle = Way.bOnto ? Landing : 0.5 * (Face + Beyond);
	const FVector Crest = Line + Ahead * Middle + FVector(0.0, 0.0, Top);
	if (!HasRoom(Crest, 22.f, 38.f))
	{
		return false;
	}

	Way.From = Line;
	Way.Top = Crest;
	Way.To = End;
	Way.Ahead = Ahead;
	Way.Height = static_cast<float>(Top);
	Way.Seconds = 0.5f + 0.4f * static_cast<float>(Top) / MaxVault;
	Out = Way;
	return true;
}

void UBFCharacterMovement::StartVault(const FBFVault& Way)
{
	Vault = Way;
	Vault.Time = 0.f;
	if (CharacterOwner->HasAuthority())
	{
		for (const TWeakObjectPtr<AActor>& Pane : Vault.Panes)
		{
			if (ABFBreakableGlass* Glass = Cast<ABFBreakableGlass>(Pane.Get()); Glass && !Glass->IsBroken())
			{
				Glass->Break(Glass->GetActorLocation(), Vault.Ahead);
			}
			else if (ABFWall* Boards = Cast<ABFWall>(Pane.Get()))
			{
				Boards->BreakDown(Vault.Ahead);
			}
		}
	}
	SetMovementMode(MOVE_Custom, VaultMode);
}

void UBFCharacterMovement::OnMovementModeChanged(EMovementMode PreviousMode, uint8 PreviousCustomMode)
{
	Super::OnMovementModeChanged(PreviousMode, PreviousCustomMode);
	if (PreviousMode == MOVE_Custom && PreviousCustomMode == RopeMode && !IsOnRope())
	{
		// the ground, a window, the roof or a fall: however it ends, the rope is let go
		Rope = nullptr;
		if (ABFCharacter* Operator = Cast<ABFCharacter>(CharacterOwner); Operator && Operator->HasAuthority())
		{
			Operator->SetRope(nullptr);
		}
	}
}

void UBFCharacterMovement::SetRope(ABFRopeWall* Wall)
{
	if (!Wall)
	{
		if (IsOnRope())
		{
			Velocity = FVector::ZeroVector;
			SetMovementMode(MOVE_Falling);
		}
		return;
	}
	bWantsToCrouch = false;
	bWantsToProne = false;
	TrySetStance(EBFStance::Standing);
	Rope = Wall;
	HookTime = 0.f;
	Velocity = FVector::ZeroVector;
	SetMovementMode(MOVE_Custom, RopeMode);
}

void UBFCharacterMovement::PhysRope(float DeltaTime)
{
	const ABFRopeWall* Wall = Rope.Get();
	const ABFCharacter* Operator = Cast<ABFCharacter>(CharacterOwner);
	if (!Wall || !Operator || Operator->IsDown())
	{
		SetMovementMode(MOVE_Falling);
		return;
	}
	const FVector Before = UpdatedComponent->GetComponentLocation();
	if (HookTime < RopeHook)
	{
		// the hook: from where it stands to where it hangs (from the roof, over the edge)
		HookTime += DeltaTime;
		const double Way = FMath::Clamp(static_cast<double>(DeltaTime) / FMath::Max(RopeHook - HookTime + DeltaTime, 0.001), 0.0, 1.0);
		MoveUpdatedComponent((Wall->HangNear(Before) - Before) * Way, UpdatedComponent->GetComponentQuat(), false);
		Velocity = FVector::ZeroVector;
		return;
	}
	const FVector Along = Wall->GetActorRightVector();
	const FVector Wish = Acceleration.GetSafeNormal();
	const float Pace = Operator->IsAiming() ? 0.55f : Operator->WantsToHurry() ? 1.5f : 1.f;
	const double Up = FVector::DotProduct(Wish, FVector::UpVector);
	const FVector Wanted = Along * (FVector::DotProduct(Wish, Along) * RopeUp * Pace) + FVector::UpVector * (Up * (Up > 0.0 ? RopeUp : RopeDown) * Pace);
	Velocity = FMath::VInterpTo(Velocity, Wanted, DeltaTime, 9.f);

	// along the wall, always at the same distance from it, and never past its ends or its top
	const FVector Local = Wall->GetActorTransform().InverseTransformPosition(Before + Velocity * DeltaTime);
	const FVector Next = Wall->HangAt(static_cast<float>(Local.Y), static_cast<float>(Local.Z));
	FHitResult Hit;
	SafeMoveUpdatedComponent(Next - Before, UpdatedComponent->GetComponentQuat(), true, Hit);
	if (Hit.IsValidBlockingHit())
	{
		if (Hit.ImpactNormal.Z > 0.7f && Next.Z < Before.Z)
		{
			Velocity = FVector::ZeroVector;
			SetMovementMode(MOVE_Walking); // the feet are on the ground
			return;
		}
		SlideAlongSurface(Next - Before, 1.f - Hit.Time, Hit.Normal, Hit, true);
	}
	Velocity = (UpdatedComponent->GetComponentLocation() - Before) / DeltaTime;
}

bool UBFCharacterMovement::FindRopeWay(FBFVault& Out) const
{
	const UWorld* World = GetWorld();
	const ABFRopeWall* Wall = Rope.Get();
	if (!World || !Wall || !CharacterOwner || HookTime < RopeHook)
	{
		return false;
	}
	const FTransform& Frame = Wall->GetActorTransform();
	const float Half = CharacterOwner->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	const float Radius = CharacterOwner->GetCapsuleComponent()->GetScaledCapsuleRadius();
	const FVector Body = Frame.InverseTransformPosition(UpdatedComponent->GetComponentLocation());
	FBFVault Way;
	Way.From = UpdatedComponent->GetComponentLocation() - FVector(0.0, 0.0, Half);
	Way.Ahead = -Wall->GetOut();
	FCollisionQueryParams Params(SCENE_QUERY_STAT(BFRopeWay), false, CharacterOwner);
	const auto HasRoom = [&](const FVector& Feet, float Tall)
	{
		return !World->OverlapBlockingTestByChannel(Feet + FVector(0.0, 0.0, Tall + 3.0), FQuat::Identity, ECC_Pawn, FCollisionShape::MakeCapsule(Radius - 1.f, Tall), Params);
	};

	// the hands on the edge of the roof
	if (Body.Z > Wall->GetHighest() - 25.f)
	{
		Way.Top = Frame.TransformPosition(FVector(8.0, Body.Y, Wall->Height));
		FHitResult Ground;
		const FVector Place = Frame.TransformPosition(FVector(-62.0, Body.Y, Wall->Height));
		if (World->LineTraceSingleByChannel(Ground, Place + FVector(0.0, 0.0, 40.0), Place - FVector(0.0, 0.0, 40.0), ECC_Pawn, Params)
			&& !Ground.bStartPenetrating && HasRoom(Ground.ImpactPoint, HalfHeightFor(EBFStance::Standing)))
		{
			Way.To = Ground.ImpactPoint;
			Way.bOnto = true;
			Way.bRoof = true;
			Way.Seconds = 0.9f;
			Out = Way;
			return true;
		}
	}

	// a window, straight in front of the body or a little beside, above or below it: panes and boards do not count
	constexpr double Inside = -72.0;
	for (const float Up : { 0.f, -25.f, 25.f, -50.f, 50.f, -75.f })
	{
		for (const float Aside : { 0.f, 22.f, -22.f, 44.f, -44.f })
		{
			const FVector Start = Frame.TransformPosition(FVector(Body.X, Body.Y + Aside, Body.Z + Up));
			const FVector End = Frame.TransformPosition(FVector(Inside, Body.Y + Aside, Body.Z + Up));
			FCollisionQueryParams Through = Params;
			TArray<TWeakObjectPtr<AActor>> Broken;
			bool bClear = false;
			for (int32 Layer = 0; Layer < 6; ++Layer)
			{
				FHitResult Hit;
				if (!World->SweepSingleByChannel(Hit, Start, End, FQuat::Identity, ECC_Pawn, FCollisionShape::MakeCapsule(20.f, 36.f), Through))
				{
					bClear = true;
					break;
				}
				AActor* Thing = Hit.GetActor();
				const ABFWall* Boards = Cast<ABFWall>(Thing);
				if (!Thing || Hit.bStartPenetrating || !(Thing->IsA<ABFBreakableGlass>() || (Boards && Boards->IsBarricade() && Boards->bWindow)))
				{
					break;
				}
				Through.AddIgnoredActor(Thing);
				Broken.AddUnique(Thing);
			}
			if (!bClear)
			{
				continue;
			}
			// the sill under it, then the floor of the room
			const FVector Middle = Frame.TransformPosition(FVector(-10.0, Body.Y + Aside, Body.Z + Up));
			FHitResult Sill;
			const bool bSill = World->LineTraceSingleByChannel(Sill, Middle, Middle - FVector(0.0, 0.0, 130.0), ECC_Pawn, Through);
			FHitResult Ground;
			if (!World->LineTraceSingleByChannel(Ground, End, End - FVector(0.0, 0.0, 330.0), ECC_Pawn, Through) || Ground.bStartPenetrating || Ground.ImpactNormal.Z < 0.7f)
			{
				continue;
			}
			if (!HasRoom(Ground.ImpactPoint, HalfHeightFor(EBFStance::Standing)))
			{
				if (!HasRoom(Ground.ImpactPoint, CrouchHalfHeight))
				{
					continue;
				}
				Way.bLow = true;
			}
			Way.Top = bSill ? Sill.ImpactPoint : Middle - FVector(0.0, 0.0, 40.0);
			Way.To = Ground.ImpactPoint;
			Way.Panes = Broken;
			Way.bWindow = true;
			Way.Seconds = 0.75f;
			Out = Way;
			return true;
		}
	}
	return false;
}

void UBFCharacterMovement::PhysCustom(float DeltaTime, int32 Iterations)
{
	if (CustomMovementMode == RopeMode && DeltaTime >= MIN_TICK_TIME)
	{
		PhysRope(DeltaTime);
		return;
	}
	if (CustomMovementMode != VaultMode || DeltaTime < MIN_TICK_TIME)
	{
		Super::PhysCustom(DeltaTime, Iterations);
		return;
	}
	Vault.Time += DeltaTime;
	const float Alpha = GetVaultAlpha();
	// hands on it and up first, then over, then down; the legs give way at the end
	const double Rise = FMath::InterpEaseOut(0.0, 1.0, static_cast<double>(FMath::Clamp(Alpha / 0.45f, 0.f, 1.f)), 1.8);
	const double Drop = FMath::InterpEaseIn(0.0, 1.0, static_cast<double>(FMath::Clamp((Alpha - 0.58f) / 0.42f, 0.f, 1.f)), 1.7);
	FVector Feet;
	if (Alpha < 0.52f)
	{
		Feet = FMath::Lerp(Vault.From, Vault.Top, FMath::InterpEaseIn(0.0, 1.0, static_cast<double>(Alpha / 0.52f), 1.25));
	}
	else
	{
		Feet = FMath::Lerp(Vault.Top, Vault.To, static_cast<double>((Alpha - 0.52f) / 0.48f));
	}
	const double Crest = Vault.Top.Z + 3.0;
	Feet.Z = Alpha < 0.52f ? FMath::Lerp(Vault.From.Z, Crest, Rise) : FMath::Lerp(Crest, Vault.To.Z, Drop);
	const float Half = CharacterOwner->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	const FVector Delta = Feet + FVector(0.0, 0.0, Half + 2.0) - UpdatedComponent->GetComponentLocation();
	MoveUpdatedComponent(Delta, UpdatedComponent->GetComponentQuat(), false);
	Velocity = Delta / DeltaTime;
	if (Alpha >= 1.f)
	{
		Velocity = Vault.Ahead * (Vault.bOnto ? 80.0 : 260.0);
		SetMovementMode(MOVE_Walking);
		if (Vault.bLow)
		{
			bWantsToCrouch = true;
			TrySetStance(EBFStance::Crouching);
		}
	}
}

bool UBFCharacterMovement::CanAttemptJump() const
{
	return GetStance() == EBFStance::Standing && Super::CanAttemptJump();
}
