// The parts of the mission display that change every frame, drawn straight into it. What they say is in FBFMissionView.

#include "Comms/BFPhrases.h"
#include "Gadgets/BFDroneKit.h"
#include "Gadgets/BFObservationTool.h"
#include "Math/RandomStream.h"
#include "Player/BFCharacter.h"
#include "Player/BFPlayerController.h"
#include "UI/BFStyle.h"
#include "UI/SBFHud.h"
#include "UI/BFHudParts.h"
#include "Weapons/BFWeaponComponent.h"

#define LOCTEXT_NAMESPACE "SBFHudParts"

using namespace BFStyle;

namespace BFHudParts
{
	FLinearColor Board(float Alpha) { return Hex(0x0B1117, Alpha); }
	FLinearColor Edge() { return Hex(0xCFE6F7, 0.16f); }
	FLinearColor Soft() { return Hex(0xC3CED8); }
	FLinearColor Enemy() { return Hex(0xFF9C8C); }

	float Pulse(float Time, float Seconds) { return 0.5f + 0.5f * FMath::Cos(UE_TWO_PI * Time / Seconds); }

	float Envelope(float Age, float Whole, float In, float Out)
	{
		return Age < 0.f || Age > Whole ? 0.f : FMath::SmoothStep(0.f, In, Age) * (1.f - FMath::SmoothStep(Whole - Out, Whole, Age));
	}

	void Hints(const FPainter& P, TConstArrayView<FHint> Row, float Middle, float Y)
	{
		constexpr float Between = 28.f;
		const FSlateFontInfo Face = Caption(11, 120);
		auto Width = [&Face](const FHint& Hint)
		{
			float Sum = Hint.bMouse ? 26.f : 4.f;
			for (const FText& Key : Hint.Keys)
			{
				Sum += FPainter::KeyWidth(Key) + 5.f;
			}
			return Sum + FPainter::Measure(Hint.Action, Face).X;
		};
		float Whole = -Between;
		for (const FHint& Hint : Row)
		{
			Whole += Width(Hint) + Between;
		}
		float X = FMath::RoundToFloat(Middle - 0.5f * Whole);
		for (const FHint& Hint : Row)
		{
			const float Next = X + Width(Hint) + Between;
			if (Hint.bMouse)
			{
				P.Symbol("ico_mouse", X + 10.f, Y + 10.5f, 20.f, Ink(), 0.f, true);
				X += 26.f;
			}
			for (const FText& Key : Hint.Keys)
			{
				X += P.Key(Key, X, Y) + 5.f;
			}
			P.Text(Hint.Action, Face, X + (Hint.bMouse ? 0.f : 4.f), Y + 1.f, Soft());
			X = Next;
		}
	}

	void Badge(const FPainter& P, FName Callsign, float X, float Y, float Size, const FLinearColor& Color)
	{
		P.Symbol("wind_ring", X, Y, Size, Color);
		P.Symbol("wind_needle", X, Y, Size, Color, WindBearing(FText::FromName(Callsign)));
	}
}

using namespace BFHudParts;

// ---------------------------------------------------------------------------------------------
// top: the clock between the two teams
// ---------------------------------------------------------------------------------------------
void SBFHud::PaintBar(const FPainter& P, const FVector2f& Size) const
{
	if (!View.bMission)
	{
		return;
	}
	constexpr float Width = 138.f;
	constexpr float Height = 58.f;
	constexpr float Cell = 44.f;
	const float Middle = 0.5f * Size.X;
	const bool bDrones = View.Phase == EBFPhase::Droning;
	const bool bPlanted = View.Phase == EBFPhase::Planted;
	const bool bRunning = bDrones || bPlanted || View.Phase == EBFPhase::Action || View.Phase == EBFPhase::RoundOver;
	const bool bHurry = (bDrones || View.Phase == EBFPhase::Action) && View.TimeLeft <= 10.f;
	const FLinearColor Fuse = Hex(0xFFB547);
	const FLinearColor Colour = bPlanted ? FMath::Lerp(Fuse, Ink(), 0.35f * Pulse(View.TimeLeft, View.TimeLeft < 10.f ? 0.5f : 1.f))
		: bHurry ? FMath::Lerp(Alert(), Ink(), 0.45f * Pulse(View.TimeLeft, 1.f)) : bDrones ? Accent() : View.Phase == EBFPhase::RoundOver ? Muted() : Ink();

	P.Cut(Middle - 0.5f * Width, 0.f, Width, Height, 10.f, Board(0.84f), bPlanted ? Fuse.CopyWithNewOpacity(0.6f) : Edge(), 10.f);
	P.Text(bRunning ? FBFMissionView::Clock(View.TimeLeft) : INVTEXT("–"), Heading(25, 20), Middle, 1.f, Colour, 0.5f);
	P.Text(BFMatch::PhaseName(View.Phase), Caption(9, 170), Middle, 36.f, bDrones ? Accent() : bPlanted ? Fuse : Muted(), 0.5f);
	if (bRunning && View.PhaseLength > 0.f)
	{
		// the time that is left, as a line that gets shorter from both ends
		const float Line = (Width - 22.f) * FMath::Clamp(View.TimeLeft / View.PhaseLength, 0.f, 1.f);
		P.Box(Middle - 0.5f * Line, Height - 4.f, Line, 2.f, Colour.CopyWithNewOpacity(0.9f), 2);
	}
	// the round under the clock
	if (View.Round > 0)
	{
		P.Text(View.GetRoundName(), Caption(9, 170), Middle, Height + 4.f, View.bOvertime ? Accent() : Soft(), 0.5f);
	}
	// the room of the area being taken: how far, or that both sides are in it
	if (View.Rules.Objective == EBFObjective::Area && View.Phase == EBFPhase::Action && (View.AreaProgress > 0.f || View.bAreaContested))
	{
		// under the compass, above the notices
		constexpr float BarW = 220.f;
		const float Y = Height + 59.f;
		const FLinearColor Tint = View.bAreaContested ? Hex(0xFFB547) : View.Side == EBFSide::Attack ? Accent() : Alert();
		const FText Line = View.bAreaContested ? LOCTEXT("AreaContested", "STANZA CONTESA")
			: FText::Format(LOCTEXT("AreaTaken", "STANZA PRESA AL {0}%"), FMath::FloorToInt32(View.AreaProgress * 100.f));
		P.Text(Line, Caption(10, 160), Middle, Y, Tint, 0.5f);
		P.Box(Middle - 0.5f * BarW, Y + 17.f, BarW, 4.f, Hex(0xCFE6F7, 0.14f), 1);
		P.Box(Middle - 0.5f * BarW, Y + 17.f, BarW * View.AreaProgress, 4.f, Tint, 2);
	}
	// deathmatch: back in the fight in a few seconds (under the compass; on the own body the banner of the out says it)
	if (View.ReturnLeft > 0.f && (View.Screen != FBFMissionView::EScreen::Operator || View.bWatching))
	{
		P.Text(FText::Format(LOCTEXT("ReturnIn", "TORNI IN GIOCO TRA {0}"), FMath::CeilToInt32(View.ReturnLeft)), Heading(16, 80), Middle, Height + 56.f, Ink(), 0.5f);
	}
	// the score beside it: rounds won, or the kills of a deathmatch
	float Beside = 0.5f * Width + 8.f;
	if (View.bScored)
	{
		constexpr float Score = 40.f;
		P.Cut(Middle - Beside - Score, 0.f, Score, Cell, 8.f, Hex(0x12303F, 0.9f), Accent().CopyWithNewOpacity(0.5f));
		P.Text(FText::AsNumber(View.MyScore), Heading(26, 0), Middle - Beside - 0.5f * Score, 2.f, Accent(), 0.5f);
		P.Cut(Middle + Beside, 0.f, Score, Cell, 8.f, Hex(0x2A1414, 0.9f), Alert().CopyWithNewOpacity(0.5f));
		P.Text(FText::AsNumber(View.TheirScore), Heading(26, 0), Middle + Beside + 0.5f * Score, 2.f, Enemy(), 0.5f);
		Beside += Score + 10.f;
	}

	auto Side = [&](const TArray<FBFTeamCell>& Cells, float Towards, const FLinearColor& Tint, EBFSide Which)
	{
		float X = Middle + Towards * Beside;
		for (const FBFTeamCell& One : Cells)
		{
			const float Left = Towards > 0.f ? X : X - Cell;
			const float Centre = Left + 0.5f * Cell;
			P.Cut(Left, 0.f, Cell, Cell, 8.f, One.bPlayer ? Hex(0x12303F, 0.9f) : Board(), One.bPlayer ? Tint.CopyWithNewOpacity(0.85f) : Edge());
			P.Box(Left, Cell - 3.f, Cell, 3.f, One.bOut ? Faint() : One.bDowned ? FMath::Lerp(Alert(), Ink(), 0.6f * Pulse(Time, 0.8f)) : Tint, 2);
			if (!One.bKnown)
			{
				P.Symbol("ico_user", Centre, 20.f, 20.f, Faint());
			}
			else
			{
				Badge(P, One.Callsign, Centre, 20.5f, 30.f, One.bOut ? Faint().CopyWithNewOpacity(0.7f) : Towards > 0.f ? Enemy() : Ink());
			}
			if (One.bOut)
			{
				P.Symbol("hud_out", Centre, 20.5f, 24.f, Alert(), 0.f, true, 4);
			}
			else if (One.bDowned)
			{
				// on the floor: a cross in the corner, until they are up or out
				P.Box(Left + Cell - 17.f, 3.f, 14.f, 14.f, Hex(0x2A1414, 0.92f), 3);
				P.Symbol("ico_plus", Left + Cell - 10.f, 10.f, 11.f, Alert(), 0.f, true, 4);
			}
			X += Towards * (Cell + 5.f);
		}
		P.Symbol(Which == EBFSide::Attack ? "side_attack" : "role_defense", X + Towards * 18.f, 21.f, 20.f, Tint, 0.f, true);
		P.Text(BFMatch::SideName(Which), Caption(11, 150), X + Towards * 36.f, 12.f, Soft(), Towards > 0.f ? 0.f : 1.f);
	};
	Side(View.Team, -1.f, Accent(), View.Side);
	Side(View.Enemies, 1.f, Alert(), BFMatch::Opponent(View.Side));
}

// ---------------------------------------------------------------------------------------------
// bottom left: stance, health, breath
// ---------------------------------------------------------------------------------------------
void SBFHud::PaintVitals(const FPainter& P, const FVector2f& Size) const
{
	const ABFCharacter* Operator = View.Operator;
	if (!Operator || Operator->IsDown())
	{
		return;
	}
	const float Bottom = Size.Y;
	FName Symbol = "hud_stand";
	FText Stance = LOCTEXT("Standing", "IN PIEDI");
	if (Operator->GetStance() == EBFStance::Prone)
	{
		Symbol = "hud_prone";
		Stance = LOCTEXT("Prone", "A TERRA");
	}
	else if (Operator->GetStance() == EBFStance::Crouching)
	{
		Symbol = "hud_crouch";
		Stance = LOCTEXT("Crouching", "ACCOVACCIATO");
	}
	P.Symbol(Symbol, 23.f, Bottom - 30.f, 46.f, Ink(), 0.f, true);

	constexpr float Bar = 190.f;
	float X = 62.f;
	if (View.bMission)
	{
		const float Health = Operator->GetHealth();
		const float Quarter = 0.25f * FMath::Max(Operator->GetMaxHealth(), 1.f);
		const float Hurt = FMath::Clamp(1.f - Operator->GetWoundAge() / 0.6f, 0.f, 1.f);
		const FLinearColor Colour = Health <= 35.f ? Alert() : FMath::Lerp(Ink(), Alert(), Hurt);
		P.Text(FText::AsNumber(FMath::CeilToInt32(Health)), Heading(30, 0), X, Bottom - 57.f, Colour);
		X += 72.f;
		P.Text(Stance, Caption(11, 140), X, Bottom - 50.f, Soft());
		// four quarters; what has just been lost stays red for a moment
		for (int32 Index = 0; Index < 4; ++Index)
		{
			constexpr float Piece = (Bar - 9.f) / 4.f;
			const float Left = X + Index * (Piece + 3.f);
			auto Part = [Index, Quarter](float Value) { return FMath::Clamp((Value - Index * Quarter) / Quarter, 0.f, 1.f); };
			P.Box(Left, Bottom - 27.f, Piece, 8.f, Hex(0xCFE6F7, 0.18f));
			P.Box(Left, Bottom - 27.f, Piece * Part(HealthShown), 8.f, Alert(), 1);
			P.Box(Left, Bottom - 27.f, Piece * Part(Health), 8.f, Colour, 2);
		}
	}
	else
	{
		P.Text(Stance, Caption(12, 140), X, Bottom - 42.f, Ink());
	}
	if (Breath > 0.01f)
	{
		const FPainter Fainter = P.Faded(Breath);
		Fainter.Box(X, Bottom - 13.f, Bar, 4.f, Hex(0xCFE6F7, 0.16f));
		Fainter.Box(X, Bottom - 13.f, Bar * Operator->GetStamina(), 4.f, Operator->IsExhausted() ? Alert() : Soft(), 1);
	}

	// the enemies can see where this operator was: for how long
	const ABFPlayerController* Player = GetPlayer();
	const float Seen = Player && !View.bWatching ? 1.f - Player->GetIdentifiedAge() / 5.f : 0.f;
	if (Seen > 0.f)
	{
		const FPainter Fainter = P.Faded(FMath::Clamp(Seen * 6.f, 0.f, 1.f));
		Fainter.Cut(0.f, Bottom - 108.f, 176.f, 32.f, 8.f, Board(), Edge());
		Fainter.Box(0.f, Bottom - 108.f, 3.f, 32.f, Alert(), 2);
		Fainter.Symbol("role_recon", 22.f, Bottom - 92.f, 18.f, FMath::Lerp(Alert(), Enemy(), Pulse(Time, 0.8f)));
		Fainter.Text(LOCTEXT("TheySeeYou", "TI VEDONO"), Caption(11, 140), 40.f, Bottom - 102.f, Ink());
		Fainter.Box(3.f, Bottom - 78.f, 173.f * Seen, 2.f, Alert(), 2);
	}
}

// ---------------------------------------------------------------------------------------------
// bottom right: the rifle; the drones of an attacker, the cameras of the defenders
// ---------------------------------------------------------------------------------------------
void SBFHud::PaintLoadout(const FPainter& P, const FVector2f& Size) const
{
	const ABFCharacter* Operator = View.Operator;
	if (!Operator || !View.bMission || Operator->IsDown())
	{
		return;
	}
	const UBFWeaponComponent* Weapon = Operator->Weapon;
	const float Right = Size.X;
	const float Bottom = Size.Y;
	const int32 Rounds = Weapon->GetMagazine();
	const FLinearColor Colour = Rounds == 0 ? FMath::Lerp(Alert(), Ink(), 0.5f * Pulse(Time, 0.6f)) : Rounds <= FMath::Max(1, Weapon->MagazineSize / 4) ? Alert() : Ink();

	P.Text(FText::AsNumber(Weapon->GetReserve()), Heading(18, 20), Right - 46.f, Bottom - 49.f, Soft());
	P.Box(Right - 56.f, Bottom - 56.f, 1.f, 34.f, Hex(0xCFE6F7, 0.35f));
	P.Text(FText::AsNumber(Rounds), Heading(38, 0), Right - 66.f, Bottom - 69.f, Colour, 1.f);

	// the same width for every weapon: five large rounds or fifty thin ones; a belt is a bar
	const int32 Full = Weapon->MagazineSize;
	constexpr float StripWidth = 148.f;
	const float Pitch = (StripWidth + 2.f) / FMath::Max(Full, 1);
	const float Strip = Right - StripWidth;
	if (Weapon->IsReloading())
	{
		P.Text(LOCTEXT("Reloading", "RICARICA"), Caption(11, 160), Right, Bottom - 92.f, Accent(), 1.f);
		P.Box(Strip, Bottom - 11.f, Right - Strip, 4.f, Hex(0xCFE6F7, 0.18f));
		P.Box(Strip, Bottom - 11.f, (Right - Strip) * Weapon->GetReloadAlpha(), 4.f, Accent(), 1);
	}
	else
	{
		P.Text(Rounds == 0 ? LOCTEXT("PressReload", "R  RICARICA") : Weapon->GetWeaponName(), Caption(11, 160), Right, Bottom - 92.f,
			Rounds == 0 ? Alert() : Soft(), 1.f);
		// the rounds of the magazine, one by one
		if (Full > 60)
		{
			P.Box(Strip, Bottom - 11.f, StripWidth, 4.f, Hex(0xCFE6F7, 0.18f));
			P.Box(Strip, Bottom - 11.f, StripWidth * Rounds / Full, 4.f, Colour, 1);
		}
		for (int32 Round = 0; Round < Full && Full <= 60; ++Round)
		{
			P.Box(Strip + Round * Pitch, Bottom - 14.f, Pitch - 2.f, 10.f, Round < Rounds ? Colour : Hex(0xCFE6F7, 0.17f), 1);
		}
	}

	// the weapon put away, with its key
	if (const FText Other = Weapon->GetOtherName(); !Other.IsEmpty())
	{
		const float Wide = P.Text(Other, Caption(10, 140), Right, Bottom - 118.f, Muted(), 1.f);
		const FText Key = Weapon->IsSidearmOut() ? INVTEXT("1") : INVTEXT("2");
		P.Key(Key, Right - Wide - 8.f - FPainter::KeyWidth(Key), Bottom - 121.f);
	}

	// what is on the belt
	constexpr float ChipHeight = 60.f;
	const float Top = Bottom - ChipHeight - 4.f;
	auto Chip = [&](float Left, float Wide, FName Symbol, const FText& Label, const FText& Key, const FLinearColor& Tint, bool bLost)
	{
		P.Cut(Left, Top, Wide, ChipHeight, 9.f, Board(0.7f), bLost ? Edge() : Tint.CopyWithNewOpacity(0.4f));
		P.Symbol(Symbol, Left + 27.f, Top + 0.5f * ChipHeight, 32.f, bLost ? Faint() : Tint);
		if (bLost)
		{
			P.Symbol("hud_out", Left + 27.f, Top + 0.5f * ChipHeight, 26.f, Alert(), 0.f, true, 4);
		}
		P.Text(Label, Caption(9, 120), Left + 52.f, Top + 9.f, bLost ? Faint() : Soft());
		if (!Key.IsEmpty())
		{
			P.Key(Key, Left + 52.f, Top + 29.f, 1);
		}
	};
	float Left = Strip - 26.f;
	P.Box(Left + 12.f, Top + 6.f, 1.f, ChipHeight - 12.f, Hex(0xCFE6F7, 0.2f));
	if (View.Side == EBFSide::Attack)
	{
		constexpr float Wide = 122.f;
		Left -= View.Drones.Num() * (Wide + 6.f) - 6.f;
		bool bWatchKey = true;
		bool bThrowKey = true;
		for (const EBFDroneState State : View.Drones)
		{
			FText Key;
			if (State == EBFDroneState::Deployed && bWatchKey)
			{
				Key = INVTEXT("5");
				bWatchKey = false;
			}
			else if (State == EBFDroneState::Carried && bThrowKey)
			{
				Key = INVTEXT("6");
				bThrowKey = false;
			}
			Chip(Left, Wide, "gad_drone", State == EBFDroneState::Carried ? LOCTEXT("Carried", "CON TE") : State == EBFDroneState::Deployed ? LOCTEXT("Deployed", "SUL CAMPO") : LOCTEXT("Lost", "PERSO"),
				Key, State == EBFDroneState::Deployed ? Accent() : Ink(), State == EBFDroneState::Destroyed);
			Left += Wide + 6.f;
		}
	}
	else if (View.CamerasTotal > 0)
	{
		constexpr float Wide = 146.f;
		Left -= Wide;
		Chip(Left, Wide, "gad_camera", LOCTEXT("Cameras", "TELECAMERE"), View.CamerasWorking > 0 ? INVTEXT("5") : FText(), Accent(), View.CamerasWorking == 0);
		P.Text(FText::Format(INVTEXT("{0}/{1}"), View.CamerasWorking, View.CamerasTotal), Heading(15, 20), Left + Wide - 12.f, Top + 27.f, Ink(), 1.f);
	}
}

// ---------------------------------------------------------------------------------------------
// the enemies identified: a red needle over the place where they were
// ---------------------------------------------------------------------------------------------
void SBFHud::PaintMarks(const FPainter& P, const FVector2f& Size) const
{
	// comrades on the floor: a cross, with a ring of the blood they have left
	for (const FMateSpot& Spot : MateSpots)
	{
		if (!Spot.bInView)
		{
			continue;
		}
		const float X = FMath::RoundToFloat(Spot.Where.X);
		const float Y = FMath::RoundToFloat(Spot.Where.Y);
		const FLinearColor Tint = Spot.bHelped ? Accent() : FMath::Lerp(Alert(), Ink(), 0.45f * Pulse(Time, 0.9f));
		P.Arc(X, Y, 17.f, 0.f, 360.f, FLinearColor(0.f, 0.f, 0.f, 0.5f), 6.f);
		P.Arc(X, Y, 17.f, -90.f, -90.f + 360.f * FMath::Clamp(Spot.Blood, 0.f, 1.f), Spot.bHelped ? Accent() : Alert(), 3.f);
		P.Symbol("ico_plus", X, Y, 15.f, Tint, 0.f, true, 2);
		const FText Distance = FText::Format(INVTEXT("{0} m"), FMath::RoundToInt32(Spot.Metres));
		const FSlateFontInfo Face = Caption(10, 110);
		const float Name = FPainter::Measure(Spot.Name, Face).X;
		const float Whole = Name + 8.f + FPainter::Measure(Distance, Face).X;
		P.Text(Spot.Name, Face, X - 0.5f * Whole, Y + 22.f, Ink());
		P.Text(Distance, Face, X - 0.5f * Whole + Name + 8.f, Y + 22.f, Soft());
	}

	for (const FMarkSpot& Spot : Spots)
	{
		if (!Spot.bInView)
		{
			continue;
		}
		const FPainter Fainter = P.Faded(FMath::Clamp(Spot.Left, 0.f, 1.f));
		const float X = FMath::RoundToFloat(Spot.Where.X);
		const float Y = FMath::RoundToFloat(Spot.Where.Y);
		const float Half = Spot.bMachine ? 6.f : 8.f;
		const float High = Spot.bMachine ? 16.f : 22.f;
		// the needle, with its light and its dark side
		Fainter.Shape({ FVector2f(X, Y + 2.f), FVector2f(X - Half - 2.f, Y - High - 2.f), FVector2f(X, Y - High + 3.f), FVector2f(X + Half + 2.f, Y - High - 2.f) }, FLinearColor(0.f, 0.f, 0.f, 0.55f), 0);
		Fainter.Shape({ FVector2f(X, Y), FVector2f(X - Half, Y - High), FVector2f(X, Y - High + 5.f) }, Alert(), 1);
		Fainter.Shape({ FVector2f(X, Y), FVector2f(X, Y - High + 5.f), FVector2f(X + Half, Y - High) }, Hex(0xB23424), 1);
		// the moment it appears, a ring closes on it
		const float Age = 5.f - Spot.Left;
		if (Age < 0.35f)
		{
			Fainter.Faded(1.f - Age / 0.35f).Arc(X, Y - 0.5f * High, 22.f + 50.f * (1.f - Age / 0.35f), 0.f, 360.f, Alert(), 2.f);
		}
		const FText Distance = FText::Format(INVTEXT("{0} m"), FMath::RoundToInt32(Spot.Metres));
		const FSlateFontInfo Face = Caption(10, 110);
		const float Name = FPainter::Measure(Spot.Name, Face).X;
		const float Whole = Name + 8.f + FPainter::Measure(Distance, Face).X;
		Fainter.Text(Spot.Name, Face, X - 0.5f * Whole, Y - High - 21.f, Enemy());
		Fainter.Text(Distance, Face, X - 0.5f * Whole + Name + 8.f, Y - High - 21.f, Ink());
	}
}

// ---------------------------------------------------------------------------------------------
// through a drone or a camera
// ---------------------------------------------------------------------------------------------
void SBFHud::PaintStatic(const FPainter& P, const FVector2f& Size, float Strength) const
{
	// new stripes twenty-four times a second
	FRandomStream Random(FMath::FloorToInt32(Time * 24.f) * 7919 + 13);
	const int32 Stripes = FMath::RoundToInt32(46.f * Strength) + 6;
	for (int32 Index = 0; Index < Stripes; ++Index)
	{
		const float High = Random.FRandRange(1.f, 7.f);
		const bool bDark = Random.FRand() < 0.5f;
		P.Box(0.f, Random.FRandRange(0.f, Size.Y), Size.X, High, bDark ? FLinearColor(0.f, 0.f, 0.f, 0.5f * Strength) : Hex(0xCFE6F7, 0.16f * Strength));
	}
	for (int32 Index = 0; Index < FMath::RoundToInt32(120.f * Strength); ++Index)
	{
		P.Box(Random.FRandRange(-60.f, Size.X), Random.FRandRange(0.f, Size.Y), Random.FRandRange(20.f, 240.f), Random.FRandRange(1.f, 4.f), Hex(0xE4F1FA, Random.FRandRange(0.05f, 0.4f) * Strength), 1);
	}
}

void SBFHud::PaintReticle(const FPainter& P, const FVector2f& Centre) const
{
	const ABFPlayerController* Player = GetPlayer();
	const UBFObservationTool* Tool = Player ? Player->GetObservationTool() : nullptr;
	if (!Tool)
	{
		return;
	}
	const bool bTarget = Tool->GetScanTarget() != nullptr;
	const float Scan = Tool->GetScan();
	const float Done = Tool->GetIdentifiedAlpha();
	const FLinearColor Colour = bTarget ? Alert() : Ink().CopyWithNewOpacity(0.85f);

	P.Box(Centre.X - 1.5f, Centre.Y - 1.5f, 3.f, 3.f, Colour, 2);
	const float Near = bTarget ? 15.f : 19.f;
	for (const FVector2f Way : { FVector2f(1.f, 0.f), FVector2f(-1.f, 0.f), FVector2f(0.f, 1.f), FVector2f(0.f, -1.f) })
	{
		P.Line({ Centre + Way * Near, Centre + Way * (Near + 9.f) }, Colour, 2.f, 2);
	}
	if (bTarget || Scan > 0.f)
	{
		// the frame closes on the enemy; the ring fills while the button is held
		for (int32 Corner = 0; Corner < 4; ++Corner)
		{
			P.Arc(Centre.X, Centre.Y, 44.f, 45.f + 90.f * Corner - 14.f, 28.f, Alert().CopyWithNewOpacity(0.9f), 2.f, 2);
		}
	}
	if (Scan > 0.f)
	{
		P.Arc(Centre.X, Centre.Y, 35.f, 0.f, 359.f, Hex(0xCFE6F7, 0.2f), 4.f);
		P.Arc(Centre.X, Centre.Y, 35.f, 0.f, 359.f * Scan, Alert(), 4.f, 2);
	}
	if (Done > 0.f)
	{
		P.Faded(Done).Arc(Centre.X, Centre.Y, 35.f + 36.f * (1.f - Done), 0.f, 360.f, Alert(), 3.f, 2);
		P.Faded(FMath::Min(1.f, Done * 2.5f)).Text(LOCTEXT("Identified", "IDENTIFICATO"), Caption(13, 170), Centre.X, Centre.Y + 58.f, Enemy(), 0.5f);
	}
	else if (bTarget)
	{
		Hints(P, TArray<FHint>({ { {}, LOCTEXT("HoldToIdentify", "TIENI PREMUTO PER IDENTIFICARE"), true } }), Centre.X, Centre.Y + 58.f);
	}
}

void SBFHud::PaintDevice(const FPainter& P, const FVector2f& Size) const
{
	const FVector2f Centre = 0.5f * Size;
	const FText Esc = LOCTEXT("KeyPause", "ESC");

	// the words have to read over a sunlit street too
	P.Fade(0.f, 0.f, Size.X, 190.f, 0.5f, 0.f);
	P.Fade(0.f, Size.Y - 210.f, Size.X, 210.f, 0.f, 0.72f);

	// the corners of the screen
	constexpr float Margin = 34.f;
	constexpr float Arm = 42.f;
	for (const FVector2f Corner : { FVector2f(0.f, 0.f), FVector2f(1.f, 0.f), FVector2f(1.f, 1.f), FVector2f(0.f, 1.f) })
	{
		const FVector2f At(FMath::Lerp(Margin, Size.X - Margin, Corner.X), FMath::Lerp(Margin, Size.Y - Margin, Corner.Y));
		const FVector2f In(1.f - 2.f * Corner.X, 1.f - 2.f * Corner.Y);
		P.Line({ At + FVector2f(In.X * Arm, 0.f), At, At + FVector2f(0.f, In.Y * Arm) }, Ink().CopyWithNewOpacity(0.5f), 2.f);
	}

	// which device this is
	const ABFPlayerController* Player = GetPlayer();
	P.Symbol(View.bDeviceIsDrone ? "gad_drone" : "gad_camera", 76.f, 78.f, 32.f, Accent(), 0.f, true);
	P.Text(View.OpenDevice, Heading(24, 60), 104.f, 52.f, Ink());
	if (View.bDeviceIsDrone)
	{
		const FName Callsign = View.Team.IsEmpty() ? NAME_None : View.Team[0].Callsign;
		P.Text(FText::Format(LOCTEXT("DroneModel", "BREZZA  ·  {0}"), FText::FromName(Callsign)), Caption(11, 150), 104.f, 88.f, Soft());
	}
	else if (View.bSignal)
	{
		// the enemies can see this light
		P.Shape({ FVector2f(110.f, 91.f), FVector2f(116.f, 97.f), FVector2f(110.f, 103.f), FVector2f(104.f, 97.f) }, Alert().CopyWithNewOpacity(0.35f + 0.65f * Pulse(Time, 1.2f)));
		P.Text(LOCTEXT("LightOn", "LUCE ROSSA ACCESA"), Caption(11, 150), 124.f, 88.f, Soft());
	}

	if (View.bOut)
	{
		// the operator has gone down: from here the player can still help the others
		P.Symbol("hud_out", 112.f, 126.f, 18.f, Alert(), 0.f, true);
		P.Text(LOCTEXT("OutHere", "SEI FUORI GIOCO"), Caption(12, 130), 128.f, 115.f, Ink());
	}

	// the picture jumps when it changes, and is lost when the device breaks
	const UBFObservationTool* Tool = Player ? Player->GetObservationTool() : nullptr;
	const float Switch = Tool ? Tool->GetSwitchAge() : 10.f;
	if (!View.bSignal)
	{
		P.Box(0.f, 0.f, Size.X, Size.Y, Hex(0x05080B, 0.86f));
		PaintStatic(P, Size, 1.f);
		P.Text(LOCTEXT("NoSignal", "SEGNALE PERSO"), Heading(38, 160), Centre.X, Centre.Y - 46.f, Ink(), 0.5f, 5);
		FText Why = View.bDeviceIsDrone ? LOCTEXT("DroneLost", "Il drone è stato distrutto") : LOCTEXT("CameraLost", "La telecamera è stata distrutta");
		if (View.Phase == EBFPhase::Droning && View.Side == EBFSide::Attack)
		{
			Why = FText::Format(LOCTEXT("ThenAction", "{0}: entri in azione tra {1}"), Why, FBFMissionView::Clock(View.TimeLeft));
		}
		P.Text(Why, Body(15), Centre.X, Centre.Y + 14.f, Soft(), 0.5f, 5);
	}
	else
	{
		if (Switch < 0.3f)
		{
			PaintStatic(P, Size, 0.9f * (1.f - Switch / 0.3f));
		}
		PaintReticle(P, Centre);
	}

	// all the devices
	if (View.Devices.Num() > 1 || View.Side == EBFSide::Defense)
	{
		constexpr float Wide = 142.f;
		constexpr float High = 32.f;
		constexpr float Gap = 6.f;
		float X = Centre.X - 0.5f * (View.Devices.Num() * (Wide + Gap) - Gap);
		const float Y = Size.Y - 124.f;
		for (const FBFDeviceCell& One : View.Devices)
		{
			const FLinearColor Text = !One.bWorking ? Faint() : One.bOpen ? OnAccent() : Soft();
			P.Cut(X, Y, Wide, High, 7.f, One.bOpen && One.bWorking ? Accent() : Board(), One.bOpen && One.bWorking ? FLinearColor::Transparent : One.bOpen ? Alert() : Edge());
			const FSlateFontInfo Face = Caption(11, 100);
			const FVector2f Word = FPainter::Measure(One.Name, Face);
			if (One.bOpen && One.bWorking)
			{
				// dark letters on azure, without a shadow
				FSlateDrawElement::MakeText(P.Out, P.Layer + 3, P.Geometry.ToPaintGeometry(Word, FSlateLayoutTransform(FVector2f(FMath::RoundToFloat(X + 0.5f * (Wide - Word.X)), Y + 6.f))),
					One.Name, Face, ESlateDrawEffect::None, Text.CopyWithNewOpacity(P.Opacity));
			}
			else
			{
				P.Text(One.Name, Face, X + 0.5f * Wide, Y + 6.f, Text, 0.5f);
			}
			if (!One.bWorking)
			{
				P.Line({ FVector2f(X + 0.5f * (Wide - Word.X) - 5.f, Y + 0.5f * High), FVector2f(X + 0.5f * (Wide + Word.X) + 5.f, Y + 0.5f * High) }, Alert(), 2.f, 4);
			}
			X += Wide + Gap;
		}
	}

	// the keys
	int32 Working = 0;
	for (const FBFDeviceCell& One : View.Devices)
	{
		Working += One.bWorking ? 1 : 0;
	}
	TArray<FHint> Row;
	if (View.bSignal && View.bDeviceIsDrone)
	{
		Row.Add({ { INVTEXT("W"), INVTEXT("A"), INVTEXT("S"), INVTEXT("D") }, LOCTEXT("Drive", "GUIDA") });
		Row.Add({ { LOCTEXT("KeySpace", "SPAZIO") }, LOCTEXT("Jump", "SALTA") });
		Row.Add({ { LOCTEXT("KeyShift", "MAIUSC") }, LOCTEXT("Boost", "ACCELERA") });
	}
	if (View.bSignal)
	{
		Row.Add({ {}, LOCTEXT("Identify", "IDENTIFICA"), true });
	}
	if (Working > (View.bSignal ? 1 : 0))
	{
		Row.Add({ { INVTEXT("Q"), INVTEXT("E") }, View.bDeviceIsDrone ? LOCTEXT("OtherDrone", "ALTRO DRONE") : LOCTEXT("OtherCamera", "ALTRA TELECAMERA") });
	}
	if (View.bCanLeaveDevice)
	{
		Row.Add({ { INVTEXT("5") }, LOCTEXT("Back", "TORNA ALL'OPERATORE") });
	}
	Hints(P, Row, Centre.X, Size.Y - 78.f);

	// the acceleration: three seconds in every thirty
	if (View.bSignal && View.bDeviceIsDrone)
	{
		constexpr float Wide = 216.f;
		const float X = Size.X - 72.f - Wide;
		const float Y = Size.Y - 132.f;
		constexpr float Most = FBFDroneBoost::MaxSeconds;
		const bool bEmpty = View.BoostReserve <= 0.01f;
		P.Symbol("ico_merit", X + 9.f, Y + 9.f, 18.f, View.bBoosting ? Accent() : bEmpty ? Faint() : Ink(), 90.f, true);
		P.Text(LOCTEXT("BoostTitle", "ACCELERAZIONE"), Caption(11, 150), X + 26.f, Y, Soft());
		const int32 Pieces = FMath::RoundToInt32(Most);
		const float Piece = (Wide - 4.f * (Pieces - 1)) / Pieces;
		for (int32 Second = 0; Second < Pieces; ++Second)
		{
			const float Left = X + Second * (Piece + 4.f);
			P.Box(Left, Y + 26.f, Piece, 9.f, Hex(0xCFE6F7, 0.2f));
			P.Box(Left, Y + 26.f, Piece * FMath::Clamp(View.BoostReserve - Second, 0.f, 1.f), 9.f, View.bBoosting ? AccentHover() : Accent(), 1);
		}
		const bool bFull = View.BoostRecharge <= 0.f;
		P.Text(bFull ? LOCTEXT("BoostReady", "PRONTA") : FText::Format(LOCTEXT("BoostBack", "PIENA TRA {0}"), FBFMissionView::Clock(View.BoostRecharge)), Caption(10, 130), X, Y + 41.f,
			bFull ? Accent() : Muted());
	}
}

// ---------------------------------------------------------------------------------------------
// announcements
// ---------------------------------------------------------------------------------------------
void SBFHud::PaintNews(const FPainter& P, const FVector2f& Size) const
{
	const ABFPlayerController* Player = GetPlayer();
	const float Middle = 0.5f * Size.X;

	// short messages, under the compass
	if (Player)
	{
		const float Age = Player->GetNoticeAge();
		const float Shown = Envelope(Age, 2.8f, 0.16f, 0.5f);
		if (Shown > 0.f)
		{
			const FPainter Fainter = P.Faded(Shown);
			const EBFNotice Tone = Player->GetNoticeTone();
			const FLinearColor Tint = Tone == EBFNotice::Alert ? Alert() : Tone == EBFNotice::Good ? Ready() : Accent();
			const FSlateFontInfo Face = Caption(13, 130);
			const float Wide = FPainter::Measure(Player->GetNotice(), Face).X + 64.f;
			const float X = FMath::RoundToFloat(Middle - 0.5f * Wide);
			const float Y = 168.f - 10.f * (1.f - FMath::SmoothStep(0.f, 0.16f, Age));
			Fainter.Cut(X, Y, Wide, 40.f, 9.f, Board(0.86f), Edge());
			Fainter.Box(X, Y, 3.f, 40.f, Tint, 2);
			Fainter.Symbol(Tone == EBFNotice::Alert ? "role_recon" : Tone == EBFNotice::Good ? "ico_check" : "ico_info", X + 26.f, Y + 20.f, 18.f, Tint);
			Fainter.Text(Player->GetNotice(), Face, X + 46.f, Y + 8.f, Ink());
		}
	}
	if (!View.bMission)
	{
		return;
	}

	// a title between two lines that open from the middle
	auto Banner = [&](const FPainter& Q, const FText& Title, const FText& Text, const FLinearColor& Tint, float Y, float Opening, int32 FaceSize, bool bBand)
	{
		const FSlateFontInfo Face = Heading(FaceSize, 160);
		const FVector2f Word = FPainter::Measure(Title, Face);
		if (bBand)
		{
			Q.Band(Middle - 640.f, Y - 12.f, 1280.f, Word.Y + 52.f, 0.62f);
		}
		Q.Text(Title, Face, Middle, Y, Ink(), 0.5f);
		const float Half = 0.5f * Word.X + 26.f;
		const float Line = 190.f * Opening;
		const float LineY = Y + 0.54f * Word.Y;
		Q.Box(Middle - Half - Line, LineY, Line, 2.f, Tint, 1);
		Q.Box(Middle + Half, LineY, Line, 2.f, Tint, 1);
		Q.Text(Text, Body(15), Middle, Y + Word.Y + 4.f, Soft(), 0.5f);
		return Y + Word.Y + 34.f;
	};

	if (View.Phase == EBFPhase::Ended)
	{
		PaintEnded(P, Size);
		return;
	}
	if (View.Phase == EBFPhase::RoundOver)
	{
		PaintRoundOver(P, Size);
		return;
	}

	const float Opening = Envelope(View.PhaseAge - 0.35f, 5.f, 0.35f, 0.8f);
	if (Opening > 0.f && (View.Phase == EBFPhase::Droning || View.Phase == EBFPhase::Action || View.Phase == EBFPhase::Planted))
	{
		const FLinearColor Tint = View.Phase == EBFPhase::Droning ? Accent() : View.Phase == EBFPhase::Planted ? Hex(0xFFB547) : Alert();
		Banner(P.Faded(Opening), View.GetPhaseTitle(), View.GetPhaseText(), Tint, 232.f, FMath::SmoothStep(0.35f, 1.1f, View.PhaseAge), 32, true);
	}

	// on the floor: how long the blood lasts, and what can be done
	if (View.bDowned && View.Screen == FBFMissionView::EScreen::Operator)
	{
		const float Y = Size.Y - 290.f;
		const FText Text = View.bHelped ? LOCTEXT("BeingRevived", "Un compagno ti sta rialzando")
			: View.bPressing ? LOCTEXT("Pressing", "Premi sulla ferita: il sangue scende più piano, ma non puoi muoverti")
			: LOCTEXT("DownText", "Resisti: un compagno può rialzarti");
		P.Symbol("ico_plus", Middle, Y - 26.f, 26.f, View.bHelped ? Accent() : Alert(), 0.f, true, 4);
		const float Under = Banner(P, LOCTEXT("DownTitle", "SEI A TERRA"), Text, Alert(), Y, 1.f, 30, true);
		// the blood left, as a line that gets shorter from both ends
		constexpr float Bar = 420.f;
		const float Left = Bar * View.BloodLeft;
		const FLinearColor Blood = View.bHelped ? Accent() : View.BloodLeft < 0.3f ? FMath::Lerp(Alert(), Ink(), 0.5f * Pulse(Time, 0.5f)) : Alert();
		P.Box(Middle - 0.5f * Bar, Under, Bar, 6.f, Hex(0xCFE6F7, 0.16f));
		P.Box(Middle - 0.5f * Left, Under, Left, 6.f, Blood, 2);
		P.Text(FBFMissionView::Clock(View.BleedSeconds), Heading(18, 20), Middle + 0.5f * Bar + 14.f, Under - 10.f, Ink());
		if (!View.bHelped)
		{
			Hints(P, TArray<FHint>({ { { INVTEXT("F") }, View.bPressing ? LOCTEXT("PressingNow", "STAI PREMENDO SULLA FERITA")
				: LOCTEXT("HoldPress", "TIENI PREMUTO: PREMI SULLA FERITA") } }), Middle, Under + 22.f);
		}
	}

	// out of the game: what can still be done
	const FHint Devices = { { INVTEXT("5") }, View.Side == EBFSide::Attack ? LOCTEXT("WatchDrones", "GUARDA DAI DRONI") : LOCTEXT("WatchCameras", "GUARDA DALLE TELECAMERE") };
	if (View.bOut && View.bWatching && View.Operator)
	{
		// through a comrade's eyes: whose they are, and the keys
		const float Y = Size.Y - 176.f;
		const FText Name = FText::FromName(View.Operator->GetCallsign());
		const FSlateFontInfo Face = Heading(26, 120);
		const float Wide = FPainter::Measure(Name, Face).X;
		P.Band(Middle - 420.f, Y - 14.f, 840.f, 132.f, 0.55f);
		P.Text(LOCTEXT("WatchingTitle", "STAI GUARDANDO"), Caption(11, 180), Middle, Y - 4.f, Soft(), 0.5f);
		P.Text(Name, Face, Middle, Y + 12.f, View.Operator->IsDowned() ? Alert() : Ink(), 0.5f);
		Badge(P, View.Operator->GetCallsign(), Middle - 0.5f * Wide - 30.f, Y + 30.f, 34.f, Accent());
		TArray<FHint> Row;
		if (View.MatesLeft > 1)
		{
			Row.Add({ { INVTEXT("Q"), INVTEXT("E") }, LOCTEXT("OtherMate", "ALTRO COMPAGNO") });
		}
		if (View.HasDevices())
		{
			Row.Add(Devices);
		}
		Hints(P, Row, Middle, Y + 58.f);
		const FText Tip = BFPhrases::Pick(BFPhrases::Tips(), FMath::FloorToInt32(Time / 9.f));
		P.Text(FText::Format(LOCTEXT("Tip", "Consiglio: {0}"), Tip), Body(12), Middle, Y + 88.f, Muted(), 0.5f);
	}
	else if (View.bOut && View.Screen == FBFMissionView::EScreen::Operator)
	{
		const float Y = Size.Y - 250.f;
		P.Symbol("hud_out", Middle, Y - 26.f, 26.f, Alert(), 0.f, true, 4);
		const FText Line = View.ReturnLeft > 0.f ? FText::Format(LOCTEXT("OutBack", "Torni in gioco tra {0}"), FMath::CeilToInt32(View.ReturnLeft))
			: BFPhrases::Pick(BFPhrases::Consolations(), View.Round + View.Feed.Num() * 3);
		const float Under = Banner(P, LOCTEXT("OutTitle", "SEI FUORI GIOCO"), Line, Alert(), Y, 1.f, 30, true);
		if (View.HasDevices())
		{
			Hints(P, TArray<FHint>({ Devices }), Middle, Under + 8.f);
		}
	}
}

#undef LOCTEXT_NAMESPACE
