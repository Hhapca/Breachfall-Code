#pragma once

#include "Components/ActorComponent.h"
#include "CoreMinimal.h"
#include "BFDroneKit.generated.h"

class ABFDrone;

/**
 * The acceleration of a drone: at most 3 seconds in every 30. The 30 seconds start with the first push; when they
 * are over the 3 seconds are back. It is measured against the clock of the match, so it goes on by itself while the
 * drone is in the operator's hands: picking a drone up gives nothing back.
 */
USTRUCT()
struct BREACHFALL_API FBFDroneBoost
{
	GENERATED_BODY()

	static constexpr float MaxSeconds = 3.f;
	static constexpr float WindowSeconds = 30.f;

	/** One step of time. True while the drone is accelerating. */
	bool Advance(double Now, float DeltaSeconds, bool bWanted);

	/** Seconds of acceleration left now. */
	float GetReserve(double Now) const;

	/** Seconds until the whole reserve is back; 0 when it is full. */
	float GetRecharge(double Now) const;

	/** Seconds used in the current window, and when that window ends. */
	UPROPERTY() float Used = 0.f;
	UPROPERTY() double WindowEnds = 0.0;
};

UENUM()
enum class EBFDroneState : uint8
{
	Carried,
	Deployed,
	Destroyed
};

USTRUCT()
struct FBFDroneUnit
{
	GENERATED_BODY()

	UPROPERTY() EBFDroneState State = EBFDroneState::Carried;
	/** The drone in the world, while it is deployed. */
	UPROPERTY() TObjectPtr<ABFDrone> Drone;
	/** Kept here while the drone is carried. */
	UPROPERTY() FBFDroneBoost Boost;
};

/** The drones of one attacker: exactly two, launched one at a time, picked up again, lost for good when destroyed. */
UCLASS()
class BREACHFALL_API UBFDroneKit : public UActorComponent
{
	GENERATED_BODY()

public:
	static constexpr int32 DronesPerOperator = 2;

	UBFDroneKit();
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	/** Server: hands out new drones, all carried. */
	void Issue(int32 Number);

	/** Server: puts the first carried drone into the world, or returns null when there is none. */
	ABFDrone* Launch(const FVector& Location, float Yaw, const FVector& Velocity);

	/** Server: the drone goes back to the operator's hands. Its acceleration timer goes on as it was. */
	bool PickUp(ABFDrone* Drone);

	/** Server: called by the drone when it is destroyed. */
	void NoteDestroyed(const ABFDrone* Drone);

	const TArray<FBFDroneUnit>& GetUnits() const { return Units; }
	int32 Count(EBFDroneState State) const;

	/** The deployed drones that still work, in order. */
	TArray<ABFDrone*> GetDeployed() const;

	/** The acceleration timer of a unit, wherever the drone is. */
	FBFDroneBoost GetBoost(int32 Unit) const;

private:
	UPROPERTY(Replicated)
	TArray<FBFDroneUnit> Units;
};
