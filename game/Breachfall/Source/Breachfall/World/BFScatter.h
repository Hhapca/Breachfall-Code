#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "World/BFTypes.h"
#include "BFScatter.generated.h"

class UHierarchicalInstancedStaticMeshComponent;
class UStaticMesh;

/**
 * Scatters many copies of a few meshes (grass clumps, pebbles, leaves) over rectangles of ground,
 * skipping excluded rectangles (paths, buildings). Instanced rendering: hundreds of clumps cost about
 * one draw call per mesh. Deterministic: the same Seed always gives the same layout.
 * Or puts them where it is told, one by one (Places).
 * Areas and exclusions are in the actor's local XY plane; instances sit at the actor's height.
 */
UCLASS()
class BREACHFALL_API ABFScatter : public AActor
{
	GENERATED_BODY()

public:
	static constexpr int32 MaxLayers = 6;

	ABFScatter();

	virtual void OnConstruction(const FTransform& Transform) override;

	UFUNCTION(CallInEditor, Category = "Scatter")
	void Rebuild();

	UFUNCTION(BlueprintPure, Category = "Scatter")
	int32 GetInstanceCount() const;

	UPROPERTY(VisibleAnywhere, Category = "Scatter") TObjectPtr<USceneComponent> Root;
	UPROPERTY(VisibleAnywhere, Category = "Scatter") TArray<TObjectPtr<UHierarchicalInstancedStaticMeshComponent>> MeshLayers;

	/** Up to MaxLayers meshes, picked at random for each instance. */
	UPROPERTY(EditAnywhere, Category = "Scatter") TArray<TObjectPtr<UStaticMesh>> Meshes;
	UPROPERTY(EditAnywhere, Category = "Scatter") TArray<FBFRect> Areas;
	UPROPERTY(EditAnywhere, Category = "Scatter") TArray<FBFRect> Exclusions;
	UPROPERTY(EditAnywhere, Category = "Scatter", meta = (ClampMin = "0", ClampMax = "20000")) int32 Count = 300;
	UPROPERTY(EditAnywhere, Category = "Scatter") int32 Seed = 7;
	UPROPERTY(EditAnywhere, Category = "Scatter") FVector2D ScaleRange = FVector2D(0.8, 1.3);
	UPROPERTY(EditAnywhere, Category = "Scatter") float CullDistance = 9000.f;
	UPROPERTY(EditAnywhere, Category = "Scatter") bool bCastShadows = true;
	/** Copies put one by one by the script that builds a map (trees on a slope): place in the actor's space, and which mesh. */
	UPROPERTY(EditAnywhere, Category = "Scatter") TArray<FTransform> Places;
	UPROPERTY(EditAnywhere, Category = "Scatter") TArray<int32> PlaceMeshes;
};
