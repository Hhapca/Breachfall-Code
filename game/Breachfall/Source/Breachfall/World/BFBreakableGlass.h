#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "BFBreakableGlass.generated.h"

class UStaticMeshComponent;
class UMaterialInterface;

/**
 * Window pane that shatters on any damage (melee now, bullets and explosions later): the pane
 * disappears and physically simulated shards fly in the direction of the hit, with the sound of
 * breaking and falling glass. Splinters stay in the frame (UBFGadgetLibrary::GlassTeeth); they are only
 * to be seen: nobody is stopped by them. Local frame: the pane is centred on the origin, its faces look along
 * +X and -X, width runs along Y and height along Z. The broken state is replicated.
 */
UCLASS()
class BREACHFALL_API ABFBreakableGlass : public AActor
{
	GENERATED_BODY()

public:
	ABFBreakableGlass();

	virtual void OnConstruction(const FTransform& Transform) override;
	virtual float TakeDamage(float DamageAmount, struct FDamageEvent const& DamageEvent, AController* EventInstigator, AActor* DamageCauser) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	/** A new round: the pane whole again, the shards gone. */
	virtual void Reset() override;

	/** Server: breaks the pane at a world point, shards pushed along Direction. */
	UFUNCTION(BlueprintCallable, Category = "Glass")
	void Break(const FVector& ImpactPoint, const FVector& Direction);

	UFUNCTION(BlueprintPure, Category = "Glass") bool IsBroken() const { return bBroken; }
	UFUNCTION(BlueprintPure, Category = "Glass") int32 GetShardCount() const { return Shards.Num(); }

	UPROPERTY(VisibleAnywhere, Category = "Glass") TObjectPtr<UStaticMeshComponent> Pane;
	/** What stays in the frame once it is broken. */
	UPROPERTY(VisibleAnywhere, Category = "Glass") TObjectPtr<UStaticMeshComponent> Teeth;

	UPROPERTY(EditAnywhere, Category = "Glass") float Width = 80.f;
	UPROPERTY(EditAnywhere, Category = "Glass") float Height = 120.f;
	UPROPERTY(EditAnywhere, Category = "Glass") float Thickness = 0.6f;
	UPROPERTY(EditAnywhere, Category = "Glass") TObjectPtr<UMaterialInterface> GlassMaterial;
	UPROPERTY(EditAnywhere, Category = "Glass", meta = (ClampMin = "4", ClampMax = "64")) int32 ShardCount = 24;
	/** Seconds after which the shards stop simulating and stay where they fell. */
	UPROPERTY(EditAnywhere, Category = "Glass") float ShardSettleTime = 12.f;

private:
	UFUNCTION()
	void OnRep_Broken();

	void Shatter();
	void Mend();
	void SettleShards();

	UPROPERTY(ReplicatedUsing = OnRep_Broken)
	bool bBroken = false;

	UPROPERTY(Replicated)
	FVector_NetQuantize BreakPoint;

	UPROPERTY(Replicated)
	FVector_NetQuantizeNormal BreakDirection;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> Shards;

	UPROPERTY(Transient)
	TObjectPtr<UStaticMesh> ShardMesh;

	FTimerHandle SettleTimer;
	FTimerHandle DebrisTimer;
};
