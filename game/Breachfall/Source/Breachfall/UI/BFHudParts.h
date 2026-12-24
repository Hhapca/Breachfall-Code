#pragma once

#include "CoreMinimal.h"
#include "UI/BFStyle.h"

/** Colours and small drawings shared by the parts of the mission display (SBFHudParts.cpp, SBFHudMatch.cpp). */
namespace BFHudParts
{
	FLinearColor Board(float Alpha = 0.78f);
	FLinearColor Edge();
	FLinearColor Soft();
	/** Enemies' names and badges: the red of danger, lighter, so that it reads as text. */
	FLinearColor Enemy();

	/** 0 to 1 and back, once every Seconds. */
	float Pulse(float Time, float Seconds);

	/** Comes in over In seconds, stays, and goes away in the last Out seconds of Whole. */
	float Envelope(float Age, float Whole, float In, float Out);

	/** Keys (or the mouse) and what they do. */
	struct FHint
	{
		TArray<FText> Keys;
		FText Action;
		/** The left button of the mouse instead of a key. */
		bool bMouse = false;
	};

	/** A centred row of hints. */
	void Hints(const BFStyle::FPainter& P, TConstArrayView<FHint> Row, float Middle, float Y);

	/** An operator's badge: the ring and the needle turned to their wind. */
	void Badge(const BFStyle::FPainter& P, FName Callsign, float X, float Y, float Size, const FLinearColor& Color);
}
