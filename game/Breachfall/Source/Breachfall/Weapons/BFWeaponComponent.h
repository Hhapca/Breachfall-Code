#pragma once

#include "Components/ActorComponent.h"
#include "CoreMinimal.h"
#include "Engine/NetSerialization.h"
#include "BFWeaponComponent.generated.h"

class ABFCharacter;
struct FBFWeaponData;

/**
 * The two weapons of an operator, a main one and a pistol, one at a time in the hands. Their numbers come from the
 * catalogue (Content/Data/armi.json). A bullet leaves from the middle of the view and is worked out on the server: it goes on through window panes, hurts operators (the head is always fatal), breaks
 * drones and cameras with one hit, and leaves dust, a sound and a hole on everything else.
 */
UCLASS()
class BREACHFALL_API UBFWeaponComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UBFWeaponComponent();
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	/** Pellets of a shotgun in the head: not fatal like a bullet, but this much worse than in the body. */
	static constexpr float PelletHeadFactor = 2.f;
	/** From one weapon to the other. */
	static constexpr float SwapSeconds = 0.5f;

	/** Server: what the operator carries. The pistol can be None. */
	void Give(FName NewPrimary, FName NewSidearm);
	/** Server: the bots' bullets are weaker than a player's. */
	void SetDamageScale(float Scale);

	/** Main weapon in hand, magazines full. */
	void Arm();
	void Disarm();
	/** Slung away (on the floor) or back in the hands, with the rounds it had. */
	void Holster(bool bAway);
	bool IsArmed() const { return bArmed; }
	FText GetWeaponName() const;
	FName GetWeapon() const { return bSidearmOut ? Sidearm : Primary; }
	/** The sound of a shot of this weapon, for the replay (no bullet leaves). */
	void PlayShotSound() const;
	/** The one not in the hands; empty if there is none. */
	FText GetOtherName() const;
	bool IsSidearmOut() const { return bSidearmOut; }

	/** Takes the pistol (or the main weapon) in the hands. */
	void Swap(bool bToSidearm);
	bool IsSwapping() const { return SwapLeft > 0.f; }
	/** 0..1 along the change of weapon; 0 when there is none. */
	float GetSwapAlpha() const { return SwapLeft > 0.f ? 1.f - SwapLeft / SwapSeconds : 0.f; }

	void SetTrigger(bool bHeld);
	bool IsTriggerHeld() const { return bTrigger; }

	void Reload();
	bool IsReloading() const { return ReloadLeft > 0.f; }
	/** 0..1 along the reload; 0 when there is none. */
	float GetReloadAlpha() const { return ReloadLeft > 0.f ? 1.f - ReloadLeft / ReloadSeconds : 0.f; }

	int32 GetMagazine() const { return Magazine; }
	int32 GetReserve() const { return Reserve; }
	int32 GetBurst() const { return Burst; }

	/** How far from the middle a bullet can go now (degrees): the crosshair opens by this. */
	float GetSpread() const;
	/** Multiplier (MinDamageFactor..1) for a body shot at this distance (cm). */
	float GetDamageFactor(float Distance) const;
	/** Side recoil (degrees) for this 1-based shot number in the burst. */
	float GetSideRecoil(int32 Shot) const;

	/** Server: one bullet along a line; true when it hit an operator, a drone or a camera. */
	bool Shoot(const FVector& From, const FVector& Direction);
	/** Server: one shot of the weapon in the hands, all its pellets, within this many degrees of the line. The pellets
	 *  that reach the same operator hurt as one hit. */
	bool ShootAll(const FVector& From, const FVector& Direction, float Spread);

	/** On every machine, for the arms and the body that hold the rifle. */
	FSimpleMulticastDelegate OnShot;
	FSimpleMulticastDelegate OnReloadStarted;
	FSimpleMulticastDelegate OnSwapped;

	// ---- the weapon in the hands (from the catalogue) ----
	UPROPERTY(EditAnywhere, Category = "Weapon") int32 MagazineSize = 30;
	UPROPERTY(EditAnywhere, Category = "Weapon") int32 ReserveSize = 120;
	UPROPERTY(EditAnywhere, Category = "Weapon") bool bAutomatic = true;
	UPROPERTY(EditAnywhere, Category = "Weapon") int32 Pellets = 1;
	UPROPERTY(EditAnywhere, Category = "Weapon") float ShotPitch = 1.f;
	UPROPERTY(EditAnywhere, Category = "Weapon") float RoundsPerMinute = 690.f;
	UPROPERTY(EditAnywhere, Category = "Weapon") float Damage = 36.f;
	/** Distance up to which a body shot deals full damage (cm). */
	UPROPERTY(EditAnywhere, Category = "Weapon") float FalloffStart = 2500.f;
	/** Distance at which a body shot reaches its lowest damage (cm). */
	UPROPERTY(EditAnywhere, Category = "Weapon") float FalloffEnd = 4500.f;
	/** Fraction of Damage kept at FalloffEnd and beyond. */
	UPROPERTY(EditAnywhere, Category = "Weapon") float MinDamageFactor = 0.6f;
	/** A head shot. */
	UPROPERTY(EditAnywhere, Category = "Weapon") float HeadDamage = 400.f;
	/** A bullet in the legs hurts less than one in the chest. */
	UPROPERTY(EditAnywhere, Category = "Weapon") float LegsFactor = 0.75f;
	/** A bullet keeps this much after each thing it goes through (boards, doors, furniture, plasterboard), and no more than MaxPassed. */
	UPROPERTY(EditAnywhere, Category = "Weapon") float PassForce = 0.7f;
	UPROPERTY(EditAnywhere, Category = "Weapon") float PassDepth = 1.f;
	static constexpr int32 MaxPassed = 2;
	/** How thick a thing of this surface a rifle bullet still goes through (cm); 0: it stops there. */
	static float GetPassable(FName Surface);
	UPROPERTY(EditAnywhere, Category = "Weapon") float Range = 12000.f;
	UPROPERTY(EditAnywhere, Category = "Weapon") float ReloadSeconds = 2.2f;
	UPROPERTY(EditAnywhere, Category = "Weapon") float HipSpread = 2.1f;
	UPROPERTY(EditAnywhere, Category = "Weapon") float AimSpread = 0.12f;
	UPROPERTY(EditAnywhere, Category = "Weapon") float AimSeconds = 0.38f;
	UPROPERTY(EditAnywhere, Category = "Weapon") float RaiseSeconds = 0.22f;
	/** How far each shot pushes the view up (degrees). */
	UPROPERTY(EditAnywhere, Category = "Weapon") float RecoilUp = 0.46f;
	UPROPERTY(EditAnywhere, Category = "Weapon") float RecoilSide = 0.2f;

protected:
	UFUNCTION(Server, Reliable)
	void Server_Fire(FVector_NetQuantize From, FVector_NetQuantizeNormal Direction, float Spread);
	UFUNCTION(Server, Reliable)
	void Server_Reload();
	UFUNCTION(Server, Reliable)
	void Server_Swap(bool bToSidearm);
	UFUNCTION(NetMulticast, Reliable)
	void Multicast_Swap();
	UFUNCTION()
	void OnRep_Weapon();
	UFUNCTION(NetMulticast, Unreliable)
	void Multicast_Shot(FVector_NetQuantize End);
	UFUNCTION(NetMulticast, Reliable)
	void Multicast_Reload();
	UFUNCTION(NetMulticast, Unreliable)
	void Multicast_Impact(FVector_NetQuantize Location, FVector_NetQuantizeNormal Normal, FName Surface, UPrimitiveComponent* On);
	UFUNCTION(Client, Unreliable)
	void Client_Hit(bool bLast);
	/** Server: whoever of the other side the last bullet has gone close to feels it. */
	void PassClose(const FVector& From, const FVector& To) const;

private:
	ABFCharacter* GetOperator() const;
	void FireOnce();
	/** Takes the numbers of the weapon in the hands from the catalogue. */
	void Apply();
	static const FBFWeaponData* DataOf(FName Weapon);

	/** What the pellets of one shot did to each operator. */
	struct FPellets
	{
		float Body = 0.f;
		float Head = 0.f;
		FHitResult Hit;
	};
	/** Where a bullet that has met something comes out of it; false when it stays inside. */
	bool FindExit(const FHitResult& Hit, const FVector& Along, FName Surface, FVector& OutExit) const;
	bool Trace(const FVector& From, const FVector& Direction, TMap<ABFCharacter*, FPellets>* Gather);

	UPROPERTY(Replicated) bool bArmed = false;
	UPROPERTY(Replicated) int32 Magazine = 0;
	UPROPERTY(Replicated) int32 Reserve = 0;
	UPROPERTY(ReplicatedUsing = OnRep_Weapon) FName Primary;
	UPROPERTY(ReplicatedUsing = OnRep_Weapon) FName Sidearm;
	UPROPERTY(ReplicatedUsing = OnRep_Weapon) bool bSidearmOut = false;

	/** Server: the rounds of the weapon that is put away. */
	int32 OtherMagazine = 0;
	int32 OtherReserve = 0;
	float DamageScale = 1.f;

	bool bTrigger = false;
	bool bClicked = false;
	/** When the trigger was pulled, for the weapons that fire once a pull; negative once that shot is gone. */
	double PulledAt = -1.0;
	float SwapLeft = 0.f;
	double NextShot = 0.0;
	float ReloadLeft = 0.f;
	/** 0..1: grows while firing, opens the spread. */
	float Heat = 0.f;
	int32 Burst = 0;
	/** The last bullet put its target out of the game. */
	bool bLastBullet = false;
	/** End of the last trace, for the tracer. */
	FVector LastEnd = FVector::ZeroVector;
};
