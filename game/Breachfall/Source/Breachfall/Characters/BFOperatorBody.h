#pragma once

#include "Components/ChildActorComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "CoreMinimal.h"
#include "BFOperatorBody.generated.h"

class UAnimSequence;
class UBFOperatorAnim;
class UPointLightComponent;
class USkeletalMesh;
class UStaticMeshComponent;

/**
 * The uniform, moved by the body under it. The skin hidden by the clothes has been removed from the body, and from a
 * distance the body then stops working out the bones that moved that skin: the sleeves would stay behind. This piece
 * asks for the bones it needs.
 */
UCLASS()
class BREACHFALL_API UBFUniformMesh : public USkeletalMeshComponent
{
	GENERATED_BODY()

public:
	virtual void GetAdditionalRequiredBonesForLeader(int32 LODIndex, TArray<FBoneIndexType>& InOutRequiredBones) const override;
};

/**
 * The operator as everybody else sees them: the MetaHuman of the call sign in their own uniform, with the rifle in
 * their hands. The player does not see their own body in first person (only its shadow), but drones and cameras do.
 * Made of the same assets as the lobby: /Game/Characters/Squad, by name.
 */
UCLASS()
class BREACHFALL_API UBFOperatorBody : public UChildActorComponent
{
	GENERATED_BODY()

public:
	UBFOperatorBody();
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	/** "SCIROCCO" -> "Scirocco", the name of the assets. */
	static FString AssetName(FName Callsign);
	static USkeletalMesh* LoadUniform(FName Callsign);
	/** How far the soles of a uniform's boots go under the bare feet they were fitted on, in cm. */
	static float SoleHeight(const USkeletalMesh* Clothes);
	/** Loads everything an operator needs and keeps it in a list. */
	static void Preload(FName Callsign, TArray<TObjectPtr<UObject>>& Keep);

	void Dress(FName Callsign);
	/** Out of the game, pushed along a direction: the clip of the hit, then the weight of the body. */
	void Fall(const FVector& Direction);
	/** On the floor and still alive: the end of a fall, held, with the rifle away. */
	void Collapse(const FVector& Direction);
	/** Helped up: the same fall played backwards, then the usual steps. */
	void Rise();
	bool IsCollapsed() const { return bCollapsed; }
	/** Where the chest is (world), also lying on the floor. */
	FVector GetChest() const;

	/** Where the bullets come out (world). */
	FTransform GetMuzzle() const;
	bool IsDressed() const { return Skeleton != nullptr; }
	USkeletalMeshComponent* GetSkeleton() const { return Skeleton; }
	USkeletalMeshComponent* GetUniform() const { return Uniform; }
	/** Feet over the floor and joints of the arms, to the log (console command BFBodies). */
	void Describe() const;

private:
	/** A tick later, once the character's own construction has run. */
	void Finish();
	void Shoot();
	void StartReload();
	void StartSwap() { ReloadTime = -1.f; }
	void UpdateAnimation(float DeltaTime);
	USkeletalMeshComponent* FindMesh(FName Name) const;

	/** From the clip of the hit to the weight of the body: it lies where it falls, along a wall or over a table. */
	void GoLimp();
	/** The rifle leaves the hands and lands on its side. */
	void DropRifle();
	void ShowRifle(bool bShow);
	/** Which clip of the falls fits a hit from this direction. */
	int32 ChooseFall(const FVector& Direction) const;
	void MoveDroppedRifle(float DeltaTime);

	UPROPERTY(Transient) TObjectPtr<USkeletalMeshComponent> Skeleton;
	UPROPERTY(Transient) TObjectPtr<UBFUniformMesh> Uniform;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> Rifle;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> Magazine;
	/** The one in the left hand while reloading. */
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> HandMagazine;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> Flash;
	UPROPERTY(Transient) TObjectPtr<UPointLightComponent> FlashLight;

	FName Callsign;
	float Sole = 0.f;
	float FlashLeft = 0.f;
	bool bNewFlash = false;
	float ReloadTime = -1.f;
	float PitchNow = 0.f;
	float CrouchNow = 0.f;
	/** Degrees head down, on a rope. */
	float TurnOver = 0.f;

	// ---- on the floor, still in the game ----
	bool bCollapsed = false;
	float RiseLeft = 0.f;
	UPROPERTY(Transient) TObjectPtr<UAnimSequence> FloorClip;
	// ---- out of the game ----
	bool bFallen = false;
	bool bLimp = false;
	float FallTime = 0.f;
	FVector FallDirection = FVector::ForwardVector;
	bool bRifleFalling = false;
	float RifleFloor = 0.f;
	FVector RifleVelocity = FVector::ZeroVector;
	FQuat RifleAtRest = FQuat::Identity;
};
