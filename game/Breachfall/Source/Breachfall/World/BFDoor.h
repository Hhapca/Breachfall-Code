#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "World/BFInteractable.h"
#include "BFDoor.generated.h"

class UStaticMeshComponent;
class UMaterialInterface;
class USoundBase;

/**
 * Hinged door built from engine primitives sized in centimetres, so the level script can fit one to
 * any opening. It swings away from whoever opens it, eases in and out like a real door (critically
 * damped spring), stops when a player is in the way and plays latch, creak and slam sounds.
 * Local frame: the hinge axis is the actor origin (bottom of the leaf), the leaf extends along +X and
 * its two faces look along -Y and +Y. The open state is replicated.
 */
UCLASS()
class BREACHFALL_API ABFDoor : public AActor, public IBFInteractable
{
	GENERATED_BODY()

public:
	ABFDoor();

	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	/** A new round: back as the level had it, at once. */
	virtual void Reset() override;

	// IBFInteractable
	virtual FText GetInteractPrompt(const ACharacter* User) const override;
	virtual void Interact(ACharacter* User) override;
	/** Not with a barricade over the same opening. */
	virtual bool CanInteract(const ACharacter* User) const override { return !IsBarricaded(); }
	bool IsBarricaded() const;
	/** The middle of the opening it closes (floor level). */
	FVector GetOpening() const { return GetActorTransform().TransformPosition(FVector(Width * 0.5f, 0.f, 0.f)); }

	/** +1 or -1: yaw direction that swings the leaf away from a user standing at UserLocation. */
	static int32 ComputeSwingDirection(const FTransform& DoorTransform, const FVector& UserLocation);

	/** Opens towards Direction (+1 / -1) or closes (0). Server only. */
	void SetOpenState(int32 NewState);

	UFUNCTION(BlueprintPure, Category = "Door") bool IsOpen() const { return OpenState != 0; }
	UFUNCTION(BlueprintPure, Category = "Door") int32 GetOpenState() const { return OpenState; }
	UFUNCTION(BlueprintPure, Category = "Door") float GetCurrentAngle() const { return CurrentAngle; }

	UPROPERTY(VisibleAnywhere, Category = "Door") TObjectPtr<USceneComponent> Root;
	UPROPERTY(VisibleAnywhere, Category = "Door") TObjectPtr<USceneComponent> Hinge;
	UPROPERTY(VisibleAnywhere, Category = "Door") TObjectPtr<UStaticMeshComponent> Leaf;
	/** Stiles, raised panels and hinges over the leaf: only for the eye. */
	UPROPERTY(VisibleAnywhere, Category = "Door") TObjectPtr<UStaticMeshComponent> Dress;
	UPROPERTY(VisibleAnywhere, Category = "Door") TObjectPtr<UStaticMeshComponent> RoseFront;
	UPROPERTY(VisibleAnywhere, Category = "Door") TObjectPtr<UStaticMeshComponent> LeverFront;
	UPROPERTY(VisibleAnywhere, Category = "Door") TObjectPtr<UStaticMeshComponent> RoseBack;
	UPROPERTY(VisibleAnywhere, Category = "Door") TObjectPtr<UStaticMeshComponent> LeverBack;

	UPROPERTY(EditAnywhere, Category = "Door") float Width = 82.f;
	UPROPERTY(EditAnywhere, Category = "Door") float Height = 204.f;
	UPROPERTY(EditAnywhere, Category = "Door") float Thickness = 4.f;
	UPROPERTY(EditAnywhere, Category = "Door") float HandleHeight = 102.f;
	UPROPERTY(EditAnywhere, Category = "Door") float OpenAngle = 100.f;
	/** Spring stiffness of the swing (1/s^2): about one second to open fully with the default. */
	UPROPERTY(EditAnywhere, Category = "Door") float SwingStiffness = 22.f;
	UPROPERTY(EditAnywhere, Category = "Door") TObjectPtr<UMaterialInterface> LeafMaterial;
	UPROPERTY(EditAnywhere, Category = "Door") TObjectPtr<UMaterialInterface> HandleMaterial;
	/** Drawn for a leaf of 90 x 4.5 x 205 cm (hinge at X 0, foot at Z 0), stretched to this one. First slot the wood, second the iron. */
	UPROPERTY(EditAnywhere, Category = "Door") TObjectPtr<UStaticMesh> DressMesh;
	/** State when the level starts: -1, 0 (closed) or +1. */
	UPROPERTY(EditAnywhere, Category = "Door") int32 InitialState = 0;

protected:
	virtual void BeginPlay() override;

private:
	UFUNCTION()
	void OnRep_OpenState();

	void ApplyAngle(float Angle);
	bool IsLeafBlockedAt(float Angle) const;
	void PlayDoorSound(const TArray<TObjectPtr<USoundBase>>& List, float Volume) const;

	UPROPERTY(ReplicatedUsing = OnRep_OpenState)
	int8 OpenState = 0;

	float CurrentAngle = 0.f;
	float AngularVelocity = 0.f;
	float CreakCooldown = 0.f;
};
