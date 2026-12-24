#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "World/BFInteractable.h"
#include "BFHostage.generated.h"

class ABFCharacter;
class UAnimSequence;
class UChildActorComponent;
class UStaticMeshComponent;

/**
 * The hostage of a round of the hostage objective: a civilian with a sack over the head, crouched in the room of the
 * objective. An attacker who holds the interaction key beside them takes them along: they follow that attacker, step by
 * step on the attacker's own path, and once out of the house the round goes to the attack. If the attacker goes down they
 * crouch where they are, until another attacker takes them. Bullets hurt them: whoever kills the hostage loses the round
 * (ABFGameMode::NoteHostageKilled).
 */
UCLASS()
class BREACHFALL_API ABFHostage : public ACharacter, public IBFInteractable
{
	GENERATED_BODY()

public:
	ABFHostage();

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual float TakeDamage(float DamageAmount, const FDamageEvent& DamageEvent, AController* EventInstigator, AActor* DamageCauser) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	// IBFInteractable: an attacker takes them along, or lets them go
	virtual FText GetInteractPrompt(const ACharacter* User) const override;
	virtual bool CanInteract(const ACharacter* User) const override;
	virtual void Interact(ACharacter* User) override;
	virtual float GetHoldSeconds(const ACharacter* User) const override;
	virtual FText GetHoldText(const ACharacter* User) const override;
	virtual float GetReach() const override { return 200.f; }

	ABFCharacter* GetEscort() const { return Escort; }
	bool IsAlive() const { return Health > 0.f; }
	float GetHealth() const { return Health; }
	/** The middle of the body, crouched or walking: what the eyes look for. */
	FVector GetSightPoint() const;
	/** Server: lets go of the escort (who went down, or left), and crouches where they are. */
	void Release();

	static constexpr float MaxHealth = 100.f;
	/** Holding the key to take them along, or back. */
	static constexpr float TakeSeconds = 2.f;

	UPROPERTY(VisibleAnywhere, Category = "Hostage") TObjectPtr<UChildActorComponent> Body;
	/** The sack over the head. */
	UPROPERTY(VisibleAnywhere, Category = "Hostage") TObjectPtr<UStaticMeshComponent> Sack;
	/** The cord that ties the sack at the neck, and the cloth gathered under it. */
	UPROPERTY(VisibleAnywhere, Category = "Hostage") TObjectPtr<UStaticMeshComponent> Cord;
	UPROPERTY(VisibleAnywhere, Category = "Hostage") TObjectPtr<UStaticMeshComponent> Gather;

private:
	/** A tick later: the civilian body, without the grooms and the face, under the sack. */
	void Dress();
	void FollowEscort(float DeltaSeconds);
	void UpdateBody(float DeltaSeconds);
	void Die(AController* Killer);

	UFUNCTION()
	void OnRep_Health();

	UPROPERTY(Replicated)
	TObjectPtr<ABFCharacter> Escort;

	UPROPERTY(ReplicatedUsing = OnRep_Health)
	float Health = MaxHealth;

	/** Where the escort walked, a point every forty centimetres: the hostage walks it behind them. */
	TArray<FVector> Trail;
	UPROPERTY(Transient) TObjectPtr<USkeletalMeshComponent> Skeleton;
	UPROPERTY(Transient) TObjectPtr<UAnimSequence> IdleClip;
	UPROPERTY(Transient) TObjectPtr<UAnimSequence> WalkClip;
	float CrouchNow = 1.f;
	bool bDead = false;
};
