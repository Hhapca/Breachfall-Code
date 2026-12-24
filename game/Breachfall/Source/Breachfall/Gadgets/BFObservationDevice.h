#pragma once

#include "CoreMinimal.h"
#include "Game/BFMatchTypes.h"
#include "UObject/Interface.h"
#include "BFObservationDevice.generated.h"

UINTERFACE(MinimalAPI, meta = (CannotImplementInterfaceInBlueprint))
class UBFObservationDevice : public UInterface
{
	GENERATED_BODY()
};

/**
 * Something a side looks through from a distance: the attackers' drones, the defenders' cameras.
 * UBFObservationTool (on the player controller) opens them, moves between them and identifies enemies.
 */
class BREACHFALL_API IBFObservationDevice
{
	GENERATED_BODY()

public:
	/** Name on the display ("DRONE 1", "SOGGIORNO"). */
	virtual FText GetDeviceName() const = 0;

	/** The side that can look through it. */
	virtual EBFSide GetDeviceSide() const = 0;

	/** False once destroyed: no signal. */
	virtual bool IsDeviceWorking() const = 0;

	/** The point of view. */
	virtual FTransform GetEyeTransform() const = 0;

	/** Server: somebody starts (+1) or stops (-1) looking through it. */
	virtual void AddWatcher(int32 Change) = 0;
};
