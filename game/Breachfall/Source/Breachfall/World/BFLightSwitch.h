#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "World/BFInteractable.h"
#include "BFLightSwitch.generated.h"

class ABFLamp;
class UBoxComponent;
class UStaticMeshComponent;
class UMaterialInterface;

/**
 * Wall light switch (8 x 12 cm plate with a rocker). Interact (F) toggles every lamp in Lamps.
 * Local frame: the plate lies on the wall, its front faces +X.
 */
UCLASS()
class BREACHFALL_API ABFLightSwitch : public AActor, public IBFInteractable
{
	GENERATED_BODY()

public:
	ABFLightSwitch();

	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	/** A new round: as the level had it, and its lamps with it. */
	virtual void Reset() override;

	// IBFInteractable
	virtual FText GetInteractPrompt(const ACharacter* User) const override;
	virtual void Interact(ACharacter* User) override;

	UFUNCTION(BlueprintPure, Category = "Switch") bool IsOn() const { return bOn; }

	UPROPERTY(VisibleAnywhere, Category = "Switch") TObjectPtr<USceneComponent> Root;
	UPROPERTY(VisibleAnywhere, Category = "Switch") TObjectPtr<UStaticMeshComponent> Plate;
	UPROPERTY(VisibleAnywhere, Category = "Switch") TObjectPtr<UStaticMeshComponent> Rocker;
	/** Invisible box a little larger than the plate, so the switch is easy to aim at. */
	UPROPERTY(VisibleAnywhere, Category = "Switch") TObjectPtr<UBoxComponent> Hitbox;

	UPROPERTY(EditAnywhere, Category = "Switch") TArray<TObjectPtr<ABFLamp>> Lamps;
	UPROPERTY(EditAnywhere, Category = "Switch") TObjectPtr<UMaterialInterface> PlateMaterial;

	UPROPERTY(EditAnywhere, ReplicatedUsing = OnRep_On, Category = "Switch")
	bool bOn = true;

protected:
	virtual void BeginPlay() override;

private:
	UFUNCTION()
	void OnRep_On();

	void ApplyVisual();
	bool bInitialOn = true;
};
