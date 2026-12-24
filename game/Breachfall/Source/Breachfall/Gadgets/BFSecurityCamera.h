#pragma once

#include "CoreMinimal.h"
#include "Gadgets/BFObservationDevice.h"
#include "GameFramework/Actor.h"
#include "BFSecurityCamera.generated.h"

class UAudioComponent;
class UBoxComponent;
class UCameraComponent;
class UMaterialBillboardComponent;
class UPointLightComponent;
class UStaticMeshComponent;

/**
 * One of the cameras the defenders find already fixed to the house. While somebody looks through it a small red light
 * is on: whoever sees the light knows they can be seen. A single bullet destroys it for the rest of the mission.
 * Local frame: the origin is on the wall, +X points away from it. The head turns left, right, up and down.
 */
UCLASS()
class BREACHFALL_API ABFSecurityCamera : public AActor, public IBFObservationDevice
{
	GENERATED_BODY()

public:
	ABFSecurityCamera();

	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void CalcCamera(float DeltaTime, FMinimalViewInfo& OutResult) override;
	virtual float TakeDamage(float DamageAmount, const FDamageEvent& DamageEvent, AController* EventInstigator, AActor* DamageCauser) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	/** A new round: whole again, looking where it looked at the start. */
	virtual void Reset() override;

	// IBFObservationDevice
	virtual FText GetDeviceName() const override { return DeviceName; }
	virtual EBFSide GetDeviceSide() const override { return EBFSide::Defense; }
	virtual bool IsDeviceWorking() const override { return !bBroken; }
	virtual FTransform GetEyeTransform() const override;
	virtual void AddWatcher(int32 Change) override;

	/** Server: turns the head by these degrees (right, up), within its limits. */
	void Turn(float Right, float Up);

	bool IsBroken() const { return bBroken; }
	/** Somebody is looking through it: the red light is on. */
	bool IsWatched() const { return !bBroken && Watchers > 0; }
	bool IsLightOn() const;

	UPROPERTY(VisibleAnywhere, Category = "Camera") TObjectPtr<USceneComponent> Root;
	UPROPERTY(VisibleAnywhere, Category = "Camera") TObjectPtr<UStaticMeshComponent> Mount;
	UPROPERTY(VisibleAnywhere, Category = "Camera") TObjectPtr<USceneComponent> Neck;
	UPROPERTY(VisibleAnywhere, Category = "Camera") TObjectPtr<UStaticMeshComponent> Head;
	/** What bullets hit. */
	UPROPERTY(VisibleAnywhere, Category = "Camera") TObjectPtr<UBoxComponent> Shell;
	UPROPERTY(VisibleAnywhere, Category = "Camera") TObjectPtr<UPointLightComponent> Led;
	UPROPERTY(VisibleAnywhere, Category = "Camera") TObjectPtr<UMaterialBillboardComponent> Glow;
	UPROPERTY(VisibleAnywhere, Category = "Camera") TObjectPtr<UCameraComponent> Eye;
	UPROPERTY(VisibleAnywhere, Category = "Camera") TObjectPtr<UAudioComponent> Servo;

	/** Name on the display ("SOGGIORNO"). */
	UPROPERTY(EditAnywhere, Category = "Camera") FText DeviceName;
	/** Position in the list of cameras. */
	UPROPERTY(EditAnywhere, Category = "Camera") int32 Order = 0;
	UPROPERTY(EditAnywhere, Category = "Camera") float PanLimit = 70.f;
	UPROPERTY(EditAnywhere, Category = "Camera") float TiltMin = -55.f;
	UPROPERTY(EditAnywhere, Category = "Camera") float TiltMax = 15.f;
	/** Where it looks when the mission starts (degrees from the wall's normal: right, up). */
	UPROPERTY(EditAnywhere, Category = "Camera") FVector2D RestAim = FVector2D(0.f, -18.f);

protected:
	virtual void BeginPlay() override;

private:
	UFUNCTION()
	void OnRep_Broken();
	UFUNCTION()
	void OnRep_Watchers();

	void Break();
	void Repair();
	void ShowLight();
	void ApplyHead();

	UPROPERTY(ReplicatedUsing = OnRep_Broken) bool bBroken = false;
	UPROPERTY(ReplicatedUsing = OnRep_Watchers) int32 Watchers = 0;
	/** Where the head is going (degrees: right, up). */
	UPROPERTY(Replicated) FVector2D Aim = FVector2D::ZeroVector;

	/** Where the head is. */
	FVector2D HeadAim = FVector2D::ZeroVector;
	float HeadRoll = 0.f;
	float SparkTime = 0.f;
};
