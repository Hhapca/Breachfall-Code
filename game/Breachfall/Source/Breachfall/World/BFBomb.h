#pragma once

#include "CoreMinimal.h"
#include "Game/BFMatchTypes.h"
#include "GameFramework/Actor.h"
#include "World/BFInteractable.h"
#include "BFBomb.generated.h"

class UBoxComponent;
class UPointLightComponent;
class UStaticMeshComponent;

/**
 * A bomb of the objective: a rugged case on the floor of a room, with a small panel and a red light. Every room of the
 * villa has one; in a round only the two of the site the defenders chose are there (A and B), the others are put away.
 * An attacker who carries the defuser puts it on one of them holding the interaction key for seven seconds.
 * Local frame: the origin on the floor under the middle of the case, the case along X.
 */
UCLASS()
class BREACHFALL_API ABFBomb : public AActor, public IBFInteractable
{
	GENERATED_BODY()

public:
	ABFBomb();

	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void Reset() override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	// IBFInteractable: the attacker with the defuser
	virtual FText GetInteractPrompt(const ACharacter* User) const override;
	virtual bool CanInteract(const ACharacter* User) const override;
	virtual void Interact(ACharacter* User) override;
	virtual float GetHoldSeconds(const ACharacter* User) const override { return BFMatch::PlantSeconds; }
	virtual FText GetHoldText(const ACharacter* User) const override;
	virtual float GetReach() const override { return 240.f; }

	/** Server: part of this round's objective, as A (0) or B (1), or put away. */
	void SetArmed(bool bNew, int32 Index);
	bool IsArmed() const { return bArmed; }
	/** "A" or "B". */
	FText GetLetter() const;
	/** The middle of the lid: what the eyes look for. */
	FVector GetSightPoint() const;

	/** The room it is in ("SOGGIORNO"): the sites are pairs of rooms (ABFMatchState::GetSites). */
	UPROPERTY(EditAnywhere, Category = "Bomb") FName Room;

	UPROPERTY(VisibleAnywhere, Category = "Bomb") TObjectPtr<USceneComponent> Root;
	UPROPERTY(VisibleAnywhere, Category = "Bomb") TObjectPtr<UStaticMeshComponent> Case;
	UPROPERTY(VisibleAnywhere, Category = "Bomb") TObjectPtr<UBoxComponent> Hitbox;
	/** What stops walkers and bullets: a box the size of the case, whatever its model. */
	UPROPERTY(VisibleAnywhere, Category = "Bomb") TObjectPtr<UBoxComponent> Block;
	UPROPERTY(VisibleAnywhere, Category = "Bomb") TObjectPtr<UPointLightComponent> Led;

	/** The size of the case without its model (cm). */
	static FVector CaseSize() { return FVector(62.f, 42.f, 27.f); }

private:
	UFUNCTION()
	void OnRep_Armed();
	void ApplyArmed();
	void SetLedLit(bool bLit);

	UPROPERTY(ReplicatedUsing = OnRep_Armed)
	bool bArmed = false;

	UPROPERTY(Replicated)
	uint8 Letter = 0;

	float Blink = 0.f;
	bool bLedLit = false;
};
