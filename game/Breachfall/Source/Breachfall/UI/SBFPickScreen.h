#pragma once

#include "CoreMinimal.h"
#include "Widgets/SLeafWidget.h"

class ABFMatchState;
class ABFPlayerController;
class ABFPlayerState;

namespace BFStyle
{
	struct FPainter;
}

/**
 * The choices before a round, over the house seen from above: the operator (two of the side, one per member of the
 * team), and for the defence the site (two rooms side by side, the plan lights them up), for the attack the way in and
 * who carries the defuser. A timer; the team on the left, ready or still choosing. Mouse or keys:
 *   left / right: operator    1 2 3: main weapon    up / down: site or way in    space: "I carry the defuser"    enter: ready.
 * Before the first round of a match with bans the same screen holds the vote of the team's ban: the operators of the side
 * the team will face first, and "no ban". left / right: the vote    delete: no ban    enter: confirm.
 * Everything is drawn in one pass, like the mission display; the zones that can be clicked are remembered while drawing.
 */
class SBFPickScreen : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SBFPickScreen) {}
		SLATE_ARGUMENT(TWeakObjectPtr<ABFPlayerController>, Owner)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D::ZeroVector; }
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;
	virtual bool SupportsKeyboardFocus() const override { return true; }
	virtual FReply OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent) override;
	virtual FReply OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FReply OnMouseMove(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual void OnMouseLeave(const FPointerEvent& MouseEvent) override { Hovered = INDEX_NONE; }

	/** The plan of the villa: the four rooms of the sites (world rectangles, cm: min X, min Y, max X, max Y). */
	static TArray<TPair<FName, FBox2D>> GetRooms();
	/** The plan of a map with its own description: a storey at a time. */
	void PaintStorey(const BFStyle::FPainter& P, const FBox2f& Area, const class ABFMapInfo& Map) const;
	/** Where the three ways in start (world, cm). */
	static TArray<FVector2D> GetEntryPoints();

private:
	enum class EAction : uint8 { Operator, Weapon, Site, Entry, Carry, Ready, Ban };

	struct FZone
	{
		FBox2f Area;
		EAction Action = EAction::Ready;
		int32 Index = 0;
	};

	void Do(EAction Action, int32 Index);
	void Step(EAction Action, int32 Delta);
	void PaintPlan(const BFStyle::FPainter& P, const FBox2f& Area) const;
	/** The main weapons of the operator, under the cards: one to choose, with what it is good at, and the pistol. */
	void PaintWeapons(const BFStyle::FPainter& P, const FBox2f& Area, const ABFPlayerState* Me) const;
	/** The ban phase, in place of the choices. */
	int32 PaintBans(const BFStyle::FPainter& P, const FVector2f& Size, const ABFMatchState* Match, const ABFPlayerState* Me) const;
	/** A zone that can be clicked; true if it is the one under the mouse. */
	bool AddZone(float X, float Y, float W, float H, EAction Action, int32 Index) const;

	TWeakObjectPtr<ABFPlayerController> Owner;
	mutable TArray<FZone> Zones;
	int32 Hovered = INDEX_NONE;
	double Opened = 0.0;
};
