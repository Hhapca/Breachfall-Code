#pragma once

#include "CoreMinimal.h"
#include "GameFramework/HUD.h"
#include "BFHUD.generated.h"

class ABFCharacter;

/**
 * The crosshair, drawn on the canvas: as wide as the cone the bullets go in, it gives way to the sight of the rifle
 * when aiming. A marker shows the hits, red when the target is out. Hidden while a cinematic camera or the pause menu
 * is in front. The rest of the mission display is SBFHud.
 */
UCLASS()
class BREACHFALL_API ABFHUD : public AHUD
{
	GENERATED_BODY()

public:
	virtual void DrawHUD() override;

private:
	void DrawCrosshair(const ABFCharacter* Operator, float Scale);
	void DrawHitMarker(const ABFCharacter* Operator, float Scale);
	/** An arc around the crosshair on the side a wound came from. */
	void DrawWoundSide(const ABFCharacter* Operator, float Scale);
	void DrawOutlinedRect(const FLinearColor& Color, float X, float Y, float W, float H, float Outline);

	float Spread = 7.f;
};
