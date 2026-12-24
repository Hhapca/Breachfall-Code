#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "World/BFInteractable.h"
#include "BFRopeWall.generated.h"

/**
 * A side of a building the attackers can climb with a rope. The actor stands at the foot of the wall, in the middle of it,
 * and looks away from it (local X out, Y along, Z up); the top is the edge of a flat roof. From the ground in front of it
 * or from the edge of the roof the interaction key hooks the rope; the movement itself is UBFCharacterMovement's.
 */
UCLASS()
class BREACHFALL_API ABFRopeWall : public AActor, public IBFInteractable
{
	GENERATED_BODY()

public:
	ABFRopeWall();

	virtual FText GetInteractPrompt(const ACharacter* User) const override;
	virtual bool CanInteract(const ACharacter* User) const override;
	virtual void Interact(ACharacter* User) override;
	/** The actor is in the middle of a long wall: CanInteract looks at the real distance. */
	virtual float GetReach() const override { return Width; }

	/** The user looks where the rope is: at the wall from below, over the edge from above. */
	bool IsLookedAt(const FVector& Eye, const FVector& View) const;
	/** Where the middle of a body hangs, for a place along the wall and a height above the actor. */
	FVector HangAt(float Along, float Up) const;
	/** The nearest place on the rope to somebody on the ground or on the roof. */
	FVector HangNear(const FVector& Where) const;
	FVector GetOut() const { return GetActorForwardVector(); }
	/** The highest the middle of the body goes: the eyes over the edge of the roof. */
	float GetHighest() const { return Height - 45.f; }
	/** The wall a place belongs to (a window, a side of a hatch): the nearest one that covers it. */
	static ABFRopeWall* Nearest(const UWorld* World, const FVector& Where, float Reach);

	/** How far from the wall the body hangs. */
	static constexpr float Off = 62.f;

	UPROPERTY(EditAnywhere, Category = "Rope") float Width = 1000.f;
	/** From the actor to the top of the roof. */
	UPROPERTY(EditAnywhere, Category = "Rope") float Height = 331.f;
	UPROPERTY(EditAnywhere, Category = "Rope") TObjectPtr<UMaterialInterface> RopeMaterial;
};
