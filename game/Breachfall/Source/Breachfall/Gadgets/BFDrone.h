#pragma once

#include "CoreMinimal.h"
#include "Gadgets/BFDroneKit.h"
#include "Gadgets/BFObservationDevice.h"
#include "GameFramework/Character.h"
#include "World/BFInteractable.h"
#include "BFDrone.generated.h"

class UAudioComponent;
class UCameraComponent;
class UPointLightComponent;
class UStaticMeshComponent;

/**
 * BREZZA, the attackers' reconnaissance drone: four wheels, as tall as a step, a camera at the front. It drives, jumps
 * and accelerates (FBFDroneBoost), passes through openings 30 cm wide, identifies the defenders it sees and is
 * destroyed by a single bullet. Its operator can pick it up again (F). Whoever drives it possesses it.
 */
UCLASS()
class BREACHFALL_API ABFDrone : public ACharacter, public IBFInteractable, public IBFObservationDevice
{
	GENERATED_BODY()

public:
	ABFDrone(const FObjectInitializer& ObjectInitializer);

	virtual void Tick(float DeltaSeconds) override;
	virtual void CalcCamera(float DeltaTime, FMinimalViewInfo& OutResult) override;
	virtual void PawnClientRestart() override;
	virtual void UnPossessed() override;
	virtual void Landed(const FHitResult& Hit) override;
	virtual void OnJumped_Implementation() override;
	virtual float TakeDamage(float DamageAmount, const FDamageEvent& DamageEvent, AController* EventInstigator, AActor* DamageCauser) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	// IBFInteractable: only its own operator can pick it up
	virtual FText GetInteractPrompt(const ACharacter* User) const override;
	virtual bool CanInteract(const ACharacter* User) const override;
	virtual void Interact(ACharacter* User) override;

	// IBFObservationDevice
	virtual FText GetDeviceName() const override;
	virtual EBFSide GetDeviceSide() const override { return EBFSide::Attack; }
	virtual bool IsDeviceWorking() const override { return !bWrecked; }
	virtual FTransform GetEyeTransform() const override;
	virtual void AddWatcher(int32 Change) override {}

	/** Before it enters the world: which of the operator's drones this is. */
	void Setup(UBFDroneKit* InKit, int32 InUnit, const FBFDroneBoost& InBoost);

	/** Steering, in the direction the camera looks: X right, Y forward (-1..1). */
	void Drive(const FVector2D& Axis);
	void Hop();
	/** Held: the drone accelerates while it has reserve left. */
	void SetBoostHeld(bool bHeld);

	bool IsWrecked() const { return bWrecked; }
	bool IsBoosting() const { return bBoosting; }
	const FBFDroneBoost& GetBoost() const { return Boost; }
	UBFDroneKit* GetKit() const { return Kit; }
	int32 GetUnit() const { return Unit; }

	UPROPERTY(VisibleAnywhere, Category = "Drone") TObjectPtr<UCameraComponent> Eye;
	/** Body and wheels hang from here: it leans with the acceleration and bounces on landing. */
	UPROPERTY(VisibleAnywhere, Category = "Drone") TObjectPtr<USceneComponent> Chassis;
	UPROPERTY(VisibleAnywhere, Category = "Drone") TObjectPtr<UStaticMeshComponent> Body;
	UPROPERTY(VisibleAnywhere, Category = "Drone") TArray<TObjectPtr<UStaticMeshComponent>> Wheels;
	UPROPERTY(VisibleAnywhere, Category = "Drone") TObjectPtr<UPointLightComponent> Glow;
	UPROPERTY(VisibleAnywhere, Category = "Drone") TObjectPtr<UAudioComponent> Motor;

	// ---- tuning (cm, cm/s) ----
	UPROPERTY(EditAnywhere, Category = "Drone") float CruiseSpeed = 290.f;
	UPROPERTY(EditAnywhere, Category = "Drone") float BoostSpeed = 580.f;

protected:
	virtual void BeginPlay() override;

	UFUNCTION(Server, Reliable)
	void Server_SetBoostHeld(bool bHeld);

private:
	UFUNCTION()
	void OnRep_Wrecked();

	void Wreck();
	void UpdateChassis(float DeltaSeconds);

	UPROPERTY(Replicated) TObjectPtr<UBFDroneKit> Kit;
	UPROPERTY(Replicated) int32 Unit = 0;
	UPROPERTY(Replicated) FBFDroneBoost Boost;
	UPROPERTY(ReplicatedUsing = OnRep_Wrecked) bool bWrecked = false;

	bool bBoostHeld = false;
	bool bBoosting = false;
	/** Where the camera was looking when the driver left. */
	FRotator EyeRotation = FRotator::ZeroRotator;

	FVector LastVelocity = FVector::ZeroVector;
	FVector2D Lean = FVector2D::ZeroVector;
	float WheelAngle = 0.f;
	float Bounce = 0.f;
	float BounceVelocity = 0.f;
	float RollingPhase = 0.f;
};
