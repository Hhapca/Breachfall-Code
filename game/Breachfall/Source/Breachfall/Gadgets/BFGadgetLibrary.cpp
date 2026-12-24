#include "Gadgets/BFGadgetLibrary.h"

#include "Testing/BFFilmSubsystem.h"

#include "Audio/BFSoundLibrary.h"
#include "Breachfall.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundBase.h"
#include "UObject/Package.h"

namespace
{
	USoundAttenuation* MakeAttenuation(const TCHAR* Name, float Near, float Falloff, float Occlusion)
	{
		USoundAttenuation* Attenuation = NewObject<USoundAttenuation>(GetTransientPackage(), Name);
		Attenuation->AddToRoot();
		FSoundAttenuationSettings& S = Attenuation->Attenuation;
		S.bAttenuate = true;
		S.bSpatialize = true;
		S.AttenuationShape = EAttenuationShape::Sphere;
		S.AttenuationShapeExtents = FVector(Near, 0.f, 0.f);
		S.FalloffDistance = Falloff;
		S.DistanceAlgorithm = EAttenuationDistanceModel::NaturalSound;
		S.dBAttenuationAtMax = -50.f;
		S.bEnableOcclusion = true;
		S.OcclusionTraceChannel = ECC_Visibility;
		S.OcclusionLowPassFilterFrequency = 1500.f;
		S.OcclusionVolumeAttenuation = Occlusion;
		S.OcclusionInterpolationTime = 0.1f;
		return Attenuation;
	}
}

const UBFGadgetLibrary* UBFGadgetLibrary::Get()
{
	static UBFGadgetLibrary* Cached = nullptr;
	static bool bTried = false;
	if (!Cached && !bTried)
	{
		bTried = true;
		const UBFGameSettings* Settings = GetDefault<UBFGameSettings>();
		if (Settings && !Settings->GadgetLibrary.IsNull())
		{
			Cached = Settings->GadgetLibrary.LoadSynchronous();
		}
		if (Cached)
		{
			Cached->AddToRoot(); // small models and sounds: kept for the whole session
		}
		else
		{
			UE_LOG(LogBreachfall, Warning, TEXT("Gadget library not found: drones, cameras and weapons have no models and no sounds"));
		}
	}
	return Cached;
}

USoundAttenuation* UBFGadgetLibrary::QuietAttenuation()
{
	static USoundAttenuation* Attenuation = MakeAttenuation(TEXT("BF_QuietAttenuation"), 60.f, 1200.f, 0.4f);
	return Attenuation;
}

USoundAttenuation* UBFGadgetLibrary::LoudAttenuation()
{
	static USoundAttenuation* Attenuation = MakeAttenuation(TEXT("BF_LoudAttenuation"), 300.f, 9000.f, 0.6f);
	return Attenuation;
}

void UBFGadgetLibrary::PlayQuietAt(const UObject* WorldContext, USoundBase* Sound, const FVector& Location, float Volume)
{
	if (Sound && WorldContext)
	{
		UBFFilmSubsystem::NoteSound(Sound, Location, Volume, 1.f, 1200.f);
		UGameplayStatics::PlaySoundAtLocation(WorldContext, Sound, Location, FRotator::ZeroRotator, Volume, FMath::FRandRange(0.96f, 1.04f), 0.f, QuietAttenuation());
	}
}

void UBFGadgetLibrary::PlayLoudAt(const UObject* WorldContext, USoundBase* Sound, const FVector& Location, float Volume, float Pitch)
{
	if (Sound && WorldContext)
	{
		UBFFilmSubsystem::NoteSound(Sound, Location, Volume, Pitch, 9000.f);
		UGameplayStatics::PlaySoundAtLocation(WorldContext, Sound, Location, FRotator::ZeroRotator, Volume, Pitch * FMath::FRandRange(0.97f, 1.03f), 0.f, LoudAttenuation());
	}
}

void UBFGadgetLibrary::Play2D(const UObject* WorldContext, USoundBase* Sound, float Volume, float Pitch)
{
	if (Sound && WorldContext)
	{
		UBFFilmSubsystem::NoteSound(Sound, FVector::ZeroVector, Volume, Pitch, 0.f);
		UGameplayStatics::PlaySound2D(WorldContext, Sound, Volume, Pitch, 0.f, nullptr, nullptr, true);
	}
}
