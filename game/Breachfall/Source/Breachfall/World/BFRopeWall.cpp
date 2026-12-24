#include "World/BFRopeWall.h"

#include "Components/SceneComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Game/BFMatchState.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Player/BFCharacter.h"

#define LOCTEXT_NAMESPACE "BFRopeWall"

ABFRopeWall::ABFRopeWall()
{
	PrimaryActorTick.bCanEverTick = false;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
}

bool ABFRopeWall::CanInteract(const ACharacter* User) const
{
	const ABFCharacter* Operator = Cast<ABFCharacter>(User);
	const ABFMatchState* Match = ABFMatchState::Get(this);
	if (!Operator || Operator->IsDown() || !Match || Operator->IsVaulting())
	{
		return false;
	}
	if (Operator->IsOnRope())
	{
		return Operator->GetRope() == this;
	}
	const EBFPhase Phase = Match->GetPhase();
	if (Phase != EBFPhase::Free && (Operator->GetSide() != EBFSide::Attack || (Phase != EBFPhase::Action && Phase != EBFPhase::Planted)))
	{
		return false; // who defends has no rope
	}
	if (!Operator->GetCharacterMovement()->IsMovingOnGround())
	{
		return false;
	}
	const FVector Local = GetActorTransform().InverseTransformPosition(Operator->GetActorLocation());
	const double Feet = Local.Z - Operator->GetSimpleCollisionHalfHeight();
	if (FMath::Abs(Local.Y) > Width * 0.5)
	{
		return false;
	}
	const bool bBelow = Local.X > 0.0 && Local.X < 190.0 && Feet < Height * 0.5;
	const bool bAbove = Local.X > -150.0 && Local.X < 30.0 && FMath::Abs(Feet - Height) < 40.0;
	return bBelow || bAbove;
}

bool ABFRopeWall::IsLookedAt(const FVector& Eye, const FVector& View) const
{
	const double Out = FVector::DotProduct(View.GetSafeNormal2D(), GetOut());
	const bool bAbove = GetActorTransform().InverseTransformPosition(Eye).Z > Height;
	return bAbove ? Out > 0.3 : Out < -0.5;
}

FText ABFRopeWall::GetInteractPrompt(const ACharacter* User) const
{
	const ABFCharacter* Operator = Cast<ABFCharacter>(User);
	if (Operator && Operator->IsOnRope())
	{
		return LOCTEXT("Leave", "LASCIA LA CORDA");
	}
	const bool bAbove = Operator && Operator->GetActorLocation().Z > GetActorLocation().Z + Height;
	return bAbove ? LOCTEXT("Down", "CALATI CON LA CORDA") : LOCTEXT("Take", "AGGANCIA LA CORDA");
}

void ABFRopeWall::Interact(ACharacter* User)
{
	ABFCharacter* Operator = Cast<ABFCharacter>(User);
	if (HasAuthority() && Operator && CanInteract(User))
	{
		Operator->SetRope(Operator->IsOnRope() ? nullptr : this);
	}
}

FVector ABFRopeWall::HangAt(float Along, float Up) const
{
	const float Side = FMath::Max(0.f, Width * 0.5f - 45.f);
	return GetActorTransform().TransformPosition(FVector(Off, FMath::Clamp(Along, -Side, Side), FMath::Min(Up, GetHighest())));
}

FVector ABFRopeWall::HangNear(const FVector& Where) const
{
	const FVector Local = GetActorTransform().InverseTransformPosition(Where);
	return HangAt(static_cast<float>(Local.Y), static_cast<float>(Local.Z) + 25.f);
}

ABFRopeWall* ABFRopeWall::Nearest(const UWorld* World, const FVector& Where, float Reach)
{
	ABFRopeWall* Best = nullptr;
	double Least = Reach;
	for (TActorIterator<ABFRopeWall> It(World); It; ++It)
	{
		const FVector Local = It->GetActorTransform().InverseTransformPosition(Where);
		if (FMath::Abs(Local.Y) < It->Width * 0.5 && FMath::Abs(Local.X) < Least)
		{
			Least = FMath::Abs(Local.X);
			Best = *It;
		}
	}
	return Best;
}

#undef LOCTEXT_NAMESPACE
