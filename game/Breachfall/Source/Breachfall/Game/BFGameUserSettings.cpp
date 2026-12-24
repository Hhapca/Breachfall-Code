#include "Game/BFGameUserSettings.h"

#include "AudioDevice.h"
#include "Engine/Engine.h"

#define LOCTEXT_NAMESPACE "BFGameUserSettings"

UBFGameUserSettings* UBFGameUserSettings::Get()
{
	return GEngine ? Cast<UBFGameUserSettings>(GEngine->GetGameUserSettings()) : nullptr;
}

FText UBFGameUserSettings::GetGraphicsPresetName(int32 Preset)
{
	switch (Preset)
	{
	case 0: return LOCTEXT("Cinematic", "Cinematica");
	case 1: return LOCTEXT("Realistic", "Realistica");
	case 2: return LOCTEXT("Balanced", "Bilanciata");
	case 3: return LOCTEXT("Competitive", "Competitiva");
	default: return LOCTEXT("Custom", "Personalizzata");
	}
}

float UBFGameUserSettings::GetDrawnScale(int32 Preset, int32 ScreenHeight)
{
	const float Scales[NumGraphicsPresets] = { 100.f, 73.f, 67.f, 62.f };
	const float Scale = Scales[FMath::Clamp(Preset, 0, NumGraphicsPresets - 1)];
	// on a larger screen the same share would be many more points: the card would pay for them, the eye would hardly see them
	return Preset > 0 && ScreenHeight > 1080 ? FMath::Max(50.f, Scale * FMath::Sqrt(1080.f / ScreenHeight)) : Scale;
}

void UBFGameUserSettings::SetToDefaults()
{
	Super::SetToDefaults();
	MouseSensitivity = 1.f;
	FieldOfView = 82.f;
	MasterVolume = 0.8f;
	bHoldToCrouch = false;
	GraphicsPreset = 1;
	SetResolutionScaleValueEx(GetDrawnScale(GraphicsPreset, GetScreenResolution().Y));
	bPlayDefense = false;
	PlayMode = TEXT("Ranked");
	QuickGoal = 0;
	ArcadeKind = 0;
	TrainingRules.Reset();
	CustomRules.Reset();
	CustomSide = 2;
}

void UBFGameUserSettings::LoadSettings(bool bForceReload)
{
	Super::LoadSettings(bForceReload);
	KeepDrawnScale();
}

void UBFGameUserSettings::KeepDrawnScale()
{
	SetResolutionScaleValueEx(GetDrawnScale(GraphicsPreset, GetScreenResolution().Y));
}

void UBFGameUserSettings::ApplyGraphicsPreset(int32 Preset)
{
	GraphicsPreset = FMath::Clamp(Preset, 0, NumGraphicsPresets - 1);
	switch (GraphicsPreset)
	{
	case 0:
		SetOverallScalabilityLevel(4);
		break;
	case 1:
		SetOverallScalabilityLevel(3);
		break;
	case 2:
		SetOverallScalabilityLevel(2);
		break;
	default:
		// readable over pretty: keep global illumination (dark corners hide players) and textures,
		// drop the costly or blurring parts
		SetOverallScalabilityLevel(2);
		SetShadowQuality(1);
		SetPostProcessingQuality(0);
		SetVisualEffectQuality(1);
		SetFoliageQuality(1);
		SetReflectionQuality(1);
		SetViewDistanceQuality(3);
		break;
	}
	// the levels above would silently draw the whole screen, almost twice the points
	KeepDrawnScale();
	ApplySettings(false);
}

void UBFGameUserSettings::ApplyAudio() const
{
	if (GEngine)
	{
		if (FAudioDevice* Device = GEngine->GetMainAudioDeviceRaw())
		{
			Device->SetTransientPrimaryVolume(FMath::Clamp(MasterVolume, 0.f, 1.f));
		}
	}
}

#undef LOCTEXT_NAMESPACE
