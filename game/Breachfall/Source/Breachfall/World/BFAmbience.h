#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "World/BFTypes.h"
#include "BFAmbience.generated.h"

class UAudioComponent;
class USoundBase;

/**
 * Outdoor background sound (birds, wind, distant life). When the listener walks inside one of the
 * Interiors boxes the sound gets quieter and muffled (low-pass filter), as walls and windows do.
 */
UCLASS()
class BREACHFALL_API ABFAmbience : public AActor
{
	GENERATED_BODY()

public:
	ABFAmbience();

	virtual void Tick(float DeltaSeconds) override;

	bool IsInterior(const FVector& Location) const;

	UPROPERTY(VisibleAnywhere, Category = "Ambience") TObjectPtr<UAudioComponent> Audio;
	/** Looping sound; when empty the sound library's outdoor ambience is used. */
	UPROPERTY(EditAnywhere, Category = "Ambience") TObjectPtr<USoundBase> Sound;
	UPROPERTY(EditAnywhere, Category = "Ambience") TArray<FBFVolume> Interiors;
	UPROPERTY(EditAnywhere, Category = "Ambience") float OutdoorVolume = 0.6f;
	UPROPERTY(EditAnywhere, Category = "Ambience") float IndoorVolume = 0.2f;
	UPROPERTY(EditAnywhere, Category = "Ambience") float IndoorLowPassHz = 1000.f;

protected:
	virtual void BeginPlay() override;

private:
	float IndoorBlend = 0.f;
};
