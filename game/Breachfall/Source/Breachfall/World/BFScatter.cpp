#include "World/BFScatter.h"

#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"

ABFScatter::ABFScatter()
{
	PrimaryActorTick.bCanEverTick = false;

	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	Root->SetMobility(EComponentMobility::Static);
	RootComponent = Root;

	for (int32 Index = 0; Index < MaxLayers; ++Index)
	{
		UHierarchicalInstancedStaticMeshComponent* Layer =
			CreateDefaultSubobject<UHierarchicalInstancedStaticMeshComponent>(*FString::Printf(TEXT("Layer%d"), Index));
		Layer->SetupAttachment(Root);
		Layer->SetMobility(EComponentMobility::Static);
		Layer->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Layer->SetCanEverAffectNavigation(false);
		Layer->bAffectDistanceFieldLighting = false; // thin foliage would only add noise to Lumen's distance fields
		MeshLayers.Add(Layer);
	}
}

void ABFScatter::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	Rebuild();
}

int32 ABFScatter::GetInstanceCount() const
{
	int32 Total = 0;
	for (const UHierarchicalInstancedStaticMeshComponent* Layer : MeshLayers)
	{
		Total += Layer ? Layer->GetInstanceCount() : 0;
	}
	return Total;
}

void ABFScatter::Rebuild()
{
	TArray<UHierarchicalInstancedStaticMeshComponent*> Valid;
	for (int32 Index = 0; Index < MeshLayers.Num(); ++Index)
	{
		UHierarchicalInstancedStaticMeshComponent* Layer = MeshLayers[Index];
		if (!Layer)
		{
			continue;
		}
		Layer->ClearInstances();
		UStaticMesh* Mesh = Meshes.IsValidIndex(Index) ? Meshes[Index].Get() : nullptr;
		Layer->SetStaticMesh(Mesh);
		Layer->SetCastShadow(bCastShadows);
		Layer->SetCullDistances(FMath::RoundToInt(CullDistance * 0.85f), FMath::RoundToInt(CullDistance));
		if (Mesh)
		{
			Valid.Add(Layer);
		}
	}

	for (int32 Index = 0; Index < Places.Num(); ++Index)
	{
		const int32 Which = PlaceMeshes.IsValidIndex(Index) ? PlaceMeshes[Index] : 0;
		if (UHierarchicalInstancedStaticMeshComponent* Layer = MeshLayers.IsValidIndex(Which) ? MeshLayers[Which].Get() : nullptr; Layer && Layer->GetStaticMesh())
		{
			Layer->AddInstance(Places[Index], false);
		}
	}

	double TotalArea = 0.0;
	for (const FBFRect& Area : Areas)
	{
		TotalArea += Area.Area();
	}
	if (Valid.Num() == 0 || TotalArea <= 0.0 || Count <= 0)
	{
		return;
	}

	FRandomStream Rng(Seed);
	int32 Placed = 0;
	for (int32 Attempt = 0; Attempt < Count * 6 && Placed < Count; ++Attempt)
	{
		// pick an area proportionally to its size, then a point inside it
		double Pick = Rng.FRand() * TotalArea;
		const FBFRect* Chosen = &Areas[0];
		for (const FBFRect& Area : Areas)
		{
			Chosen = &Area;
			Pick -= Area.Area();
			if (Pick <= 0.0)
			{
				break;
			}
		}
		const FVector2D Point(FMath::Lerp(Chosen->Min.X, Chosen->Max.X, static_cast<double>(Rng.FRand())),
			FMath::Lerp(Chosen->Min.Y, Chosen->Max.Y, static_cast<double>(Rng.FRand())));
		const bool bExcluded = Exclusions.ContainsByPredicate([&Point](const FBFRect& Rect) { return Rect.Contains(Point); });
		if (bExcluded)
		{
			continue;
		}
		const float Scale = Rng.FRandRange(ScaleRange.X, ScaleRange.Y);
		const FTransform Instance(FRotator(0.f, Rng.FRandRange(0.f, 360.f), 0.f), FVector(Point.X, Point.Y, 0.f), FVector(Scale));
		Valid[Rng.RandRange(0, Valid.Num() - 1)]->AddInstance(Instance, false);
		++Placed;
	}
}
