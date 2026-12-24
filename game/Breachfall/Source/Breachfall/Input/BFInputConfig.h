#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "BFInputConfig.generated.h"

class UInputAction;
class UInputMappingContext;

/**
 * Every input action of the game plus the default keyboard/mouse mapping, built in code.
 * Keeping input out of binary assets lets it be reviewed, diffed and tested like any other source file.
 */
UCLASS()
class BREACHFALL_API UBFInputConfig : public UObject
{
	GENERATED_BODY()

public:
	/** Creates the actions and the default mapping context inside Outer. */
	static UBFInputConfig* Create(UObject* Outer);

	/** The operator's keys. */
	UPROPERTY(Transient) TObjectPtr<UInputMappingContext> Context;
	/** The keys while the player looks through a drone or a camera: they take the place of the operator's. */
	UPROPERTY(Transient) TObjectPtr<UInputMappingContext> DeviceContext;

	UPROPERTY(Transient) TObjectPtr<UInputAction> Move;
	UPROPERTY(Transient) TObjectPtr<UInputAction> Look;
	UPROPERTY(Transient) TObjectPtr<UInputAction> Jump;
	UPROPERTY(Transient) TObjectPtr<UInputAction> Sprint;
	UPROPERTY(Transient) TObjectPtr<UInputAction> SlowWalk;
	UPROPERTY(Transient) TObjectPtr<UInputAction> Crouch;
	UPROPERTY(Transient) TObjectPtr<UInputAction> LeanLeft;
	UPROPERTY(Transient) TObjectPtr<UInputAction> LeanRight;
	UPROPERTY(Transient) TObjectPtr<UInputAction> Aim;
	UPROPERTY(Transient) TObjectPtr<UInputAction> Prone;
	UPROPERTY(Transient) TObjectPtr<UInputAction> Interact;
	UPROPERTY(Transient) TObjectPtr<UInputAction> Melee;
	UPROPERTY(Transient) TObjectPtr<UInputAction> Fire;
	UPROPERTY(Transient) TObjectPtr<UInputAction> Reload;
	/** The main weapon, the pistol, or whichever of the two is put away. */
	UPROPERTY(Transient) TObjectPtr<UInputAction> Primary;
	UPROPERTY(Transient) TObjectPtr<UInputAction> Sidearm;
	UPROPERTY(Transient) TObjectPtr<UInputAction> OtherWeapon;
	/** Opens the drones (attack) or the cameras (defence). */
	UPROPERTY(Transient) TObjectPtr<UInputAction> Devices;
	UPROPERTY(Transient) TObjectPtr<UInputAction> ThrowDrone;
	/** Points out to the comrades what the player looks at; the wheel of the phrases, as long as it is held. Both contexts. */
	UPROPERTY(Transient) TObjectPtr<UInputAction> Ping;
	UPROPERTY(Transient) TObjectPtr<UInputAction> Wheel;
	/** Plays again once the mission is over; in both contexts. */
	UPROPERTY(Transient) TObjectPtr<UInputAction> Confirm;

	// ---- drones and cameras ----
	UPROPERTY(Transient) TObjectPtr<UInputAction> DeviceMove;
	UPROPERTY(Transient) TObjectPtr<UInputAction> DeviceLook;
	UPROPERTY(Transient) TObjectPtr<UInputAction> DeviceJump;
	UPROPERTY(Transient) TObjectPtr<UInputAction> DeviceBoost;
	UPROPERTY(Transient) TObjectPtr<UInputAction> DeviceScan;
	UPROPERTY(Transient) TObjectPtr<UInputAction> DevicePrevious;
	UPROPERTY(Transient) TObjectPtr<UInputAction> DeviceNext;
	UPROPERTY(Transient) TObjectPtr<UInputAction> DeviceClose;
	/** The other phrases, while the wheel is open. */
	UPROPERTY(Transient) TObjectPtr<UInputAction> DevicePage;

	/** Works while the game is paused, so the same key closes the menu. */
	UPROPERTY(Transient) TObjectPtr<UInputAction> Pause;
};
