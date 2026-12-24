#include "World/BFAmbience.h"

#include "Audio/BFSoundLibrary.h"
#include "Components/AudioComponent.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"

ABFAmbience::ABFAmbience()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickInterval = 0.05f;

	Audio = CreateDefaultSubobject<UAudioComponent>(TEXT("Audio"));
	RootComponent = Audio;
	Audio->bAutoActivate = false;
	Audio->bAllowSpatialization = false; // a bed of sound all around the player
	Audio->bIsUISound = false;
}

void ABFAmbience::BeginPlay()
{
	Super::BeginPlay();

	if (GetNetMode() == NM_DedicatedServer)
	{
		SetActorTickEnabled(false);
		return;
	}
	USoundBase* ToPlay = Sound;
	if (!ToPlay)
	{
		if (const UBFSoundLibrary* Library = UBFSoundLibrary::Get())
		{
			ToPlay = Library->AmbienceOutdoor;
		}
	}
	if (ToPlay)
	{
		Audio->SetSound(ToPlay);
		Audio->SetLowPassFilterEnabled(true);
		Audio->SetLowPassFilterFrequency(20000.f);
		Audio->FadeIn(3.f, OutdoorVolume);
	}
}

bool ABFAmbience::IsInterior(const FVector& Location) const
{
	return Interiors.ContainsByPredicate([&Location](const FBFVolume& Volume) { return Volume.Contains(Location); });
}

void ABFAmbience::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	const APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0);
	if (!PC || !Audio->IsPlaying())
	{
		return;
	}
	FVector Location, Front, Right;
	PC->GetAudioListenerPosition(Location, Front, Right);

	IndoorBlend = FMath::FInterpTo(IndoorBlend, IsInterior(Location) ? 1.f : 0.f, DeltaSeconds, 2.5f);
	Audio->SetVolumeMultiplier(FMath::Lerp(OutdoorVolume, IndoorVolume, IndoorBlend));
	// cut-off falls exponentially, as perceived pitch does
	Audio->SetLowPassFilterFrequency(FMath::Exp(FMath::Lerp(FMath::Loge(20000.f), FMath::Loge(FMath::Max(IndoorLowPassHz, 100.f)), IndoorBlend)));
}
