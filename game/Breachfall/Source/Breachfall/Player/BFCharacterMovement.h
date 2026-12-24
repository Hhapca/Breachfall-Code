#pragma once

#include "CoreMinimal.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "BFCharacterMovement.generated.h"

UENUM(BlueprintType)
enum class EBFStance : uint8
{
	Standing,
	Crouching,
	Prone
};

/** Going over something low: a sill, a table, a low wall. Worked out once, when it starts. */
struct FBFVault
{
	/** Feet at the start, on top, at the end. */
	FVector From = FVector::ZeroVector;
	FVector Top = FVector::ZeroVector;
	FVector To = FVector::ZeroVector;
	FVector Ahead = FVector::ForwardVector;
	float Height = 0.f;
	float Seconds = 0.8f;
	float Time = 0.f;
	/** It ends on top of the thing, not beyond it. */
	bool bOnto = false;
	/** There is only room for somebody crouching where it ends. */
	bool bLow = false;
	/** From a rope: over the edge of the roof, or in through a window. */
	bool bRoof = false;
	bool bWindow = false;
	/** Panes and boards in the way: they break. */
	TArray<TWeakObjectPtr<AActor>> Panes;
};

/**
 * Character movement with three stances. Prone is a lower crouch: the engine's crouch code resizes the
 * capsule (keeping the feet on the ground and refusing to grow where there is no room), this component
 * only chooses the height. The prone request travels in the saved moves (FLAG_Custom_0), so it is
 * predicted on the client and verified by the server like crouching. Vaulting is a custom mode that follows a short
 * path worked out from the obstacle in front (FLAG_Custom_1).
 * On a rope (a third mode) the body hangs in front of a wall and the feet walk on it, up, down and sideways; the same key
 * that vaults swings in through a window or climbs onto the roof.
 */
UCLASS()
class BREACHFALL_API UBFCharacterMovement : public UCharacterMovementComponent
{
	GENERATED_BODY()

public:
	UBFCharacterMovement();

	virtual void UpdateCharacterStateBeforeMovement(float DeltaSeconds) override;
	virtual void UpdateFromCompressedFlags(uint8 Flags) override;
	virtual FNetworkPredictionData_Client* GetPredictionData_Client() const override;
	virtual float GetMaxSpeed() const override;
	virtual bool CanAttemptJump() const override;
	virtual float GetMaxBrakingDeceleration() const override;
	virtual void OnMovementModeChanged(EMovementMode PreviousMode, uint8 PreviousCustomMode) override;

	/** Something low in front that can be gone over from here. */
	bool FindVault(FBFVault& Out) const;
	bool IsVaulting() const { return MovementMode == MOVE_Custom && CustomMovementMode == VaultMode; }
	/** 0 to 1 along the vault; 0 when there is none. */
	float GetVaultAlpha() const { return IsVaulting() ? FMath::Clamp(Vault.Time / FMath::Max(Vault.Seconds, 0.01f), 0.f, 1.f) : 0.f; }
	const FBFVault& GetVault() const { return Vault; }

	/** Hooked to a wall; null: lets go and falls. */
	void SetRope(class ABFRopeWall* Wall);
	bool IsOnRope() const { return MovementMode == MOVE_Custom && CustomMovementMode == RopeMode; }

	static constexpr uint8 VaultMode = 1;
	static constexpr uint8 RopeMode = 2;
	/** On the rope (cm/s): up and sideways, down; more in a hurry, less aiming. */
	static constexpr float RopeUp = 130.f;
	static constexpr float RopeDown = 200.f;
	/** Seconds to hook it. */
	static constexpr float RopeHook = 0.55f;
	/** What can be gone over: from the height of a step to that of the chest (cm above the feet). */
	static constexpr float MinVault = 46.f;
	static constexpr float MaxVault = 125.f;
	/** How far in front of the body it may start. */
	static constexpr float VaultReach = 55.f;

	UFUNCTION(BlueprintPure, Category = "Stance") EBFStance GetStance() const;
	UFUNCTION(BlueprintPure, Category = "Stance") bool IsProne() const { return GetStance() == EBFStance::Prone; }

	/** Capsule half height of a stance (unscaled). */
	float HalfHeightFor(EBFStance Stance) const;

	/** Input request; applied by the movement update when the stance can change. */
	uint8 bWantsToProne : 1;
	/** Input request, spent as soon as it has been looked at. */
	uint8 bWantsToVault : 1;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Stance") float CrouchHalfHeight = 58.f;
	/** Equal to the capsule radius: the capsule becomes a 68 cm ball, low enough to crawl under a table. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Stance") float ProneHalfHeight = 34.f;
	/** Crawling, about 0.75 m/s. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Stance") float MaxProneSpeed = 75.f;

protected:
	virtual void PhysCustom(float DeltaTime, int32 Iterations) override;

private:
	void StartVault(const FBFVault& Way);
	/** From the rope: a window beside the body, or the edge of the roof over it. */
	bool FindRopeWay(FBFVault& Out) const;
	void PhysRope(float DeltaTime);
	TWeakObjectPtr<class ABFRopeWall> Rope;
	float HookTime = 0.f;
	FBFVault Vault;
	bool TrySetStance(EBFStance Target);
};
