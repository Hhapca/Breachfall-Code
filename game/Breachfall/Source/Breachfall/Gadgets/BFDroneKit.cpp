#include "Gadgets/BFDroneKit.h"

#include "Engine/World.h"
#include "Gadgets/BFDrone.h"
#include "GameFramework/Actor.h"
#include "Net/UnrealNetwork.h"

bool FBFDroneBoost::Advance(double Now, float DeltaSeconds, bool bWanted)
{
	if (Used > 0.f && Now >= WindowEnds)
	{
		Used = 0.f; // the 30 seconds are over: the whole reserve is back
	}
	if (!bWanted || Used >= MaxSeconds)
	{
		return false;
	}
	if (Used <= 0.f)
	{
		WindowEnds = Now + WindowSeconds;
	}
	const bool bFits = Used + DeltaSeconds <= MaxSeconds + UE_KINDA_SMALL_NUMBER; // never a moment more than 3 seconds
	Used = FMath::Min(MaxSeconds, Used + DeltaSeconds);
	return bFits;
}

float FBFDroneBoost::GetReserve(double Now) const
{
	return Used > 0.f && Now < WindowEnds ? MaxSeconds - Used : MaxSeconds;
}

float FBFDroneBoost::GetRecharge(double Now) const
{
	return Used > 0.f ? static_cast<float>(FMath::Max(0.0, WindowEnds - Now)) : 0.f;
}

UBFDroneKit::UBFDroneKit()
{
	SetIsReplicatedByDefault(true);
}

void UBFDroneKit::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(UBFDroneKit, Units);
}

void UBFDroneKit::Issue(int32 Number)
{
	Units.Reset();
	Units.SetNum(FMath::Clamp(Number, 0, DronesPerOperator));
}

ABFDrone* UBFDroneKit::Launch(const FVector& Location, float Yaw, const FVector& Velocity)
{
	UWorld* World = GetWorld();
	const int32 Index = Units.IndexOfByPredicate([](const FBFDroneUnit& Unit) { return Unit.State == EBFDroneState::Carried; });
	if (!World || !GetOwner()->HasAuthority() || Index == INDEX_NONE)
	{
		return nullptr;
	}
	const FTransform Where(FRotator(0.f, Yaw, 0.f), Location);
	ABFDrone* Drone = World->SpawnActorDeferred<ABFDrone>(ABFDrone::StaticClass(), Where, GetOwner(), nullptr,
		ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn);
	if (!Drone)
	{
		return nullptr;
	}
	Drone->Setup(this, Index, Units[Index].Boost);
	Drone->FinishSpawning(Where);
	if (!Velocity.IsNearlyZero())
	{
		Drone->LaunchCharacter(Velocity, true, true);
	}
	Units[Index].State = EBFDroneState::Deployed;
	Units[Index].Drone = Drone;
	return Drone;
}

bool UBFDroneKit::PickUp(ABFDrone* Drone)
{
	if (!Drone || !GetOwner()->HasAuthority() || Drone->IsWrecked())
	{
		return false;
	}
	for (FBFDroneUnit& Unit : Units)
	{
		if (Unit.State == EBFDroneState::Deployed && Unit.Drone == Drone)
		{
			Unit.Boost = Drone->GetBoost();
			Unit.State = EBFDroneState::Carried;
			Unit.Drone = nullptr;
			Drone->Destroy();
			return true;
		}
	}
	return false;
}

void UBFDroneKit::NoteDestroyed(const ABFDrone* Drone)
{
	for (FBFDroneUnit& Unit : Units)
	{
		if (Drone && Unit.Drone == Drone)
		{
			Unit.State = EBFDroneState::Destroyed;
			Unit.Drone = nullptr;
		}
	}
}

int32 UBFDroneKit::Count(EBFDroneState State) const
{
	int32 Number = 0;
	for (const FBFDroneUnit& Unit : Units)
	{
		Number += Unit.State == State ? 1 : 0;
	}
	return Number;
}

TArray<ABFDrone*> UBFDroneKit::GetDeployed() const
{
	TArray<ABFDrone*> Found;
	for (const FBFDroneUnit& Unit : Units)
	{
		if (Unit.State == EBFDroneState::Deployed && IsValid(Unit.Drone) && !Unit.Drone->IsWrecked())
		{
			Found.Add(Unit.Drone);
		}
	}
	return Found;
}

FBFDroneBoost UBFDroneKit::GetBoost(int32 Unit) const
{
	if (!Units.IsValidIndex(Unit))
	{
		return FBFDroneBoost();
	}
	return IsValid(Units[Unit].Drone) ? Units[Unit].Drone->GetBoost() : Units[Unit].Boost;
}
