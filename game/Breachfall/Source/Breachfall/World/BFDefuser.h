#pragma once

#include "CoreMinimal.h"
#include "Game/BFMatchTypes.h"
#include "GameFramework/Actor.h"
#include "World/BFInteractable.h"
#include "BFDefuser.generated.h"

class ABFBomb;
class ABFCharacter;
class ABFPlayerState;
class UBoxComponent;
class UMaterialInstanceDynamic;
class UPointLightComponent;
class UStaticMeshComponent;

UENUM()
enum class EBFDefuserState : uint8
{
	/** On an attacker's back: not seen. */
	Carried,
	/** On the floor where its carrier fell: an attacker who walks over it picks it up. */
	Dropped,
	/** On a bomb, at work: it beeps faster and faster. */
	Planted,
	/** Switched off by a defender. */
	Stopped,
	/** Its work is done: the attack has won. */
	Done
};

/**
 * The attackers' device: one per round, carried by the attacker chosen before it. Put on a bomb (ABFBomb) it works for
 * BFMatch::FuseSeconds; a defender switches it off holding the interaction key for seven seconds.
 */
UCLASS(NotPlaceable)
class BREACHFALL_API ABFDefuser : public AActor, public IBFInteractable
{
	GENERATED_BODY()

public:
	ABFDefuser();

	virtual void Tick(float DeltaSeconds) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	// IBFInteractable: the defenders switch it off
	virtual FText GetInteractPrompt(const ACharacter* User) const override;
	virtual bool CanInteract(const ACharacter* User) const override;
	virtual void Interact(ACharacter* User) override;
	virtual float GetHoldSeconds(const ACharacter* User) const override { return BFMatch::DisableSeconds; }
	virtual FText GetHoldText(const ACharacter* User) const override;
	virtual float GetReach() const override { return 240.f; }

	/** Server. */
	void Carry(ABFPlayerState* NewCarrier);
	void Drop(const FVector& Where);
	void Plant(ABFBomb* OnBomb, const ABFCharacter* Planter);
	/** The round is over: it goes quiet as it is. */
	void Freeze();
	void Finish();

	EBFDefuserState GetState() const { return State; }
	ABFPlayerState* GetCarrier() const { return Carrier; }
	ABFBomb* GetBomb() const { return Bomb; }
	/** Where it is looked at. */
	FVector GetSightPoint() const;

	UPROPERTY(VisibleAnywhere, Category = "Defuser") TObjectPtr<USceneComponent> Root;
	UPROPERTY(VisibleAnywhere, Category = "Defuser") TObjectPtr<UStaticMeshComponent> Body;
	UPROPERTY(VisibleAnywhere, Category = "Defuser") TObjectPtr<UBoxComponent> Hitbox;
	UPROPERTY(VisibleAnywhere, Category = "Defuser") TObjectPtr<UPointLightComponent> Light;

	/** The size of the device without its model (cm). */
	static FVector BodySize() { return FVector(26.f, 19.f, 11.f); }

private:
	UFUNCTION()
	void OnRep_State();
	void ApplyState();
	/** Puts it on the floor under a point. */
	void SetDown(const FVector& Where, float Yaw, const AActor* Ignore);
	/** Sets the light, and the lens of the model to the same colour and strength. */
	void Shine(float Intensity);

	UPROPERTY(ReplicatedUsing = OnRep_State)
	EBFDefuserState State = EBFDefuserState::Carried;

	UPROPERTY(Replicated)
	TObjectPtr<ABFPlayerState> Carrier;

	UPROPERTY(Replicated)
	TObjectPtr<ABFBomb> Bomb;

	UPROPERTY(ReplicatedUsing = OnRep_State)
	bool bFrozen = false;

	float BeepClock = 0.f;
	float Flash = 0.f;

	/** The lens of the model (its "Spia" slot), lit with the light. */
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> Lens;
};
