// The parts of the mission display about the comrades: the places they point out, what they say, the wheel of the ready
// phrases, and the replay of how the player's operator went down.

#include "Comms/BFCommsTool.h"
#include "Comms/BFPhrases.h"
#include "Game/BFMatchState.h"
#include "Player/BFPlayerController.h"
#include "UI/BFHudParts.h"
#include "UI/BFStyle.h"
#include "UI/SBFHud.h"

#define LOCTEXT_NAMESPACE "SBFHudComms"

using namespace BFStyle;
using namespace BFHudParts;

void SBFHud::PaintPings(const FPainter& P, const FVector2f& Size) const
{
	for (const FPingSpot& Spot : PingSpots)
	{
		if (!Spot.bInView)
		{
			continue;
		}
		const float Shown = Envelope(Spot.Age, ABFMatchState::PingSeconds, 0.12f, 1.f);
		const FPainter Q = P.Faded(Shown);
		const float X = FMath::RoundToFloat(Spot.Where.X);
		const float Y = FMath::RoundToFloat(Spot.Where.Y);
		const TArray<FBFPhrase>& Phrases = BFPhrases::Wheel();
		const FBFPhrase* Phrase = Phrases.IsValidIndex(Spot.Phrase) ? &Phrases[Spot.Phrase] : nullptr;
		// a diamond on the place, with the symbol of what was said about it
		const float Half = Phrase ? 17.f : 9.f;
		auto Diamond = [&](float Reach, const FLinearColor& Color, int32 Above)
		{
			Q.Shape({ FVector2f(X, Y), FVector2f(X, Y - Reach), FVector2f(X + Reach, Y), FVector2f(X, Y + Reach), FVector2f(X - Reach, Y), FVector2f(X, Y - Reach) }, Color, Above);
		};
		Diamond(Half + 2.f, FLinearColor(0.f, 0.f, 0.f, 0.55f), 0);
		Diamond(Half, Phrase ? Hex(0x0E2A3B, 0.92f) : Accent(), 1);
		if (Phrase)
		{
			Q.Line({ FVector2f(X, Y - Half), FVector2f(X + Half, Y), FVector2f(X, Y + Half), FVector2f(X - Half, Y), FVector2f(X, Y - Half) }, Accent(), 1.5f, 2);
			Q.Symbol(Phrase->Symbol, X, Y, 16.f, Ink(), 0.f, false, 3);
		}
		// the moment it appears, a ring closes on it
		if (Spot.Age < 0.35f)
		{
			Q.Arc(X, Y, Half + 40.f * (1.f - Spot.Age / 0.35f), 0.f, 360.f, Accent(), 2.f);
		}
		const FSlateFontInfo Face = Caption(10, 110);
		const FText Name = FText::FromName(Spot.By);
		const FText Distance = FText::Format(INVTEXT("{0} m"), FMath::RoundToInt32(Spot.Metres));
		const float Wide = FPainter::Measure(Name, Face).X;
		const float Whole = Wide + 8.f + FPainter::Measure(Distance, Face).X;
		Q.Text(Name, Face, X - 0.5f * Whole, Y + Half + 6.f, Accent());
		Q.Text(Distance, Face, X - 0.5f * Whole + Wide + 8.f, Y + Half + 6.f, Ink());
	}
}

void SBFHud::PaintCalls(const FPainter& P, const FVector2f& Size) const
{
	constexpr float Height = 32.f;
	constexpr int32 Most = 4;
	const TArray<FBFPhrase>& Phrases = BFPhrases::Wheel();
	float Y = Size.Y - Height;
	int32 Shown = 0;
	for (int32 Index = View.Calls.Num() - 1; Index >= 0 && Shown < Most; --Index)
	{
		const FBFCall& Call = View.Calls[Index];
		if (!Phrases.IsValidIndex(Call.Phrase))
		{
			continue;
		}
		const FBFPhrase& Phrase = Phrases[Call.Phrase];
		const float Age = static_cast<float>(View.Now - Call.Time);
		const FPainter Q = P.Faded(Envelope(Age, ABFMatchState::CallSeconds, 0.14f, 0.7f));
		const FText Name = FText::FromName(Call.By);
		const float NameWide = FPainter::Measure(Name, Caption(11, 130)).X;
		const float Wide = 48.f + NameWide + 10.f + FPainter::Measure(Phrase.Text, Strong(13)).X + 14.f;
		const float X = -18.f * (1.f - FMath::SmoothStep(0.f, 0.14f, Age));
		Q.Cut(X, Y, Wide, Height, 8.f, Board(0.82f), Edge());
		Q.Box(X, Y, 3.f, Height, Accent(), 2);
		Q.Symbol(Phrase.Symbol, X + 24.f, Y + 0.5f * Height, 18.f, Accent());
		Q.Text(Name, Caption(11, 130), X + 44.f, Y + 7.f, Soft());
		Q.Text(Phrase.Text, Strong(13), X + 54.f + NameWide, Y + 6.f, Ink());
		Y -= Height + 6.f;
		++Shown;
	}
}

void SBFHud::PaintWheel(const FPainter& P, const FVector2f& Size) const
{
	const ABFPlayerController* Player = GetPlayer();
	const UBFCommsTool* Tool = Player ? Player->GetCommsTool() : nullptr;
	if (!Tool || !Tool->IsWheelOpen())
	{
		return;
	}
	constexpr float Inner = 74.f;
	constexpr float Outer = 262.f;
	constexpr float Middle = 0.5f * (Inner + Outer) + 8.f;
	constexpr float Sector = 360.f / BFPhrases::PerPage;
	const FVector2f Centre = 0.5f * Size;
	const int32 Chosen = Tool->GetPlace();
	auto Out = [&Centre](float Degrees, float Radius)
	{
		const float Angle = FMath::DegreesToRadians(Degrees);
		return Centre + Radius * FVector2f(FMath::Sin(Angle), -FMath::Cos(Angle));
	};
	P.Box(0.f, 0.f, Size.X, Size.Y, Hex(0x05080B, 0.34f));
	for (int32 Place = 0; Place < BFPhrases::PerPage; ++Place)
	{
		const int32 Index = BFPhrases::At(Tool->GetPage(), Place);
		const bool bChosen = Place == Chosen && Index != INDEX_NONE;
		// a slice between two circles, in thin pieces; a small gap from the next one
		constexpr int32 Pieces = 10;
		const float From = (Place - 0.5f) * Sector + 0.9f;
		const float Each = (Sector - 1.8f) / Pieces;
		const FLinearColor Fill = bChosen ? Hex(0x14506F, 0.95f) : Board(Index == INDEX_NONE ? 0.45f : 0.84f);
		for (int32 Piece = 0; Piece < Pieces; ++Piece)
		{
			const float A = From + Piece * Each;
			P.Shape({ Out(A, Inner), Out(A, Outer), Out(A + Each, Outer), Out(A + Each, Inner) }, Fill, 1);
		}
		P.Arc(Centre.X, Centre.Y, Outer, From, Sector - 1.8f, bChosen ? Accent() : Edge(), bChosen ? 3.f : 1.f, 2);
		if (Index == INDEX_NONE)
		{
			continue;
		}
		const FBFPhrase& Phrase = BFPhrases::Wheel()[Index];
		const FVector2f Where = Out(Place * Sector, Middle);
		P.Symbol(Phrase.Symbol, Where.X, Where.Y - 14.f, 26.f, bChosen ? Ink() : Accent(), 0.f, false, 3);
		// two short lines rather than a long one that leaves the slice
		FString First = Phrase.Text.ToString();
		FString Second;
		if (FPainter::Measure(Phrase.Text, Strong(12)).X > 104.f)
		{
			int32 Cut = INDEX_NONE;
			for (int32 Letter = 0; Letter < First.Len(); ++Letter)
			{
				if (First[Letter] == TEXT(' ') && (Cut == INDEX_NONE || FMath::Abs(Letter - First.Len() / 2) < FMath::Abs(Cut - First.Len() / 2)))
				{
					Cut = Letter;
				}
			}
			if (Cut != INDEX_NONE)
			{
				Second = First.Mid(Cut + 1);
				First = First.Left(Cut);
			}
		}
		const FLinearColor Tint = bChosen ? Ink() : Soft();
		P.Text(FText::FromString(First), Strong(12), Where.X, Where.Y + 4.f, Tint, 0.5f, 4);
		if (!Second.IsEmpty())
		{
			P.Text(FText::FromString(Second), Strong(12), Where.X, Where.Y + 20.f, Tint, 0.5f, 4);
		}
	}
	// the middle: where the hand is, and the page
	P.Arc(Centre.X, Centre.Y, Inner - 8.f, 0.f, 360.f, Edge(), 1.f, 2);
	const FVector2f Hand = Centre + FVector2f(Tool->GetPointer()) * (Inner - 16.f);
	P.Shape({ Hand + FVector2f(0.f, -6.f), Hand + FVector2f(6.f, 0.f), Hand + FVector2f(0.f, 6.f), Hand + FVector2f(-6.f, 0.f) }, Accent(), 4);
	const int32 Pages = BFPhrases::Pages();
	for (int32 Page = 0; Page < Pages && Pages > 1; ++Page)
	{
		P.Box(Centre.X - 0.5f * (Pages * 22.f - 4.f) + Page * 22.f, Centre.Y + 40.f, 18.f, 4.f, Page == Tool->GetPage() ? Accent() : Hex(0xCFE6F7, 0.25f), 3);
	}
	TArray<FHint> Row;
	Row.Add({ { INVTEXT("T") }, LOCTEXT("LetGo", "LASCIA PER PARLARE") });
	if (Pages > 1)
	{
		Row.Add({ { LOCTEXT("KeyWheel", "ROTELLA") }, LOCTEXT("OtherPhrases", "ALTRE FRASI") });
	}
	Hints(P, Row, Centre.X, Centre.Y + Outer + 22.f);
}

void SBFHud::PaintReplay(const FPainter& P, const FVector2f& Size) const
{
	const float Middle = 0.5f * Size.X;
	// the bars of something recorded
	constexpr float Bar = 64.f;
	P.Box(0.f, Size.Y - Bar, Size.X, Bar, Hex(0x05080B, 0.94f));
	P.Box(0.f, Size.Y - Bar, Size.X, 2.f, Hex(0xCFE6F7, 0.16f), 1);
	P.Box(0.f, Size.Y - Bar, Size.X * View.ReplayAlpha, 2.f, Alert(), 2);
	P.Text(LOCTEXT("ReplayTitle", "REPLAY"), Caption(13, 200), 72.f, Size.Y - 42.f, FMath::Lerp(Alert(), Ink(), 0.4f * Pulse(Time, 1.f)));
	Hints(P, TArray<FHint>({ { { LOCTEXT("KeySpace", "SPAZIO") }, LOCTEXT("SkipReplay", "SALTA") } }), Size.X - 150.f, Size.Y - 43.f);

	// who it was, with what
	const float Y = Size.Y - Bar - 124.f;
	const FText Name = FText::FromName(View.ReplayKiller);
	const FSlateFontInfo Face = Heading(32, 130);
	const float Wide = FPainter::Measure(Name, Face).X;
	P.Band(Middle - 420.f, Y - 14.f, 840.f, 118.f, 0.6f);
	P.Text(LOCTEXT("TakenOutBy", "TI HA ELIMINATO"), Caption(12, 190), Middle, Y - 4.f, Soft(), 0.5f);
	P.Text(Name, Face, Middle, Y + 14.f, Enemy(), 0.5f);
	Badge(P, View.ReplayKiller, Middle - 0.5f * Wide - 36.f, Y + 36.f, 40.f, Alert());
	const FText Metres = FText::Format(LOCTEXT("FromAway", "DA {0} METRI"), FMath::Max(1, FMath::RoundToInt32(View.ReplayDistance)));
	const FText With = View.ReplayWeapon.IsNone() ? Metres : FText::Format(INVTEXT("{0}  ·  {1}"), FText::FromName(View.ReplayWeapon), Metres);
	P.Text(With, Caption(12, 150), Middle, Y + 64.f, Ink(), 0.5f);

	// where the eyes were looking
	P.Box(Middle - 1.5f, 0.5f * Size.Y - 1.5f, 3.f, 3.f, Ink(), 1);
}

#undef LOCTEXT_NAMESPACE
