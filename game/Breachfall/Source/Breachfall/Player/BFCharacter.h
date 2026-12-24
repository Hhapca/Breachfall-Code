#pragma once

#include "CoreMinimal.h"
#include "Game/BFMatchTypes.h"
#include "GameFramework/Character.h"
#include "Player/BFCharacterMovement.h"
#include "World/BFInteractable.h"
#include "BFCharacter.generated.h"

class ABFPlayerState;
class ABFRopeWall;
class UStaticMeshComponent;
class UCameraComponent;
class UBFFirstPersonView;
class UBFInputConfig;
class UBFOperatorBody;
class UBFWeaponComponent;
class USoundBase;
struct FMinimalViewInfo;
struct FInputActionValue;

/** Holding the interaction key on something that asks for it: putting the defuser on a bomb, a reinforcement up. */
USTRUCT()
struct FBFWork
{
	GENERATED_BODY()

	UPROPERTY() TObjectPtr<AActor> Target;
	UPROPERTY() float Seconds = 0.f;
	/** Server time when it started. */
	UPROPERTY() double Start = 0.0;
};

/** On their feet; on the floor but still in the round (a comrade can get them up); out of the round. */
UENUM()
enum class EBFLife : uint8
{
	Up,
	Down,
	Out
};

/** The picture of a moment that has passed, shown from this operator's eyes on one machine (UBFWatchTool). */
struct FBFShownView
{
	bool bOn = false;
	FVector Eye = FVector::ZeroVector;
	FRotator View = FRotator::ZeroRotator;
	bool bAim = false;
	/** Along the floor (cm/s). */
	float Speed = 0.f;
};

/**
 * First-person operator with tactical movement: walk, sprint (limited by stamina), slow walk, crouch,
 * prone, lean left/right (Q/E, blocked by walls), aim-down-sights field of view, footsteps that sound
 * like the floor they land on, melee (V: breaks glass) and interaction (F: doors, switches, own drones).
 * In a mission (ABFGameMode) they also have a side, a call sign, a rifle (UBFWeaponComponent), health, and two
 * looks: the body the others and the cameras see (UBFOperatorBody) and the arms of the first person
 * (UBFFirstPersonView). Bots drive the same operator (ABFBotController).
 * The camera is finalised in CalcCamera so lean, bob and FOV never lag one frame behind the mouse.
 */
UCLASS()
class BREACHFALL_API ABFCharacter : public ACharacter, public IBFInteractable
{
	GENERATED_BODY()

public:
	ABFCharacter(const FObjectInitializer& ObjectInitializer);

	virtual void Tick(float DeltaSeconds) override;
	virtual void SetupPlayerInputComponent(UInputComponent* PlayerInputComponent) override;
	virtual void PawnClientRestart() override;
	virtual void CalcCamera(float DeltaTime, FMinimalViewInfo& OutResult) override;
	virtual void Landed(const FHitResult& Hit) override;
	virtual void BeginPlay() override;
	virtual void PossessedBy(AController* NewController) override;
	virtual float TakeDamage(float DamageAmount, const FDamageEvent& DamageEvent, AController* EventInstigator, AActor* DamageCauser) override;
	virtual void GetActorEyesViewPoint(FVector& OutLocation, FRotator& OutRotation) const override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	/** Speed the movement component should use right now. */
	UFUNCTION(BlueprintPure, Category = "Breachfall|Movement")
	float GetDesiredSpeed() const;

	UFUNCTION(BlueprintPure, Category = "Breachfall|Movement")
	EBFStance GetStance() const;

	UBFCharacterMovement* GetBFMovement() const;

	// ---- mission ----
	/** Side and operator, from the player or bot who drives them; they stay while the player is on a drone. */
	EBFSide GetSide() const { return Side; }
	FName GetCallsign() const { return Callsign; }

	/** Driven by the person at this machine (the engine calls a bot "locally controlled" too). */
	bool IsLocalPlayer() const;

	// ---- health: the build of the operator, the floor, the comrade who gets them up ----
	float GetHealth() const { return Health; }
	/** The most health they can have: their build (light 100, medium 110, heavy 125) and the armour plate over it. */
	float GetMaxHealth() const;
	EBFLife GetLife() const { return Life; }
	/** Not on their feet: on the floor or out. Neither shoots, works nor looks through a device. */
	bool IsDown() const { return Life != EBFLife::Up; }
	/** On the floor and bleeding: a comrade can still get them up. */
	bool IsDowned() const { return Life == EBFLife::Down; }
	bool IsOut() const { return Life == EBFLife::Out; }
	/** On the floor: the blood left (from DownedBlood to 0), and how many seconds it lasts at the pace of now. */
	float GetBlood() const { return Blood; }
	float GetBleedSecondsLeft() const;
	bool IsPressingWound() const { return bPressingWound; }
	bool IsBeingRevived() const { return bBeingRevived; }
	/** Server, on the floor: the hand on the wound (the blood goes half as fast, but they cannot crawl). */
	void PressWound(bool bPress);
	/** Server: back on their feet, with a little health (a comrade has finished, or a medic from afar). */
	void Revive(ACharacter* By);
	/** Server: an armour plate on the vest until the end of the round: more health, and the floor before the end. */
	void WearArmorPlate();
	bool HasArmorPlate() const { return bArmorPlate; }
	/** Server, for tests and the console: straight to the floor, as if a bullet had taken the last health. */
	void KnockDown(AController* By);
	/** Server: out now, from the floor or on their feet (the round is over for their side). */
	void BleedOut() { Die(nullptr); }
	/** Seconds since the last wound (very large when there is none). */
	float GetWoundAge() const;
	/** Where the chest is now (on the floor too): what a comrade looks at to help. */
	FVector GetChest() const;

	/** Server: an explosion here; every operator in the radius is hurt, less behind something. Returns how many. */
	static int32 BlastAround(UWorld* World, const FVector& Where, float Radius, float Damage, AController* By, AActor* Causer);

	// ---- the rules of the floor (health, seconds, cm/s) ----
	static constexpr float DownedBlood = 20.f;
	static constexpr float BleedSeconds = 30.f;
	static constexpr float ReviveSeconds = 5.f;
	static constexpr float ReviveHealth = 20.f;
	static constexpr float CrawlSpeed = 70.f;
	static constexpr float PlateHealth = 20.f;
	/** A hit that goes this far past the health left puts them out at once, without the floor (not with a plate). */
	static constexpr float Overkill = 30.f;
	/** After being helped up: the seconds it takes to stand. */
	static constexpr float GetUpSeconds = 1.1f;

	// ---- IBFInteractable: a comrade on the floor, to be helped up with the key held ----
	virtual FText GetInteractPrompt(const ACharacter* User) const override;
	virtual bool CanInteract(const ACharacter* User) const override;
	virtual void Interact(ACharacter* User) override;
	virtual float GetHoldSeconds(const ACharacter* User) const override { return ReviveSeconds; }
	virtual FText GetHoldText(const ACharacter* User) const override;
	virtual void OnHoldStarted(ACharacter* User) override;
	virtual void OnHoldEnded(ACharacter* User, bool bDone) override;
	virtual float GetReach() const override { return 240.f; }

	/** A bullet along this line: true when it meets the body, not just the capsule around it. */
	bool ResolveBullet(const FVector& From, const FVector& Direction, FVector& OutPoint, bool& bOutHead, bool* bOutLegs = nullptr) const;
	/** Still where the round has put them: nobody has had the time to do anything yet. */
	bool IsAtTheStart() const { return FVector::DistSquared2D(StartPlace, GetActorLocation()) < FMath::Square(300.0); }
	/** How far the head is from the middle of the body while leaning (world, cm): what looks out can be hit. */
	FVector GetLeanOffset() const;
	/** Where the operator came into the world. */
	FVector StartPlace = FVector::ZeroVector;

	/** The player's hands are on a drone or a camera: every key is let go. */
	void ReleaseInput();
	/** From now on the keyboard drives the operator. */
	void TakeKeys() { AddDefaultMappingContext(); }

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Mission") TObjectPtr<UBFWeaponComponent> Weapon;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Mission") TObjectPtr<UBFOperatorBody> Body;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Mission") TObjectPtr<UBFFirstPersonView> FirstPerson;

	/** The weapon pushes the view (degrees: up, right). */
	void AddRecoil(float Up, float Right);
	/** A shot of this player hit an operator, a drone or a camera (bLast: and it was enough). */
	void ShowHitMarker(bool bLast) { HitMarkerAlpha = 1.f; bLastHit = bLast; }

	// ---- the replay, on one machine only (UBFWatchTool) ----
	/** Whoever looks through this operator's eyes sees this instead of now; bOn false: now again. */
	void SetShownView(const FBFShownView& NewView) { Shown = NewView; }
	const FBFShownView& GetShownView() const { return Shown; }
	/** The arms and the sound of a shot that was fired then. */
	void ReplayShot();
	/** The arms and the rifle of this operator, for a comrade who looks through their eyes. */
	void DressFirstPerson();
	/** Before spawning: a figure that only stands where somebody was. It takes no part in the game. */
	void BecomeStandIn(const ABFCharacter* Of);
	void DressStandIn(const ABFCharacter* Of);
	void PoseStandIn(const FVector& Where, const FRotator& View, float HalfHeight, const FVector& Pace);
	bool IsStandIn() const { return bStandIn; }

	/** Leans to a side (-1 left, +1 right, 0 upright): what Q and E do, for whoever drives the operator without keys. */
	void SetLeanInput(int32 Direction) { LeanInput = FMath::Clamp(Direction, -1, 1); }

	/** -1 = fully leaning left, +1 = fully leaning right. */
	UFUNCTION(BlueprintPure, Category = "Breachfall|Camera")
	float GetLeanAlpha() const { return LeanAlpha; }

	/** 0..1 sprint stamina. */
	UFUNCTION(BlueprintPure, Category = "Breachfall|Movement")
	float GetStamina() const { return Stamina; }

	UFUNCTION(BlueprintPure, Category = "Breachfall|Movement")
	bool IsExhausted() const { return bExhausted; }

	UFUNCTION(BlueprintPure, Category = "Breachfall|Camera")
	bool IsAiming() const { return bWantsAim; }
	/** 0 at the hip, 1 with the sight in front of the eye: it takes the time of the weapon. */
	float GetAimAlpha() const { return AimAlpha; }
	/** Whether the weapon can fire now: not while it comes up after a sprint, nor with the hands on a sill. */
	bool IsWeaponUp() const;
	bool IsSprinting() const { return SprintBuild > 0.35f; }
	/** Whoever drives the operator without keys (the bots). */
	void SetAiming(bool bAim) { bWantsAim = bAim; }
	/** Something low in front that SPACE goes over now. */
	bool CanVaultNow() const { return bCanVault; }
	bool IsVaulting() const;
	/** 0 to 1 along a vault. */
	float GetVaultAlpha() const;
	/** Server: starts going over what is in front, if it can. */
	bool TryVault();
	/** What the same key does now: from a rope, in through a window or onto the roof. */
	FText GetVaultPrompt() const;

	// ---- the rope: the attackers on the walls outside ----
	/** Server: hooks the rope of a wall; null: lets go. */
	void SetRope(ABFRopeWall* Wall);
	ABFRopeWall* GetRope() const { return Rope; }
	bool IsOnRope() const { return Rope != nullptr; }
	/** Head down on the rope: to look and shoot into a window from above. */
	bool IsUpsideDown() const { return bUpsideDown; }
	void SetUpsideDown(bool bDown);
	bool WantsToHurry() const { return bWantsSprint; }
	/** The blow with the rifle: what V does, for the bots as well. False: too soon after the last one. */
	bool TryMelee();
	/** Server: a bullet has gone past, this close (0 to 1). */
	void FeelBullet(float Strength);
	/** Where the last bullet that hurt was going. */
	FVector GetLastHitDirection() const { return LastHitDirection; }

	// ---- work: the interaction key held down (the operator stands still and does not shoot) ----
	/** Server: starts the work on something that asks for the key held (the bots call it directly). */
	bool StartWork(AActor* Target);
	/** Server: the key is let go; the work is lost unless it was finished. */
	void StopWork();
	AActor* GetWorkTarget() const { return Work.Target; }
	bool IsWorking() const { return Work.Target != nullptr; }
	/** 0 to 1. */
	float GetWorkProgress() const;
	FText GetWorkText() const;

	/** Who of the other team hurt this operator in the round (assists). */
	const TArray<TWeakObjectPtr<ABFPlayerState>>& GetHurtBy() const { return HurtBy; }

	/** What the crosshair rests on and can be used with F, or null. */
	AActor* GetFocusedInteractable() const { return FocusedInteractable.Get(); }
	FText GetFocusedPrompt() const;

	/** 1 right after a melee hit landed, fading to 0 (HUD hit marker). */
	float GetHitMarkerAlpha() const { return HitMarkerAlpha; }
	/** The last hit put the target out of the game. */
	bool WasLastHit() const { return bLastHit; }

	/** Distance in cm between two footsteps at a ground speed (cadence of a real stride). */
	static float StrideLengthForSpeed(float Speed);

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Camera")
	TObjectPtr<UCameraComponent> FirstPersonCamera;

	// ---- tuning (centimetres, cm/s, degrees, seconds) ----
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Breachfall|Movement") float WalkSpeed = 330.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Breachfall|Movement") float SprintSpeed = 505.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Breachfall|Movement") float SlowWalkSpeed = 160.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Breachfall|Movement") float CrouchSpeed = 190.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Breachfall|Movement") float ProneSpeed = 75.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Breachfall|Movement") float AimSpeedMultiplier = 0.72f;
	/** With the sight up everybody moves alike, light or heavy: nobody strafes a duel away by being quick. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Breachfall|Movement") float AimSpeed = 230.f;
	/** Seconds of continuous sprint on a full stamina bar. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Breachfall|Movement") float SprintEndurance = 7.f;
	/** Seconds to refill an empty stamina bar. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Breachfall|Movement") float StaminaRecoveryTime = 9.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Breachfall|Camera") float EyeHeightStanding = 70.f;  // above capsule centre: eye at ~162 cm
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Breachfall|Camera") float EyeHeightCrouched = 40.f;  // eye at ~98 cm
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Breachfall|Camera") float EyeHeightProne = -6.f;     // eye at ~28 cm
	/** Leaning: how far the picture turns, towards the side of the key (never against it), and how far the weapon does. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Breachfall|Camera") float LeanViewTilt = 4.5f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Breachfall|Camera") float LeanWeaponTilt = 15.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Breachfall|Camera") float LeanDistance = 32.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Breachfall|Camera") float HipFOV = 82.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Breachfall|Camera") float AimFOV = 62.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Breachfall|Camera") float LookSensitivity = 1.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Breachfall|Camera") float HeadBobAmount = 0.7f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Breachfall|Interaction") float InteractRange = 190.f;
	/** The operator's own drone is small and on the floor: it can be picked up from here (from the eyes, cm). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Breachfall|Interaction") float PickUpRange = 250.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Breachfall|Melee") float MeleeRange = 150.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Breachfall|Melee") float MeleeDamage = 40.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Breachfall|Melee") float MeleeCooldown = 0.7f;

protected:
	virtual void OnStartCrouch(float HalfHeightAdjust, float ScaledHalfHeightAdjust) override;
	virtual void OnEndCrouch(float HalfHeightAdjust, float ScaledHalfHeightAdjust) override;

	void Input_Move(const FInputActionValue& Value);
	void Input_MoveStop(const FInputActionValue& Value);
	void Input_Look(const FInputActionValue& Value);
	void Input_Jump(const FInputActionValue& Value);
	void Input_JumpStop(const FInputActionValue& Value);
	bool WantsToSprint() const;
	void Input_SprintOn(const FInputActionValue& Value)   { bWantsSprint = true; }
	void Input_SprintOff(const FInputActionValue& Value)  { bWantsSprint = false; }
	void Input_SlowOn(const FInputActionValue& Value)     { bWantsSlow = true; }
	void Input_SlowOff(const FInputActionValue& Value)    { bWantsSlow = false; }
	void Input_AimOn(const FInputActionValue& Value)      { bWantsAim = true; }
	void Input_AimOff(const FInputActionValue& Value)     { bWantsAim = false; }
	void Input_LeanLeftOn(const FInputActionValue& Value)   { Lean(-1); }
	void Input_LeanLeftOff(const FInputActionValue& Value)  { if (LeanInput < 0) { LeanInput = 0; } }
	void Input_LeanRightOn(const FInputActionValue& Value)  { Lean(1); }
	void Input_LeanRightOff(const FInputActionValue& Value) { if (LeanInput > 0) { LeanInput = 0; } }
	void Input_CrouchPressed(const FInputActionValue& Value);
	void Input_CrouchReleased(const FInputActionValue& Value);
	void Input_Prone(const FInputActionValue& Value);
	void Input_Interact(const FInputActionValue& Value);
	void Input_InteractStop(const FInputActionValue& Value);
	void Input_Melee(const FInputActionValue& Value);
	void Input_Pause(const FInputActionValue& Value);
	void Input_FireOn(const FInputActionValue& Value);
	void Input_FireOff(const FInputActionValue& Value);
	void Input_Reload(const FInputActionValue& Value);
	void Input_Primary(const FInputActionValue& Value);
	void Input_Sidearm(const FInputActionValue& Value);
	void Input_OtherWeapon(const FInputActionValue& Value);
	void Input_Devices(const FInputActionValue& Value);
	void Input_ThrowDrone(const FInputActionValue& Value);
	void Input_Confirm(const FInputActionValue& Value);
	void Input_Ping(const FInputActionValue& Value);
	void Input_WheelOn(const FInputActionValue& Value);
	void Input_WheelOff(const FInputActionValue& Value);
	/** Out of the game the same keys change the comrade who is watched. */
	void Lean(int32 Direction);

	UFUNCTION(Server, Reliable)
	void Server_Interact(AActor* Target);
	UFUNCTION(Client, Unreliable)
	void Client_BulletPassed(float Strength);
	UFUNCTION(Server, Reliable)
	void Server_StopWork();
	UFUNCTION(Server, Reliable)
	void Server_TurnOver(bool bDown);
	UFUNCTION(Server, Reliable)
	void Server_PressWound(bool bPress);

	UFUNCTION(Server, Reliable)
	void Server_Melee(FVector_NetQuantize Start, FVector_NetQuantizeNormal Direction);

	/** Impact sound and hit marker on every machine. */
	UFUNCTION(NetMulticast, Unreliable)
	void Multicast_MeleeImpact(FVector_NetQuantize Location, FName Surface, bool bDamagedSomething);

private:
	void EnsureInputConfig();
	void AddDefaultMappingContext();
	float ComputeLeanClearance(float Direction) const;
	void SetWantsCrouch(bool bWants);
	void UpdateStamina(float DeltaSeconds, float Speed2D, bool bGrounded);
	void UpdateFootsteps(float DeltaSeconds, float Speed2D, bool bGrounded);
	void UpdateInteractionFocus();
	/** Server: the work goes on, is finished or is lost. */
	void UpdateWork();
	void PlayFootstep(float Volume);
	void PlayBodySound(const TArray<TObjectPtr<USoundBase>>& List, float Volume);
	bool TraceGround(FHitResult& OutHit) const;
	void SyncEyeWithCapsule();
	void ApplyUserSettings();

	UFUNCTION()
	void OnRep_IsProne();
	UFUNCTION()
	void OnRep_Rope();
	/** The line from the edge of the roof to the belt. */
	void UpdateRopeLine();
	UFUNCTION()
	void OnRep_Callsign();
	UFUNCTION()
	void OnRep_Health();
	UFUNCTION()
	void OnRep_Life();

	/** Server: health at zero. To the floor, or out at once. */
	void GoDown(AController* By);
	void Die(AController* By);
	/** Server: the blood goes while on the floor; when it is over, they are out. */
	void UpdateBleeding(float DeltaSeconds);
	/** A comrade on the floor near the crosshair, or null. */
	ABFCharacter* FindDownedComrade() const;

	/** What everybody sees and hears when the operator goes to the floor, gets up from it, is out. */
	void FallToFloor();
	void GetUp();
	void FallDown();

	UPROPERTY(ReplicatedUsing = OnRep_Rope)
	TObjectPtr<ABFRopeWall> Rope;
	UPROPERTY(Replicated)
	bool bUpsideDown = false;
	UPROPERTY(VisibleAnywhere, Category = "Mission")
	TObjectPtr<UStaticMeshComponent> RopeLine;
	bool bVaultRoof = false;
	bool bVaultWindow = false;

	UPROPERTY(Replicated)
	EBFSide Side = EBFSide::None;
	UPROPERTY(ReplicatedUsing = OnRep_Callsign)
	FName Callsign;
	UPROPERTY(ReplicatedUsing = OnRep_Health)
	float Health = 100.f;
	UPROPERTY(ReplicatedUsing = OnRep_Life)
	EBFLife Life = EBFLife::Up;
	UPROPERTY(Replicated)
	float Blood = 0.f;
	UPROPERTY(Replicated)
	bool bPressingWound = false;
	UPROPERTY(Replicated)
	bool bBeingRevived = false;
	UPROPERTY(Replicated)
	bool bArmorPlate = false;
	/** Where the last bullet was going. */
	UPROPERTY(Replicated)
	FVector_NetQuantizeNormal LastHitDirection = FVector::ForwardVector;

	UPROPERTY(Replicated)
	FBFWork Work;

	FBFShownView Shown;
	bool bStandIn = false;
	float ShownFOV = 82.f;

	TArray<TWeakObjectPtr<ABFPlayerState>> HurtBy;
	bool bLastHitHead = false;
	/** Who put them on the floor: theirs is the kill if the blood runs out. */
	TWeakObjectPtr<AController> DownedBy;
	TWeakObjectPtr<ACharacter> Reviver;
	/** What this machine has shown of the life so far. */
	EBFLife LifeShown = EBFLife::Up;

	UPROPERTY(Transient)
	TObjectPtr<UBFInputConfig> InputConfig;

	/** Replicated to other players so their copy of this capsule gets the right height. */
	UPROPERTY(ReplicatedUsing = OnRep_IsProne)
	bool bIsProne = false;

	TWeakObjectPtr<AActor> FocusedInteractable;

	double WoundTime = -1000.0;
	float LastHealth = 100.f;
	/** 0 to 1: the view of whoever is out; of whoever is on the floor. */
	float DownAlpha = 0.f;
	float FloorAlpha = 0.f;
	/** Seconds still needed to be on their feet again after help. */
	float GetUpLeft = 0.f;
	bool bFallen = false;
	/** Recoil still to be given to the view, and the part that comes back by itself. */
	FVector2D RecoilPending = FVector2D::ZeroVector;
	FVector2D RecoilToRecover = FVector2D::ZeroVector;

	bool bWantsSprint = false;
	bool bWantsSlow = false;
	bool bWantsAim = false;
	bool bHoldToCrouch = false;
	bool bExhausted = false;
	int32 LeanInput = 0;
	float LeanAlpha = 0.f;
	float EyeZ = 70.f;
	float LastCapsuleHalfHeight = 92.f;
	float CurrentFOV = 82.f;
	float BobPhase = 0.f;
	float BobWeight = 0.f;
	/** The sight comes up; the sprint builds up; the weapon comes back up after it; the legs after a landing. */
	float AimAlpha = 0.f;
	float SprintBuild = 0.f;
	float RaiseLeft = 0.f;
	float LandSlow = 0.f;
	/** The view knocked by a wound or by a bullet close to the head: pitch, yaw, roll, on a spring. */
	FVector ViewKnock = FVector::ZeroVector;
	FVector ViewKnockSpeed = FVector::ZeroVector;
	bool bCanVault = false;
	float VaultCheck = 0.f;
	float Stamina = 1.f;
	float StaminaRegenDelay = 0.f;
	float StepDistance = 0.f;
	int32 StepCount = 0;
	float MaxFallSpeed = 0.f;
	float LandDip = 0.f;
	float LandDipVelocity = 0.f;
	float MeleeKick = 0.f;
	float LastMeleeTime = -100.f;
	float HitMarkerAlpha = 0.f;
	bool bLastHit = false;
	float BreathPhase = 0.f;
	EBFStance LastStance = EBFStance::Standing;
	FVector2D LastMoveInput = FVector2D::ZeroVector;
};
