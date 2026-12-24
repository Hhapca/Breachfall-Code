#include "Gadgets/BFVision.h"

#include "Engine/World.h"
#include "EngineUtils.h"
#include "Gadgets/BFDrone.h"
#include "Gadgets/BFSecurityCamera.h"
#include "Player/BFCharacter.h"
#include "World/BFBreakableGlass.h"

EBFSide BFVision::SideOf(const AActor* Actor)
{
	if (const ABFCharacter* Operator = Cast<ABFCharacter>(Actor))
	{
		return Operator->GetSide();
	}
	const IBFObservationDevice* Device = Cast<IBFObservationDevice>(Actor);
	return Device ? Device->GetDeviceSide() : EBFSide::None;
}

bool BFVision::IsActive(const AActor* Actor)
{
	if (!IsValid(Actor))
	{
		return false;
	}
	if (const ABFCharacter* Operator = Cast<ABFCharacter>(Actor))
	{
		return !Operator->IsDown();
	}
	const IBFObservationDevice* Device = Cast<IBFObservationDevice>(Actor);
	return Device && Device->IsDeviceWorking();
}

bool BFVision::CanSee(const UWorld* World, const FVector& Eye, const AActor* Target, const AActor* Viewer)
{
	if (!World || !Target)
	{
		return false;
	}
	// head, chest and hips of an operator; the middle of anything small
	TArray<FVector, TInlineAllocator<3>> Points;
	float Radius = 0.f;
	float HalfHeight = 0.f;
	Target->GetSimpleCollisionCylinder(Radius, HalfHeight);
	const FVector Middle = Target->GetActorLocation();
	if (HalfHeight > 25.f)
	{
		// who leans out shows the head and the shoulders, not the legs
		const ABFCharacter* Person = Cast<ABFCharacter>(Target);
		const FVector Lean = Person ? Person->GetLeanOffset() : FVector::ZeroVector;
		const float Way = Person && Person->IsUpsideDown() ? -1.f : 1.f;
		Points.Add(Middle + FVector(0.f, 0.f, Way * (HalfHeight - 18.f)) + Lean);
		Points.Add(Middle + FVector(0.f, 0.f, Way * HalfHeight * 0.35f) + 0.75 * Lean);
		Points.Add(Middle - FVector(0.f, 0.f, Way * HalfHeight * 0.25f));
	}
	else
	{
		Points.Add(Middle);
	}

	FCollisionQueryParams Params(SCENE_QUERY_STAT(BFVision), false, Viewer);
	Params.AddIgnoredActor(Target);
	for (const FVector& Point : Points)
	{
		for (int32 Layer = 0; Layer < 5; ++Layer)
		{
			FHitResult Hit;
			if (!World->LineTraceSingleByChannel(Hit, Eye, Point, ECC_Visibility, Params))
			{
				return true;
			}
			if (!Hit.GetActor() || !Hit.GetActor()->IsA<ABFBreakableGlass>())
			{
				break;
			}
			Params.AddIgnoredActor(Hit.GetActor());
		}
	}
	return false;
}

AActor* BFVision::FindEnemy(const UWorld* World, const FTransform& Eye, EBFSide ViewerSide, float HalfAngle, float Range,
	const AActor* Viewer, bool bOperators, bool bDrones)
{
	const EBFSide EnemySide = BFMatch::Opponent(ViewerSide);
	if (!World || EnemySide == EBFSide::None)
	{
		return nullptr;
	}
	const FVector From = Eye.GetLocation();
	const FVector Forward = Eye.GetUnitAxis(EAxis::X);
	AActor* Best = nullptr;
	float BestAngle = TNumericLimits<float>::Max();
	for (TActorIterator<APawn> It(World); It; ++It)
	{
		AActor* Candidate = *It;
		const bool bIsDrone = Candidate->IsA<ABFDrone>();
		if (Candidate == Viewer || (bIsDrone ? !bDrones : !bOperators) || SideOf(Candidate) != EnemySide || !IsActive(Candidate))
		{
			continue;
		}
		const FVector To = Candidate->GetActorLocation() - From;
		const float Distance = static_cast<float>(To.Size());
		if (Distance < 1.f || Distance > Range)
		{
			continue;
		}
		const float Angle = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(static_cast<float>(FVector::DotProduct(To / Distance, Forward)), -1.f, 1.f)));
		const float Size = FMath::RadiansToDegrees(FMath::Atan2(static_cast<float>(Candidate->GetSimpleCollisionHalfHeight()) * 0.8f, Distance));
		if (Angle - Size > HalfAngle || Angle >= BestAngle || !CanSee(World, From, Candidate, Viewer))
		{
			continue;
		}
		Best = Candidate;
		BestAngle = Angle;
	}
	return Best;
}

bool BFVision::LookPoint(const UWorld* World, const FTransform& Eye, float Range, const AActor* Viewer, FVector& OutPoint)
{
	if (!World)
	{
		return false;
	}
	const FVector From = Eye.GetLocation();
	FCollisionQueryParams Params(SCENE_QUERY_STAT(BFLookPoint), false, Viewer);
	for (int32 Layer = 0; Layer < 5; ++Layer)
	{
		FHitResult Hit;
		if (!World->LineTraceSingleByChannel(Hit, From, From + Eye.GetUnitAxis(EAxis::X) * Range, ECC_Visibility, Params))
		{
			return false;
		}
		if (!Hit.GetActor() || !Hit.GetActor()->IsA<ABFBreakableGlass>())
		{
			OutPoint = Hit.ImpactPoint;
			return true;
		}
		Params.AddIgnoredActor(Hit.GetActor());
	}
	return false;
}
