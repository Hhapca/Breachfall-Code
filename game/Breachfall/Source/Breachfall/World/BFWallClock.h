#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "BFWallClock.generated.h"

class UStaticMeshComponent;

/**
 * Wall clock whose hands show the real local time (the second hand ticks once per second, like a
 * quartz movement). Built from a clock model whose hands are separate meshes sharing one origin.
 * Hands turn about the model's Y axis (the dial faces +Y, as Poly Haven models do).
 */
UCLASS()
class BREACHFALL_API ABFWallClock : public AActor
{
	GENERATED_BODY()

public:
	ABFWallClock();

	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void Tick(float DeltaSeconds) override;

	/** Clockwise angles in degrees from 12 o'clock of the hour (X), minute (Y) and second (Z) hands. */
	static FVector HandAnglesFor(const FDateTime& Time);

	UPROPERTY(VisibleAnywhere, Category = "Clock") TObjectPtr<USceneComponent> Root;
	UPROPERTY(VisibleAnywhere, Category = "Clock") TObjectPtr<UStaticMeshComponent> Body;
	UPROPERTY(VisibleAnywhere, Category = "Clock") TObjectPtr<USceneComponent> HourPivot;
	UPROPERTY(VisibleAnywhere, Category = "Clock") TObjectPtr<USceneComponent> MinutePivot;
	UPROPERTY(VisibleAnywhere, Category = "Clock") TObjectPtr<USceneComponent> SecondPivot;
	UPROPERTY(VisibleAnywhere, Category = "Clock") TObjectPtr<UStaticMeshComponent> HourHand;
	UPROPERTY(VisibleAnywhere, Category = "Clock") TObjectPtr<UStaticMeshComponent> MinuteHand;
	UPROPERTY(VisibleAnywhere, Category = "Clock") TObjectPtr<UStaticMeshComponent> SecondHand;

	UPROPERTY(EditAnywhere, Category = "Clock") TObjectPtr<UStaticMesh> BodyMesh;
	UPROPERTY(EditAnywhere, Category = "Clock") TObjectPtr<UStaticMesh> HourMesh;
	UPROPERTY(EditAnywhere, Category = "Clock") TObjectPtr<UStaticMesh> MinuteMesh;
	UPROPERTY(EditAnywhere, Category = "Clock") TObjectPtr<UStaticMesh> SecondMesh;
	UPROPERTY(EditAnywhere, Category = "Clock") float MeshScale = 1.f;
	/** Centre of the dial in mesh space (the axis the hands turn about). */
	UPROPERTY(EditAnywhere, Category = "Clock") FVector DialCenter = FVector::ZeroVector;
	/** Angles (hour, minute, second) at which the model's hands were modelled, clockwise from 12. */
	UPROPERTY(EditAnywhere, Category = "Clock") FVector ModelHandAngles = FVector::ZeroVector;

private:
	void ApplyTime(const FDateTime& Time);
	int32 LastSecond = -1;
};
