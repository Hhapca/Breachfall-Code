#pragma once

#include "CoreMinimal.h"
#include "UI/BFMissionView.h"
#include "Widgets/SCompoundWidget.h"

class APlayerController;

namespace BFStyle
{
	struct FPainter;
}

/**
 * What stays on screen during a mission, in the style of the menus.
 *   Top: the clock of the phase between the two teams, the compass under it.
 *   Bottom left: stance, health, breath. Bottom right: rifle, drones or cameras.
 *   Over the scene: the enemies identified, what the interaction key would do, the announcements.
 *   Through a drone or a camera: the frame of its screen, the reticle that identifies, the list of devices.
 * What it says comes from FBFMissionView; here it is only drawn. ABFHUD draws the crosshair. Hidden while a cinematic
 * camera or the pause menu is in front.
 */
class SBFHud : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SBFHud) { _Visibility = EVisibility::SelfHitTestInvisible; }
		SLATE_ARGUMENT(TWeakObjectPtr<APlayerController>, Owner)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	virtual void Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime) override;

	/** Compass bearing of a view: 0 to 359 degrees, 0 = north (the +X axis of the map), clockwise. */
	static int32 Bearing(float Yaw);

	/** Italian name of one of the eight main directions ("N", "NE"... "NO"), or empty between them. */
	static FText DirectionName(int32 Bearing);

private:
	/** An identified enemy, where it falls on the screen. */
	struct FMarkSpot
	{
		FVector2f Where = FVector2f::ZeroVector;
		FText Name;
		float Metres = 0.f;
		/** Seconds before it fades. */
		float Left = 0.f;
		bool bMachine = false;
		bool bInView = false;
	};

	/** A bomb of the site or the defuser, where it falls on the screen. */
	struct FObjectiveSpot
	{
		FVector2f Where = FVector2f::ZeroVector;
		FText Letter;
		FName Symbol;
		float Metres = 0.f;
		bool bDefuser = false;
		bool bHot = false;
		bool bInView = false;
	};

	TSharedRef<SWidget> MakePrompt();

	// ---- the parts (SBFHudParts.cpp) ----
	void PaintBar(const BFStyle::FPainter& P, const FVector2f& Size) const;
	void PaintVitals(const BFStyle::FPainter& P, const FVector2f& Size) const;
	void PaintLoadout(const BFStyle::FPainter& P, const FVector2f& Size) const;
	void PaintMarks(const BFStyle::FPainter& P, const FVector2f& Size) const;
	void PaintDevice(const BFStyle::FPainter& P, const FVector2f& Size) const;
	void PaintReticle(const BFStyle::FPainter& P, const FVector2f& Centre) const;
	void PaintStatic(const BFStyle::FPainter& P, const FVector2f& Size, float Strength) const;
	void PaintNews(const BFStyle::FPainter& P, const FVector2f& Size) const;
	// ---- the match (SBFHudMatch.cpp) ----
	void PaintFeed(const BFStyle::FPainter& P, const FVector2f& Size) const;
	void PaintObjective(const BFStyle::FPainter& P, const FVector2f& Size) const;
	void PaintWork(const BFStyle::FPainter& P, const FVector2f& Size) const;
	void PaintScoreboard(const BFStyle::FPainter& P, const FVector2f& Size) const;
	void PaintRoundOver(const BFStyle::FPainter& P, const FVector2f& Size) const;
	void PaintEnded(const BFStyle::FPainter& P, const FVector2f& Size) const;
	// ---- the comrades (SBFHudComms.cpp) ----
	void PaintPings(const BFStyle::FPainter& P, const FVector2f& Size) const;
	void PaintCalls(const BFStyle::FPainter& P, const FVector2f& Size) const;
	void PaintWheel(const BFStyle::FPainter& P, const FVector2f& Size) const;
	void PaintReplay(const BFStyle::FPainter& P, const FVector2f& Size) const;
	/** The rounds of the match as a row of marks centred on Middle. */
	void PaintRounds(const BFStyle::FPainter& P, float Middle, float Y) const;

	const class ABFPlayerController* GetPlayer() const;

	TWeakObjectPtr<APlayerController> Owner;
	FBFMissionView View;
	/** A comrade on the floor, where they fall on the screen. */
	struct FMateSpot
	{
		FVector2f Where = FVector2f::ZeroVector;
		FText Name;
		float Metres = 0.f;
		float Blood = 0.f;
		bool bHelped = false;
		bool bInView = false;
	};

	/** A place a comrade has pointed out, where it falls on the screen. */
	struct FPingSpot
	{
		FVector2f Where = FVector2f::ZeroVector;
		FName By;
		uint8 Phrase = 255;
		float Metres = 0.f;
		float Age = 0.f;
		bool bInView = false;
	};

	TArray<FMarkSpot> Spots;
	TArray<FPingSpot> PingSpots;
	TArray<FObjectiveSpot> ObjectiveSpots;
	TArray<FMateSpot> MateSpots;
	TArray<float> SpotBearings;
	TArray<float> PingBearings;
	float ViewYaw = 0.f;

	/** Runs on while the widget is on screen: pulses and flickers. */
	float Time = 0.f;
	/** Shown while the breath is not full; fades out after it is. */
	float Breath = 0.f;
	/** The health bar, a little behind the truth: the lost part stays red for a moment. */
	float HealthShown = 100.f;
	const ABFCharacter* HealthOf = nullptr;

	TSharedPtr<SWidget> Prompt;
	FText PromptText;
	FText PromptKey;
};
