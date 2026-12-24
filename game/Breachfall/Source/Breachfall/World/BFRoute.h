#pragma once

#include "CoreMinimal.h"
#include "Game/BFMatchTypes.h"
#include "GameFramework/Actor.h"
#include "BFRoute.generated.h"

/**
 * A round of places a bot walks through (or a drone drives through), in the coordinates of the world. The map script
 * places one for every bot: there is no path finding, the points are chosen so that the straight lines are free.
 */
UCLASS()
class BREACHFALL_API ABFRoute : public AActor
{
	GENERATED_BODY()

public:
	ABFRoute();

	UPROPERTY(EditAnywhere, Category = "Route") EBFSide Side = EBFSide::Defense;
	/** Which bot of that side. */
	UPROPERTY(EditAnywhere, Category = "Route") int32 Number = 0;
	UPROPERTY(EditAnywhere, Category = "Route") bool bForDrone = false;
	UPROPERTY(EditAnywhere, Category = "Route") TArray<FVector> Points;
	/** Seconds at each point, looking around; missing ones count as 0. */
	UPROPERTY(EditAnywhere, Category = "Route") TArray<float> Waits;
	/** After the last point the round starts again from this one (an approach is walked only once). */
	UPROPERTY(EditAnywhere, Category = "Route") int32 LoopFrom = 0;

	float GetWait(int32 Index) const { return Waits.IsValidIndex(Index) ? Waits[Index] : 0.f; }
	int32 Next(int32 Index) const { return Index + 1 < Points.Num() ? Index + 1 : FMath::Clamp(LoopFrom, 0, FMath::Max(0, Points.Num() - 1)); }

	static const ABFRoute* Find(const UWorld* World, EBFSide Side, int32 Number, bool bForDrone);
};
