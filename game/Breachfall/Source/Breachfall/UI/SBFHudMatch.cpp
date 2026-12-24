// The parts of the mission display about the match: the kills, the objective on the scene, the work of the operator,
// the table on TAB, the end of a round and of the match. What they say is in FBFMissionView.

#include "Game/BFCareer.h"
#include "Player/BFPlayerController.h"
#include "UI/BFRankEmblem.h"
#include "UI/BFStyle.h"
#include "UI/SBFHud.h"
#include "UI/BFHudParts.h"

#define LOCTEXT_NAMESPACE "SBFHudMatch"

using namespace BFStyle;
using namespace BFHudParts;

namespace BFHudMatch
{
	/** The defuser at work: amber. */
	FLinearColor Fuse() { return Hex(0xFFB547); }

	FText Number(int32 Value)
	{
		return Grouped(Value);
	}

	/** "+32", "−24". */
	FText Signed(int32 Value)
	{
		return FText::FromString(Value >= 0 ? FString::Printf(TEXT("+%d"), Value) : FString::Printf(TEXT("\u2212%d"), -Value));
	}
}

using namespace BFHudMatch;

// ---------------------------------------------------------------------------------------------
// the rounds played, as a row of marks: won (azure) or lost (red), with the side the team was on
// ---------------------------------------------------------------------------------------------
void SBFHud::PaintRounds(const FPainter& P, float Middle, float Y) const
{
	if (View.Rules.IsDeathmatch())
	{
		return;
	}
	const int32 Halves = View.Rules.RoundsPerHalf;
	const int32 Slots = FMath::Max(View.RoundsWon.Num() + (View.bMatchOver ? 0 : 1), FMath::Max(View.Rules.GetMaxRounds(), 1));
	constexpr float Cell = 26.f;
	constexpr float Gap = 6.f;
	const float Whole = Slots * Cell + (Slots - 1) * Gap;
	float X = Middle - 0.5f * Whole;
	for (int32 Index = 0; Index < Slots; ++Index)
	{
		const bool bPlayed = View.RoundsWon.IsValidIndex(Index);
		const bool bNow = !bPlayed && Index == View.RoundsWon.Num() && !View.bMatchOver;
		if (bPlayed)
		{
			const FLinearColor Tint = View.RoundsWon[Index] ? Accent() : Alert();
			P.Cut(X, Y, Cell, Cell, 6.f, Tint.CopyWithNewOpacity(0.9f));
			P.Symbol(View.RoundSides[Index] == EBFSide::Attack ? "side_attack" : "role_defense", X + 0.5f * Cell, Y + 0.5f * Cell, 15.f,
				View.RoundsWon[Index] ? OnAccent() : Ink());
		}
		else
		{
			P.Cut(X, Y, Cell, Cell, 6.f, Board(0.6f), bNow ? Ink().CopyWithNewOpacity(0.6f) : Edge());
		}
		// the change of side after the first half, and the overtime (or the deciding round) after the second
		if (Halves > 0 && Index < Slots - 1 && (Index == Halves - 1 || Index == 2 * Halves - 1))
		{
			P.Box(X + Cell + 0.5f * Gap - 0.5f, Y - 3.f, 1.f, Cell + 6.f, Muted().CopyWithNewOpacity(0.6f), 1);
		}
		X += Cell + Gap;
	}
}

// ---------------------------------------------------------------------------------------------
// top right: who took out whom
// ---------------------------------------------------------------------------------------------
void SBFHud::PaintFeed(const FPainter& P, const FVector2f& Size) const
{
	if (!View.bMission)
	{
		return;
	}
	constexpr float Height = 30.f;
	constexpr float Life = 9.f;
	const FSlateFontInfo Face = Strong(13);
	float Y = 0.f;
	int32 Shown = 0;
	const FBFTeamCell* Own = View.Team.FindByPredicate([](const FBFTeamCell& One) { return One.bPlayer; });
	const FName Me = Own ? Own->Callsign : NAME_None;
	for (int32 Index = View.Feed.Num() - 1; Index >= 0 && Shown < 5; --Index)
	{
		const FBFFeedLine& Line = View.Feed[Index];
		const float Age = static_cast<float>(View.Now - Line.Time);
		if (Age > Life)
		{
			break;
		}
		const float Alpha = Envelope(Age, Life, 0.18f, 1.2f);
		const FPainter Q = P.Faded(Alpha);
		const FText Killer = Line.Killer.IsNone() ? LOCTEXT("Nobody", "—") : FText::FromName(Line.Killer);
		const FText Victim = FText::FromName(Line.Victim);
		const float KillerW = FPainter::Measure(Killer, Face).X;
		const float VictimW = FPainter::Measure(Victim, Face).X;
		const float Width = KillerW + VictimW + 70.f;
		const float X = Size.X - Width;
		const bool bMine = !Me.IsNone() && (Line.Killer == Me || Line.Victim == Me);
		Q.Cut(X, Y, Width, Height, 7.f, bMine ? Hex(0x12303F, 0.88f) : Board(0.8f), bMine ? Accent().CopyWithNewOpacity(0.55f) : Edge());
		const FLinearColor KillerTint = Line.bComrade ? Alert() : Line.KillerTeam == View.MyTeam ? Ink() : Enemy();
		const FLinearColor VictimTint = Line.VictimTeam == View.MyTeam ? Ink() : Enemy();
		Q.Box(X, Y, 3.f, Height, Line.KillerTeam == View.MyTeam ? Accent() : Alert(), 2);
		Q.Text(Killer, Face, X + 14.f, Y + 6.f, KillerTint);
		Q.Symbol(Line.bHead ? "ico_target" : "ico_close", X + 14.f + KillerW + 21.f, Y + 0.5f * Height, Line.bHead ? 17.f : 13.f,
			Line.bComrade ? Alert() : Line.bHead ? Fuse() : Soft());
		Q.Text(Victim, Face, X + KillerW + 56.f, Y + 6.f, VictimTint);
		Y += Height + 5.f;
		++Shown;
	}
}

// ---------------------------------------------------------------------------------------------
// on the scene: the bombs of the site and the defuser
// ---------------------------------------------------------------------------------------------
void SBFHud::PaintObjective(const FPainter& P, const FVector2f& Size) const
{
	if (!View.bMission || View.Phase == EBFPhase::Ended || View.Phase == EBFPhase::Picking || View.Phase == EBFPhase::Banning)
	{
		return;
	}
	for (const FObjectiveSpot& Spot : ObjectiveSpots)
	{
		if (!Spot.bInView)
		{
			continue;
		}
		// close up it gets out of the way of the aim
		const float Near = FMath::GetMappedRangeValueClamped(FVector2f(1.5f, 4.f), FVector2f(0.35f, 1.f), Spot.Metres);
		const FPainter Q = P.Faded(Near);
		const FLinearColor Tint = Spot.bHot ? FMath::Lerp(Fuse(), Ink(), 0.4f * Pulse(Time, 0.8f)) : Spot.bDefuser ? Accent() : Ink();
		const float X = FMath::RoundToFloat(Spot.Where.X);
		const float Y = FMath::RoundToFloat(Spot.Where.Y);
		if (Spot.bDefuser)
		{
			Q.Arc(X, Y, 13.f, 0.f, 360.f, Hex(0x05080B, 0.6f), 5.f, 1);
			Q.Arc(X, Y, 13.f, 0.f, 360.f, Tint, 2.f, 2);
			Q.Symbol("ico_target", X, Y, 16.f, Tint, 0.f, true);
		}
		else
		{
			constexpr float R = 15.f;
			const TArray<FVector2f> Diamond = { FVector2f(X, Y - R), FVector2f(X + R, Y), FVector2f(X, Y + R), FVector2f(X - R, Y) };
			Q.Shape(Diamond, Board(0.82f), 1);
			Q.Line({ Diamond[0], Diamond[1], Diamond[2], Diamond[3], Diamond[0] }, Tint, 2.f, 2);
			if (Spot.Symbol.IsNone())
			{
				Q.Text(Spot.Letter, Heading(17, 0), X, Y - 11.f, Tint, 0.5f);
			}
			else
			{
				Q.Symbol(Spot.Symbol, X, Y, 15.f, Tint, 0.f, true);
			}
		}
		const FText Metres = FText::Format(LOCTEXT("Metres", "{0} m"), FText::AsNumber(FMath::RoundToInt32(Spot.Metres)));
		Q.Text(Metres, Mono(11), X, Y + 19.f, Soft(), 0.5f);
	}
}

// ---------------------------------------------------------------------------------------------
// under the crosshair: the interaction key held down
// ---------------------------------------------------------------------------------------------
void SBFHud::PaintWork(const FPainter& P, const FVector2f& Size) const
{
	if (!View.bWorking || View.Screen != FBFMissionView::EScreen::Operator)
	{
		return;
	}
	const float W = Size.X;
	constexpr float H = 54.f;
	P.Cut(0.f, 0.f, W, H, 9.f, Board(0.86f), Edge());
	const float KeyW = P.Key(LOCTEXT("KeyInteract", "F"), 12.f, 9.f);
	P.Text(View.WorkText, Strong(13), 24.f + KeyW, 9.f, Ink());
	const FText Percent = FText::FromString(FString::Printf(TEXT("%d%%"), FMath::FloorToInt32(View.WorkProgress * 100.f)));
	P.Text(Percent, Mono(13), W - 12.f, 9.f, Soft(), 1.f);
	P.Box(12.f, H - 13.f, W - 24.f, 4.f, Hex(0xCFE6F7, 0.14f), 1);
	P.Box(12.f, H - 13.f, (W - 24.f) * View.WorkProgress, 4.f, Accent(), 2);
}

// ---------------------------------------------------------------------------------------------
// TAB: the table of the match
// ---------------------------------------------------------------------------------------------
void SBFHud::PaintScoreboard(const FPainter& P, const FVector2f& Size) const
{
	const ABFPlayerController* Player = GetPlayer();
	if (!View.bMission || !Player || !Player->IsScoreboardOpen() || View.Phase == EBFPhase::Ended)
	{
		return;
	}
	const float Middle = 0.5f * Size.X;
	constexpr float Width = 940.f;
	const float Left = Middle - 0.5f * Width;
	float Y = 150.f;
	const int32 Lines = View.Rows.Num();
	const float Height = 210.f + Lines * 44.f + 60.f;
	P.Box(0.f, 0.f, Size.X, Size.Y, Hex(0x05080B, 0.35f));
	P.Cut(Left, Y, Width, Height, 20.f, Board(0.94f), Edge(), 20.f);

	// the head: the round, the score, the rounds played
	const FText Goal = View.Rules.bHeadshotsOnly ? LOCTEXT("GoalHeads", "SOLO TESTA") : BFMatch::ObjectiveName(View.Rules.Objective);
	P.Text(FText::Format(LOCTEXT("ModeLine", "{0}  ·  {1}"), BFMatch::ModeName(View.Rules.Mode), Goal), Caption(11, 200), Left + 32.f, Y + 24.f, Accent());
	P.Text(View.GetRoundName(), Caption(11, 200), Left + Width - 32.f, Y + 24.f, Muted(), 1.f);
	P.Text(Number(View.MyScore), Heading(54, 0), Middle - 46.f, Y + 34.f, Accent(), 1.f);
	P.Text(INVTEXT("–"), Heading(40, 0), Middle, Y + 42.f, Muted(), 0.5f);
	P.Text(Number(View.TheirScore), Heading(54, 0), Middle + 46.f, Y + 34.f, Enemy(), 0.f);
	P.Text(LOCTEXT("Us", "LA TUA SQUADRA"), Caption(11, 160), Middle - 120.f, Y + 58.f, Soft(), 1.f);
	P.Text(LOCTEXT("Them", "AVVERSARI"), Caption(11, 160), Middle + 120.f, Y + 58.f, Soft(), 0.f);
	PaintRounds(P, Middle, Y + 112.f);
	Y += 162.f;

	// the columns
	const float Name = Left + 92.f;
	const float ColKills = Left + Width - 250.f;
	const float ColDeaths = ColKills + 70.f;
	const float ColAssists = ColDeaths + 70.f;
	P.Text(LOCTEXT("ColOperator", "OPERATORE"), Caption(10, 160), Name, Y, Muted());
	P.Text(LOCTEXT("ColKills", "UCC."), Caption(10, 160), ColKills, Y, Muted(), 0.5f);
	P.Text(LOCTEXT("ColDeaths", "MORTI"), Caption(10, 160), ColDeaths, Y, Muted(), 0.5f);
	P.Text(LOCTEXT("ColAssists", "ASSIST"), Caption(10, 160), ColAssists, Y, Muted(), 0.5f);
	Y += 24.f;
	for (int32 Pass = 0; Pass < 2; ++Pass)
	{
		const bool bOurs = Pass == 0;
		for (const FBFScoreRow& Row : View.Rows)
		{
			if ((Row.Team == View.MyTeam) != bOurs)
			{
				continue;
			}
			const FLinearColor Tint = bOurs ? Accent() : Alert();
			P.Box(Left + 24.f, Y, Width - 48.f, 40.f, Row.bPlayer ? Hex(0x12303F, 0.9f) : Hex(0xCFE6F7, 0.04f));
			P.Box(Left + 24.f, Y, 3.f, 40.f, Tint, 1);
			Badge(P, Row.Callsign, Left + 62.f, Y + 20.f, 28.f, Row.bOut ? Faint() : bOurs ? Ink() : Enemy());
			const float NameW = P.Text(FText::FromName(Row.Callsign), Heading(19, 30), Name, Y + 8.f, Row.bOut ? Muted() : Ink());
			const FText Who = Row.bPlayer ? LOCTEXT("You", "TU") : Row.bBot ? LOCTEXT("Bot", "BOT") : FText::GetEmpty();
			float After = Name + NameW + 12.f;
			if (!Who.IsEmpty())
			{
				After += P.Text(Who, Caption(9, 140), After, Y + 14.f, Muted()) + 12.f;
			}
			if (Row.bCarrier)
			{
				P.Symbol("ico_target", After + 8.f, Y + 20.f, 15.f, Accent());
				P.Text(LOCTEXT("Carrier", "DISINNESCATORE"), Caption(9, 120), After + 22.f, Y + 14.f, Accent());
			}
			if (Row.bOut)
			{
				P.Symbol("hud_out", ColKills - 70.f, Y + 20.f, 18.f, Alert());
			}
			P.Text(Number(Row.Kills), Mono(16), ColKills, Y + 10.f, Ink(), 0.5f);
			P.Text(Number(Row.Deaths), Mono(16), ColDeaths, Y + 10.f, Soft(), 0.5f);
			P.Text(Number(Row.Assists), Mono(16), ColAssists, Y + 10.f, Soft(), 0.5f);
			Y += 44.f;
		}
		Y += bOurs ? 8.f : 0.f;
	}

	// the foot: the objective
	Y += 10.f;
	if (!View.SiteName.IsEmpty() && View.bSiteFound)
	{
		P.Symbol("ico_target", Left + 42.f, Y + 10.f, 16.f, Accent());
		P.Text(FText::Format(LOCTEXT("Objective", "OBIETTIVO  {0}"), View.SiteName), Caption(11, 140), Left + 60.f, Y + 3.f, Soft());
	}
	if (View.Side == EBFSide::Defense)
	{
		P.Text(FText::Format(LOCTEXT("Reinforcements", "RINFORZI DELLA SQUADRA  {0}"), View.Reinforcements), Caption(11, 140), Left + Width - 32.f, Y + 3.f, Soft(), 1.f);
	}
}

// ---------------------------------------------------------------------------------------------
// between two rounds
// ---------------------------------------------------------------------------------------------
void SBFHud::PaintRoundOver(const FPainter& P, const FVector2f& Size) const
{
	const float Shown = FMath::SmoothStep(0.15f, 0.7f, View.PhaseAge);
	const FPainter Q = P.Faded(Shown);
	const float Middle = 0.5f * Size.X;
	const float Y = 0.5f * Size.Y - 170.f;
	const FLinearColor Tint = View.bRoundWon ? Accent() : Alert();
	Q.Band(Middle - 700.f, Y - 20.f, 1400.f, 330.f, 0.7f);
	Q.Text(View.GetRoundName(), Caption(13, 220), Middle, Y, Muted(), 0.5f);
	const FSlateFontInfo Face = Heading(46, 160);
	const FText Title = View.GetRoundTitle();
	const FVector2f Word = FPainter::Measure(Title, Face);
	Q.Text(Title, Face, Middle, Y + 22.f, Ink(), 0.5f);
	const float Line = 190.f * FMath::SmoothStep(0.3f, 1.f, View.PhaseAge);
	const float Half = 0.5f * Word.X + 26.f;
	Q.Box(Middle - Half - Line, Y + 22.f + 0.54f * Word.Y, Line, 2.f, Tint, 1);
	Q.Box(Middle + Half, Y + 22.f + 0.54f * Word.Y, Line, 2.f, Tint, 1);
	Q.Text(View.GetRoundText(), Body(16), Middle, Y + 26.f + Word.Y, Soft(), 0.5f);

	if (View.bScored)
	{
		const float ScoreY = Y + Word.Y + 64.f;
		Q.Text(Number(View.MyScore), Heading(48, 0), Middle - 40.f, ScoreY, Accent(), 1.f);
		Q.Text(INVTEXT("–"), Heading(36, 0), Middle, ScoreY + 7.f, Muted(), 0.5f);
		Q.Text(Number(View.TheirScore), Heading(48, 0), Middle + 40.f, ScoreY, Enemy(), 0.f);
		PaintRounds(Q, Middle, ScoreY + 70.f);
		// what comes next
		FText Next;
		if (View.bMyMatchPoint && View.bTheirMatchPoint)
		{
			Next = LOCTEXT("BothMatchPoint", "PROSSIMO ROUND DECISIVO");
		}
		else if (View.bMyMatchPoint)
		{
			Next = LOCTEXT("MyMatchPoint", "MATCH POINT PER LA TUA SQUADRA");
		}
		else if (View.bTheirMatchPoint)
		{
			Next = LOCTEXT("TheirMatchPoint", "MATCH POINT PER GLI AVVERSARI");
		}
		const FText Side = View.NextSide != View.Side
			? FText::Format(LOCTEXT("SwapSides", "CAMBIO DI LATO: ORA {0}"), View.NextSide == EBFSide::Attack ? LOCTEXT("NowAttack", "ATTACCHI") : LOCTEXT("NowDefend", "DIFENDI"))
			: FText::Format(LOCTEXT("SameSide", "PROSSIMO ROUND IN {0}"), BFMatch::SideName(View.NextSide));
		const float NextY = ScoreY + 112.f;
		Q.Text(Side, Caption(13, 170), Middle, NextY, View.NextSide != View.Side ? Accent() : Soft(), 0.5f);
		if (!Next.IsEmpty())
		{
			Q.Text(Next, Caption(13, 170), Middle, NextY + 24.f, View.bMyMatchPoint ? Ready() : Alert(), 0.5f);
		}
	}
}

// ---------------------------------------------------------------------------------------------
// the end of the match
// ---------------------------------------------------------------------------------------------
void SBFHud::PaintEnded(const FPainter& P, const FVector2f& Size) const
{
	const ABFPlayerController* Player = GetPlayer();
	const float Shown = FMath::SmoothStep(0.5f, 1.2f, View.PhaseAge);
	const FPainter Q = P.Faded(Shown);
	const bool bWon = View.bScored ? View.bMatchWon : View.HasWon();
	const FLinearColor Tint = bWon ? Accent() : Alert();
	const float Middle = 0.5f * Size.X;
	const bool bCareer = View.bRanked && Player && Player->HasCareerResult();
	const bool bRounds = View.bScored && !View.Rules.IsDeathmatch();
	const float Height = View.bScored ? (bCareer ? 520.f : bRounds ? 380.f : 300.f) : 240.f;
	float Y = 0.5f * Size.Y - 0.5f * Height;
	Q.Box(0.f, 0.f, Size.X, Size.Y, Hex(0x05080B, 0.55f));
	Q.Cut(Middle - 450.f, Y, 900.f, Height, 22.f, Board(0.9f), Edge(), 22.f);
	Q.Symbol(View.Side == EBFSide::Attack ? "side_attack" : "role_defense", Middle, Y + 40.f, 38.f, Tint, 0.f, false, 4);

	const FSlateFontInfo Face = Heading(46, 160);
	const FText Title = View.GetEndTitle();
	const FVector2f Word = FPainter::Measure(Title, Face);
	Q.Text(Title, Face, Middle, Y + 64.f, Ink(), 0.5f);
	const float Line = 190.f * FMath::SmoothStep(0.8f, 1.6f, View.PhaseAge);
	const float Half = 0.5f * Word.X + 26.f;
	Q.Box(Middle - Half - Line, Y + 64.f + 0.54f * Word.Y, Line, 2.f, Tint, 1);
	Q.Box(Middle + Half, Y + 64.f + 0.54f * Word.Y, Line, 2.f, Tint, 1);
	Y += 64.f + Word.Y;
	if (View.bScored)
	{
		Q.Text(Number(View.MyScore), Heading(52, 0), Middle - 42.f, Y + 4.f, Accent(), 1.f);
		Q.Text(INVTEXT("–"), Heading(38, 0), Middle, Y + 12.f, Muted(), 0.5f);
		Q.Text(Number(View.TheirScore), Heading(52, 0), Middle + 42.f, Y + 4.f, Enemy(), 0.f);
		Q.Text(BFMatch::EndName(View.RoundEnd), Body(14), Middle, Y + 70.f, Soft(), 0.5f);
		PaintRounds(Q, Middle, Y + 100.f);
		Y += bRounds ? 150.f : 110.f;
	}
	else
	{
		Q.Text(View.GetEndText(), Body(15), Middle, Y + 4.f, Soft(), 0.5f);
		Y += 40.f;
	}

	if (bCareer)
	{
		// the rank: before and after the points of this match
		const int32 Before = Player->GetCareerBefore();
		const int32 After = Before + Player->GetCareerChange();
		const FBFRank Old = UBFCareer::RankOf(Before);
		const FBFRank Rank = UBFCareer::RankOf(After);
		const float Grow = FMath::SmoothStep(1.4f, 2.6f, View.PhaseAge);
		const int32 Points = FMath::RoundToInt32(FMath::Lerp(static_cast<float>(Before), static_cast<float>(After), Grow));
		const FBFRank Now = UBFCareer::RankOf(Points);
		Q.Box(Middle - 400.f, Y, 800.f, 1.f, Edge(), 1);
		Y += 22.f;
		BFRankEmblem::Paint(Q, Now.Tier, Middle - 300.f, Y + 56.f, 104.f);
		const bool bPlacement = Player->WasPlacement();
		// during the placement matches the rank stays hidden; it appears at the end of the last one
		const bool bHidden = bPlacement && Player->GetCareerPlacement() < UBFCareer::PlacementMatches;
		const FText RankName = bHidden ? LOCTEXT("Placing", "PIAZZAMENTO") : Now.GetFullName();
		Q.Text(RankName, Heading(30, 60), Middle - 228.f, Y + 18.f, BFRankEmblem::TierColor(Now.Tier));
		if (bPlacement)
		{
			Q.Text(FText::Format(LOCTEXT("PlacementCount", "PARTITE DI PIAZZAMENTO {0} DI {1} · I PUNTI CONTANO DOPPIO"), Player->GetCareerPlacement(), UBFCareer::PlacementMatches),
				Caption(10, 140), Middle - 227.f, Y + 58.f, Muted());
		}
		else
		{
			const FText Next = Now.Next < 0 ? LOCTEXT("Top", "GRADO MASSIMO")
				: FText::Format(LOCTEXT("ToNext", "{0} PUNTI AL PROSSIMO GRADO"), Grouped(Now.Next - Points));
			Q.Text(Next, Caption(10, 140), Middle - 227.f, Y + 58.f, Muted());
		}
		// the bar of the division
		const float BarX = Middle - 227.f;
		const float BarW = 460.f;
		Q.Box(BarX, Y + 82.f, BarW, 6.f, Hex(0xCFE6F7, 0.12f), 1);
		Q.Box(BarX, Y + 82.f, BarW * Now.GetProgress(Points), 6.f, BFRankEmblem::TierColor(Now.Tier), 2);
		Q.Text(Number(Points), Mono(13), BarX + BarW, Y + 94.f, Soft(), 1.f);
		// the points of the match
		const int32 Change = Player->GetCareerChange();
		Q.Text(Signed(Change), Heading(44, 0), Middle + 380.f, Y + 12.f, Change >= 0 ? Ready() : Alert(), 1.f);
		Q.Text(LOCTEXT("Points", "PUNTI"), Caption(11, 180), Middle + 380.f, Y + 66.f, Muted(), 1.f);
		if (bPlacement && !bHidden)
		{
			Q.Text(LOCTEXT("Placed", "GRADO ASSEGNATO"), Caption(11, 200), Middle - 227.f, Y - 6.f, Accent());
		}
		else if (!bPlacement && (Rank.Tier != Old.Tier || Rank.Division != Old.Division))
		{
			const bool bUp = After > Before;
			Q.Text(bUp ? LOCTEXT("Promoted", "PROMOSSO") : LOCTEXT("Demoted", "RETROCESSO"), Caption(11, 200), Middle - 227.f, Y - 6.f,
				bUp ? Ready() : Alert());
		}
		Y += 128.f;
	}
	Hints(Q, TArray<FHint>({ { { LOCTEXT("KeyEnter", "INVIO") }, LOCTEXT("Again", "GIOCA ANCORA") }, { { LOCTEXT("KeyPause", "ESC") }, LOCTEXT("Menu", "MENU") } }),
		Middle, Y + 12.f);
}

#undef LOCTEXT_NAMESPACE
