#include "UI/BFRankEmblem.h"

#include "UI/BFStyle.h"

using namespace BFStyle;

FLinearColor BFRankEmblem::TierColor(int32 Tier)
{
	switch (FMath::Clamp(Tier, 0, 7))
	{
	case 0:
	case 1: return Hex(0x8C99A5);
	case 2:
	case 3: return Hex(0xC4D1DC);
	case 4:
	case 5: return Accent();
	case 6: return Hex(0x8EE6FF);
	default: return Hex(0xF4FAFF);
	}
}

void BFRankEmblem::Paint(const FPainter& P, int32 Tier, float X, float Y, float Size, float Opacity)
{
	const FPainter Q = P.Faded(Opacity);
	const FLinearColor Color = TierColor(Tier);
	const float R = 0.5f * Size;
	const float Thick = FMath::Max(1.5f, Size / 26.f);

	// the hexagon, a point at the top
	TArray<FVector2f> Ring;
	for (int32 Corner = 0; Corner <= 6; ++Corner)
	{
		const float Angle = FMath::DegreesToRadians(-90.f + 60.f * (Corner % 6));
		Ring.Add(FVector2f(X + R * FMath::Cos(Angle), Y + R * FMath::Sin(Angle)));
	}
	TArray<FVector2f> Fill = Ring;
	Fill.Pop();
	Q.Shape(Fill, Hex(0x0B1117, 0.92f), 0);
	Q.Line(Ring, Color.CopyWithNewOpacity(0.75f), Thick * 0.8f, 1);
	// a second, thinner hexagon inside for the upper ranks
	if (Tier >= 4)
	{
		TArray<FVector2f> Inner;
		for (const FVector2f& Point : Ring)
		{
			Inner.Add(FVector2f(X, Y) + (Point - FVector2f(X, Y)) * 0.86f);
		}
		Q.Line(Inner, Color.CopyWithNewOpacity(0.35f), FMath::Max(1.f, Thick * 0.5f), 1);
	}

	// the station
	const FVector2f Station(X - 0.2f * Size, Y + 0.2f * Size);
	const float Circle = 0.075f * Size;
	Q.Arc(Station.X, Station.Y, Circle, 0.f, 360.f, Color, Thick, 2);
	if (Tier <= 0)
	{
		// calm: a circle around the circle
		Q.Arc(Station.X + 0.2f * Size, Station.Y - 0.2f * Size, 0.25f * Size, 0.f, 360.f, Color, Thick, 2);
		Q.Arc(Station.X + 0.2f * Size, Station.Y - 0.2f * Size, 0.13f * Size, 0.f, 360.f, Color, Thick, 2);
		return;
	}

	// the staff, up and to the right, out of the circle
	const FVector2f Along = FVector2f(0.5f, -0.8660254f);
	const FVector2f Start = Station + Along * Circle;
	const float Length = 0.6f * Size;
	const FVector2f End = Station + Along * (Circle + Length);
	Q.Line({ Start, End }, Color, Thick, 2);

	// barbs to the right of the staff, from its end inwards
	const FVector2f Side = FVector2f(0.9659258f, 0.2588190f); // 75 degrees clockwise from the staff
	const float Full = 0.3f * Size;
	const float Step = 0.11f * Size;
	enum class EMark : uint8 { Half, Full, Pennant };
	TArray<EMark> Marks;
	switch (FMath::Clamp(Tier, 1, 7))
	{
	case 1: Marks = { EMark::Half }; break;
	case 2: Marks = { EMark::Full }; break;
	case 3: Marks = { EMark::Full, EMark::Half }; break;
	case 4: Marks = { EMark::Full, EMark::Full }; break;
	case 5: Marks = { EMark::Pennant }; break;
	case 6: Marks = { EMark::Pennant, EMark::Full }; break;
	default: Marks = { EMark::Pennant, EMark::Pennant }; break;
	}
	float From = 0.f;
	for (int32 Index = 0; Index < Marks.Num(); ++Index)
	{
		// a lone half barb sits one step in from the end, as on the maps
		const float At = Marks.Num() == 1 && Marks[0] == EMark::Half ? Step : From;
		const FVector2f Root = End - Along * At;
		if (Marks[Index] == EMark::Pennant)
		{
			const FVector2f Base = Root - Along * Step;
			const FVector2f Tip = Root + Side * Full - Along * (0.35f * Step);
			Q.Shape({ Root, Tip, Base }, Color, 2);
			From = At + Step * 1.35f;
		}
		else
		{
			const float Long = Marks[Index] == EMark::Full ? Full : 0.55f * Full;
			Q.Line({ Root, Root + Side * Long }, Color, Thick, 2);
			From = At + Step;
		}
	}
}

TSharedRef<SWidget> BFRankEmblem::Make(TAttribute<int32> Tier, float Size)
{
	return SNew(SBFPainted)
		.Size(FVector2D(Size, Size))
		.Paint(SBFPainted::FPaint([Tier, Size](const FPainter& P, const FVector2f& Area)
		{
			Paint(P, Tier.Get(), 0.5f * Area.X, 0.5f * Area.Y, Size * 0.96f);
		}));
}
