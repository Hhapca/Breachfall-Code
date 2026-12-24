#pragma once

#include "CoreMinimal.h"
#include "BFTypes.generated.h"

/** Axis-aligned rectangle on the ground plane (centimetres). Plain struct so level scripts can fill it. */
USTRUCT(BlueprintType)
struct FBFRect
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rect") FVector2D Min = FVector2D::ZeroVector;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rect") FVector2D Max = FVector2D::ZeroVector;

	bool Contains(const FVector2D& P) const { return P.X >= Min.X && P.X <= Max.X && P.Y >= Min.Y && P.Y <= Max.Y; }
	double Area() const { return FMath::Max(0.0, Max.X - Min.X) * FMath::Max(0.0, Max.Y - Min.Y); }
};

/** Axis-aligned box in world space (centimetres). */
USTRUCT(BlueprintType)
struct FBFVolume
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Volume") FVector Min = FVector::ZeroVector;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Volume") FVector Max = FVector::ZeroVector;

	bool Contains(const FVector& P) const
	{
		return P.X >= Min.X && P.X <= Max.X && P.Y >= Min.Y && P.Y <= Max.Y && P.Z >= Min.Z && P.Z <= Max.Z;
	}
};
