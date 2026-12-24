#include "Audio/BFSoundLibrary.h"

#include "Testing/BFFilmSubsystem.h"

#include "Breachfall.h"
#include "Gadgets/BFGadgetLibrary.h"
#include "Kismet/GameplayStatics.h"
#include "PhysicalMaterials/PhysicalMaterial.h"
#include "PhysicsEngine/PhysicsSettings.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundBase.h"
#include "UObject/Package.h"

const UBFSoundLibrary* UBFSoundLibrary::Get()
{
	static UBFSoundLibrary* Cached = nullptr;
	static bool bTried = false;
	if (!Cached && !bTried)
	{
		bTried = true;
		const UBFGameSettings* Settings = GetDefault<UBFGameSettings>();
		if (Settings && !Settings->SoundLibrary.IsNull())
		{
			Cached = Settings->SoundLibrary.LoadSynchronous();
		}
		if (Cached)
		{
			Cached->AddToRoot(); // tiny asset: keep it (and the sounds it references) for the whole session
		}
		else
		{
			UE_LOG(LogBreachfall, Warning, TEXT("Sound library not found (%s): the game runs without sounds"),
				Settings ? *Settings->SoundLibrary.ToString() : TEXT("no settings"));
		}
	}
	return Cached;
}

USoundBase* UBFSoundLibrary::Pick(const TArray<TObjectPtr<USoundBase>>& List)
{
	return List.Num() > 0 ? List[FMath::RandRange(0, List.Num() - 1)].Get() : nullptr;
}

FName UBFSoundLibrary::SurfaceNameOf(const UPhysicalMaterial* Material)
{
	const EPhysicalSurface Type = UPhysicalMaterial::DetermineSurfaceType(Material);
	for (const FPhysicalSurfaceName& Entry : UPhysicsSettings::Get()->PhysicalSurfaces)
	{
		if (Entry.Type == Type)
		{
			return Entry.Name;
		}
	}
	return FName(TEXT("Default"));
}

const FBFSurfaceSounds* UBFSoundLibrary::FindSurfaceByName(FName Surface) const
{
	for (const FBFSurfaceSounds& Entry : Surfaces)
	{
		if (Entry.Surface == Surface)
		{
			return &Entry;
		}
	}
	return Surfaces.Num() > 0 ? &Surfaces[0] : nullptr;
}

const FBFSurfaceSounds* UBFSoundLibrary::FindSurface(const UPhysicalMaterial* Material) const
{
	return FindSurfaceByName(SurfaceNameOf(Material));
}

USoundAttenuation* UBFSoundLibrary::WorldAttenuation()
{
	static USoundAttenuation* Attenuation = nullptr;
	if (!Attenuation)
	{
		Attenuation = NewObject<USoundAttenuation>(GetTransientPackage(), TEXT("BF_WorldAttenuation"));
		Attenuation->AddToRoot();
		FSoundAttenuationSettings& S = Attenuation->Attenuation;
		S.bAttenuate = true;
		S.bSpatialize = true;
		S.AttenuationShape = EAttenuationShape::Sphere;
		S.AttenuationShapeExtents = FVector(120.f, 0.f, 0.f); // full volume within 1.2 m
		S.FalloffDistance = 2500.f;
		S.DistanceAlgorithm = EAttenuationDistanceModel::NaturalSound;
		S.dBAttenuationAtMax = -48.f;
		// muffle sounds heard through walls, as in a real house
		S.bEnableOcclusion = true;
		S.OcclusionTraceChannel = ECC_Visibility;
		S.OcclusionLowPassFilterFrequency = 1400.f;
		S.OcclusionVolumeAttenuation = 0.45f;
		S.OcclusionInterpolationTime = 0.08f;
	}
	return Attenuation;
}

void UBFSoundLibrary::PlayAt(const UObject* WorldContext, USoundBase* Sound, const FVector& Location, float Volume, float Pitch, bool b2D)
{
	if (!Sound || !WorldContext)
	{
		return;
	}
	UBFFilmSubsystem::NoteSound(Sound, Location, Volume, Pitch, b2D ? 0.f : 2500.f);
	if (b2D)
	{
		UGameplayStatics::PlaySound2D(WorldContext, Sound, Volume, Pitch, 0.f, nullptr, nullptr, false);
	}
	else
	{
		UGameplayStatics::PlaySoundAtLocation(WorldContext, Sound, Location, FRotator::ZeroRotator, Volume, Pitch, 0.f, WorldAttenuation());
	}
}
