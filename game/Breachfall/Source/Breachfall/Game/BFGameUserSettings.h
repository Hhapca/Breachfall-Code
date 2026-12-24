#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameUserSettings.h"
#include "BFGameUserSettings.generated.h"

/**
 * Player options saved in Saved/Config/<Platform>/GameUserSettings.ini: mouse, field of view, volume,
 * crouch mode and a graphics preset that answers "how realistic should it look":
 *   0 Cinematica  - everything at maximum (screenshots, strong GPUs)
 *   1 Realistica  - Epic quality, the intended look (default)
 *   2 Bilanciata  - High quality, about a third faster
 *   3 Competitiva - clean, sharp image: no post effects, lighter shadows, fewer effects, highest fps
 */
UCLASS(config = GameUserSettings, configdonotcheckdefaults)
class BREACHFALL_API UBFGameUserSettings : public UGameUserSettings
{
	GENERATED_BODY()

public:
	static constexpr int32 NumGraphicsPresets = 4;

	/** The engine's settings object, or null when the project does not use this class. */
	static UBFGameUserSettings* Get();

	static FText GetGraphicsPresetName(int32 Preset);
	/** Percentage of the screen's lines really drawn (the rest is rebuilt from the frames before), for a screen that high. */
	static float GetDrawnScale(int32 Preset, int32 ScreenHeight);

	virtual void SetToDefaults() override;
	/** The share of the screen always is the one of the preset: settings saved by an older version may carry a heavier one. */
	virtual void LoadSettings(bool bForceReload = false) override;
	void KeepDrawnScale();

	/** Sets the scalability groups of a preset and applies them. */
	void ApplyGraphicsPreset(int32 Preset);

	/** Pushes the master volume to the audio device. */
	void ApplyAudio() const;

	UPROPERTY(config) float MouseSensitivity = 1.f;
	UPROPERTY(config) float FieldOfView = 82.f;
	UPROPERTY(config) float MasterVolume = 0.8f;
	UPROPERTY(config) bool bHoldToCrouch = false;
	UPROPERTY(config) int32 GraphicsPreset = 1;

	/** The side chosen last in the lobby. */
	UPROPERTY(config) bool bPlayDefense = false;
	/** The kind of match chosen last in the lobby, by its name in EBFMode ("Ranked", "Training"). */
	UPROPERTY(config) FString PlayMode = TEXT("Ranked");
	/** The map chosen last, by its file name. */
	UPROPERTY(config) FString PlayMap = TEXT("L_Rifugio");
	/** Quick match: 0 an objective by turns, otherwise 1 + the objective (bomb, area, hostage). */
	UPROPERTY(config) int32 QuickGoal = 0;
	/** Arcade: 0 team deathmatch, 1 one against one, 2 three against three. */
	UPROPERTY(config) int32 ArcadeKind = 0;
	/** The rules chosen for the training and the custom match, as options of the map ("Mode=Custom?Goal=Area?Team=3"). */
	UPROPERTY(config) FString TrainingRules;
	UPROPERTY(config) FString CustomRules;
	/** Custom match: the side of the first round, 0 attack, 1 defence, 2 drawn. */
	UPROPERTY(config) int32 CustomSide = 2;
};
