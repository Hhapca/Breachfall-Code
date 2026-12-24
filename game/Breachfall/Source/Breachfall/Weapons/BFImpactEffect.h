#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "BFImpactEffect.generated.h"

class UInstancedStaticMeshComponent;
class UPrimitiveComponent;
class USoundBase;
class UStaticMesh;
class UStaticMeshComponent;

/** What a bullet (or a short circuit) throws up. */
UENUM()
enum class EBFImpact : uint8
{
	/** Plaster, concrete, tiles: a pale cloud and crumbs. */
	Dust,
	/** The same in red. */
	Brick,
	/** Metal and stone: hot splinters. */
	Sparks,
	Wood,
	Grass,
	Glass,
	/** A drone or a camera that breaks. */
	Electric,
	/** Cloth and the plates of a vest. */
	Cloth
};

/**
 * A short burst of small things: crumbs and sparks that fly and fall, puffs that swell and fade, a tracer, an empty
 * case. Everything is drawn with two instanced meshes and simulated here, then the actor destroys itself.
 */
UCLASS(NotPlaceable, Transient)
class BREACHFALL_API ABFImpactEffect : public AActor
{
	GENERATED_BODY()

public:
	ABFImpactEffect();
	virtual void Tick(float DeltaSeconds) override;

	static void SpawnBurst(UWorld* World, const FVector& Location, const FVector& Normal, EBFImpact Kind);
	/** A charge that opens a wall: fire for an instant, splinters, and a cloud that rolls along Way. Size 1: a doorway. */
	static void SpawnBlast(UWorld* World, const FVector& Location, const FVector& Way, float Size);
	static void SpawnTracer(UWorld* World, const FVector& From, const FVector& To);
	static void SpawnCasing(UWorld* World, const FTransform& Where, const FVector& Velocity);
	/** Something that falls out of the rifle (an empty case, an empty magazine) and stays on the floor for a while. */
	static void SpawnFalling(UWorld* World, UStaticMesh* Mesh, const FTransform& Where, const FVector& Velocity, float Seconds,
		USoundBase* FloorSound, bool bLieOnSide);

	/** A bullet on a surface: burst, sound and, where it can be seen, a hole. */
	static void BulletHit(UWorld* World, const FVector& Location, const FVector& Normal, FName Surface, UPrimitiveComponent* On);

	/** One of each thing, out of sight: the graphics card prepares them now and not at the first shots of the match. */
	static void WarmUp(UWorld* World);

	static EBFImpact KindOf(FName Surface);

private:
	struct FBit
	{
		FVector Location;
		FVector Velocity;
		FRotator Rotation;
		FRotator Spin;
		FVector Scale;
		FLinearColor Color;
		float Age = 0.f;
		float Life = 1.f;
		float Gravity = 980.f;
		float Drag = 0.f;
		/** How much it grows in its life. */
		float Growth = 0.f;
		/** A streak along its own velocity (sparks). */
		bool bStreak = false;
		bool bPuff = false;
		bool bBounce = false;
		/** Drawn by its own mesh (Loose), with a sound when it touches the floor. */
		bool bLoose = false;
		float RestRoll = 0.f;
		int32 Bounces = 0;
	};

	static ABFImpactEffect* Make(UWorld* World, const FVector& Location);
	void Add(FBit Bit);
	void Draw();

	UPROPERTY(Transient) TObjectPtr<UInstancedStaticMeshComponent> Solids;
	UPROPERTY(Transient) TObjectPtr<UInstancedStaticMeshComponent> Hot;
	UPROPERTY(Transient) TObjectPtr<UInstancedStaticMeshComponent> Puffs;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> Loose;
	UPROPERTY(Transient) TObjectPtr<USoundBase> FloorSound;

	TArray<FBit> Bits;
	/** Height of the floor under the burst: the crumbs stop there. */
	float FloorZ = -100000.f;
};
