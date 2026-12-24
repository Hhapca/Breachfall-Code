#pragma once

#include "CoreMinimal.h"
#include "UObject/Interface.h"
#include "BFInteractable.generated.h"

class ACharacter;

UINTERFACE(MinimalAPI, meta = (CannotImplementInterfaceInBlueprint))
class UBFInteractable : public UInterface
{
	GENERATED_BODY()
};

/**
 * Something the player can use with the interact key (F): doors, light switches, the bombs, the walls.
 * The player's view is traced every frame; the HUD shows GetInteractPrompt() for what is under the crosshair.
 * Interact() always runs on the server (the character forwards it through a server RPC).
 *
 * Some things want the key held down for a while (putting the defuser on a bomb, a reinforcement on a wall): for them
 * GetHoldSeconds() is more than zero, the operator stands still with the key down, and Interact() runs only when the
 * time is full. Letting the key go, being hit or walking away leaves the work undone.
 */
class BREACHFALL_API IBFInteractable
{
	GENERATED_BODY()

public:
	virtual FText GetInteractPrompt(const ACharacter* User) const = 0;
	virtual bool CanInteract(const ACharacter* User) const { return true; }
	virtual void Interact(ACharacter* User) = 0;

	/** Seconds the key must be held; 0: it works at once. */
	virtual float GetHoldSeconds(const ACharacter* User) const { return 0.f; }
	/** What the operator is doing while the key is held ("PIAZZO IL DISINNESCATORE"). */
	virtual FText GetHoldText(const ACharacter* User) const { return GetInteractPrompt(User); }
	/** Server: the work starts, or stops (bDone: because it is finished). */
	virtual void OnHoldStarted(ACharacter* User) {}
	virtual void OnHoldEnded(ACharacter* User, bool bDone) {}
	/** How far from the operator's eyes it can be used (cm); 0: the operator's own reach. */
	virtual float GetReach() const { return 0.f; }
};
