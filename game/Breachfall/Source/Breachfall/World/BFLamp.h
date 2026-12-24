#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "BFLamp.generated.h"

class UStaticMeshComponent;
class UPointLightComponent;
class UMaterialInterface;
class UMaterialInstanceDynamic;

/**
 * Ceiling or wall lamp: a fixture mesh, a physically based point light (lumens, colour temperature,
 * inverse-square falloff, soft shadows) and an emissive shade that dims with it. Switched by
 * ABFLightSwitch; the on/off state is replicated.
 */
UCLASS()
class BREACHFALL_API ABFLamp : public AActor
{
	GENERATED_BODY()

public:
	ABFLamp();

	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	UFUNCTION(BlueprintCallable, Category = "Lamp") void SetLightOn(bool bNewOn);
	UFUNCTION(BlueprintPure, Category = "Lamp") bool IsLightOn() const { return bOn; }

	UPROPERTY(VisibleAnywhere, Category = "Lamp") TObjectPtr<USceneComponent> Root;
	UPROPERTY(VisibleAnywhere, Category = "Lamp") TObjectPtr<UStaticMeshComponent> Fixture;
	UPROPERTY(VisibleAnywhere, Category = "Lamp") TObjectPtr<UPointLightComponent> Bulb;

	UPROPERTY(EditAnywhere, Category = "Lamp") TObjectPtr<UStaticMesh> FixtureMesh;
	UPROPERTY(EditAnywhere, Category = "Lamp") float FixtureScale = 1.f;
	/** 806 lm = a 60 W incandescent bulb (or a 9 W LED). */
	UPROPERTY(EditAnywhere, Category = "Lamp") float Lumens = 806.f;
	UPROPERTY(EditAnywhere, Category = "Lamp") float ColorTemperature = 2700.f;
	UPROPERTY(EditAnywhere, Category = "Lamp") float Radius = 1100.f;
	/** Where the bulb sits relative to the actor origin. */
	UPROPERTY(EditAnywhere, Category = "Lamp") FVector BulbOffset = FVector(0.f, 0.f, -60.f);
	/** Emissive material (parameters "Luminance" and "Color") put on the fixture slot named GlowSlot. */
	UPROPERTY(EditAnywhere, Category = "Lamp") TObjectPtr<UMaterialInterface> GlowMaterial;
	UPROPERTY(EditAnywhere, Category = "Lamp") FName GlowSlot;
	/** Luminance of the lit shade in cd/m2. */
	UPROPERTY(EditAnywhere, Category = "Lamp") float GlowLuminance = 6000.f;

	UPROPERTY(EditAnywhere, ReplicatedUsing = OnRep_On, Category = "Lamp")
	bool bOn = true;

protected:
	virtual void BeginPlay() override;

private:
	UFUNCTION()
	void OnRep_On();

	void ApplyState();

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> GlowInstance;
};
