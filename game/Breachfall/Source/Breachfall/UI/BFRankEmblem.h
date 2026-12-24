#pragma once

#include "CoreMinimal.h"

class SWidget;

namespace BFStyle
{
	struct FPainter;
}

/**
 * The emblems of the ranked ranks. Each rank is named after a strength of the wind, and its emblem is the sign the
 * weather maps use for it: a small station circle with a staff, and on the staff half barbs, barbs and pennants that
 * add up to the speed of the wind. BAVA (calm) is the double circle, URAGANO two pennants. In a hexagon.
 */
namespace BFRankEmblem
{
	/** The colour of a rank: steel at the bottom, azure in the middle, ice white at the top. */
	FLinearColor TierColor(int32 Tier);
	/** Draws the emblem of a rank centred on X, Y. */
	void Paint(const BFStyle::FPainter& P, int32 Tier, float X, float Y, float Size, float Opacity = 1.f);
	/** The emblem as a widget of a fixed size; Tier is read every frame. */
	TSharedRef<SWidget> Make(TAttribute<int32> Tier, float Size);
}
