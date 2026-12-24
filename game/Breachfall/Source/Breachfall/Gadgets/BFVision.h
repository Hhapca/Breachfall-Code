#pragma once

#include "CoreMinimal.h"
#include "Game/BFMatchTypes.h"

class AActor;
class UWorld;

/** Who sees whom: shared by drones, cameras and bots. Glass does not stop the eye, walls and doors do. */
namespace BFVision
{
	/** The side an actor plays for (operator, drone or camera); None for anything else. */
	BREACHFALL_API EBFSide SideOf(const AActor* Actor);

	/** An operator on their feet, or a drone or camera that still works. */
	BREACHFALL_API bool IsActive(const AActor* Actor);

	/** True when the eye sees at least part of the target. */
	BREACHFALL_API bool CanSee(const UWorld* World, const FVector& Eye, const AActor* Target, const AActor* Viewer);

	/** The enemy of a side closest to the middle of a view: in sight, within Range (cm) and HalfAngle (degrees, plus
	 *  the size of the target itself). Null when there is none. */
	BREACHFALL_API AActor* FindEnemy(const UWorld* World, const FTransform& Eye, EBFSide ViewerSide, float HalfAngle, float Range,
		const AActor* Viewer, bool bOperators = true, bool bDrones = true);

	/** The first solid thing in the middle of a view, through the glass. False when there is only sky. */
	BREACHFALL_API bool LookPoint(const UWorld* World, const FTransform& Eye, float Range, const AActor* Viewer, FVector& OutPoint);
}
