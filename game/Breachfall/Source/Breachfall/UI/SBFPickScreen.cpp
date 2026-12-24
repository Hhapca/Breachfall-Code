#include "UI/SBFPickScreen.h"

#include "Comms/BFPhrases.h"
#include "EngineUtils.h"
#include "Framework/Application/SlateApplication.h"
#include "Game/BFGameMode.h"
#include "Game/BFMatchState.h"
#include "Game/BFOperators.h"
#include "Game/BFPlayerState.h"
#include "Player/BFPlayerController.h"
#include "Weapons/BFWeaponCatalog.h"
#include "UI/BFMissionView.h"
#include "UI/BFStyle.h"
#include "World/BFBomb.h"
#include "World/BFMapInfo.h"

#define LOCTEXT_NAMESPACE "SBFPickScreen"

using namespace BFStyle;

namespace BFPick
{
	FLinearColor Board(float Alpha = 0.86f) { return Hex(0x0B1117, Alpha); }
	FLinearColor Edge() { return Hex(0xCFE6F7, 0.16f); }
	FLinearColor Soft() { return Hex(0xC3CED8); }

	/** "SE", "NO": where a wind blows from, from its bearing. */
	FText FromWhere(float Bearing)
	{
		static const TCHAR* Names[] = { TEXT("NORD"), TEXT("NORD-EST"), TEXT("EST"), TEXT("SUD-EST"), TEXT("SUD"), TEXT("SUD-OVEST"), TEXT("OVEST"), TEXT("NORD-OVEST") };
		const int32 Index = FMath::RoundToInt32(FRotator::ClampAxis(Bearing) / 45.f) % 8;
		return FText::FromString(Names[Index]);
	}

	void Badge(const FPainter& P, FName Callsign, float X, float Y, float Size, const FLinearColor& Color)
	{
		P.Symbol("wind_ring", X, Y, Size, Color);
		P.Symbol("wind_needle", X, Y, Size, Color, WindBearing(FText::FromName(Callsign)));
	}
}

using namespace BFPick;

TArray<TPair<FName, FBox2D>> SBFPickScreen::GetRooms()
{
	return {
		{ TEXT("SOGGIORNO"), FBox2D(FVector2D(22.0, -578.0), FVector2D(620.0, 144.0)) },
		{ TEXT("STUDIO"), FBox2D(FVector2D(632.0, -578.0), FVector2D(978.0, 144.0)) },
		{ TEXT("LAVANDERIA"), FBox2D(FVector2D(22.0, 156.0), FVector2D(460.0, 578.0)) },
		{ TEXT("CUCINA"), FBox2D(FVector2D(472.0, 156.0), FVector2D(978.0, 578.0)) }
	};
}

TArray<FVector2D> SBFPickScreen::GetEntryPoints()
{
	return { FVector2D(-720.0, -350.0), FVector2D(-690.0, 745.0), FVector2D(1540.0, -230.0) };
}

void SBFPickScreen::Construct(const FArguments& InArgs)
{
	Owner = InArgs._Owner;
	Opened = FSlateApplication::Get().GetCurrentTime();
}

// ---------------------------------------------------------------------------------------------
// what the keys and the mouse do
// ---------------------------------------------------------------------------------------------
void SBFPickScreen::Do(EAction Action, int32 Index)
{
	ABFPlayerController* Player = Owner.Get();
	const ABFPlayerState* Me = Player ? Player->GetPlayerState<ABFPlayerState>() : nullptr;
	if (!Me)
	{
		return;
	}
	switch (Action)
	{
	case EAction::Operator:
	{
		const TArray<FName> Names = ABFGameMode::GetOperators(Me->GetSide());
		if (Names.IsValidIndex(Index))
		{
			Player->PickOperator(Names[Index]);
		}
		break;
	}
	case EAction::Weapon: Player->PickWeapon(Index); break;
	case EAction::Site: Player->PickSite(Index); break;
	case EAction::Entry: Player->PickEntry(Index); break;
	case EAction::Carry: Player->PickCarrier(); break;
	case EAction::Ready:
		if (const ABFMatchState* Match = ABFMatchState::Get(Player); Match && Match->GetPhase() == EBFPhase::Banning)
		{
			Player->PickBan(Match->GetBanVote(Me->GetTeam()), true); // the vote as it is, confirmed
		}
		else
		{
			Player->PickReady();
		}
		break;
	case EAction::Ban:
		if (const ABFMatchState* Match = ABFMatchState::Get(Player))
		{
			const TArray<FName> Names = BFOperators::Specialists(Match->GetBanSide(Me->GetTeam()));
			Player->PickBan(Names.IsValidIndex(Index) ? Names[Index] : NAME_None, false);
		}
		break;
	}
}

void SBFPickScreen::Step(EAction Action, int32 Delta)
{
	const ABFPlayerController* Player = Owner.Get();
	const ABFPlayerState* Me = Player ? Player->GetPlayerState<ABFPlayerState>() : nullptr;
	const ABFMatchState* Match = Player ? ABFMatchState::Get(Player) : nullptr;
	if (!Me || !Match)
	{
		return;
	}
	if (Action == EAction::Ban)
	{
		// the operators of the other side, then "no ban"
		const TArray<FName> Names = BFOperators::Specialists(Match->GetBanSide(Me->GetTeam()));
		const int32 Count = Names.Num() + 1;
		const FName Vote = Match->GetBanVote(Me->GetTeam());
		const int32 Now = Vote.IsNone() ? (Delta > 0 ? Names.Num() : 0) : Names.IndexOfByKey(Vote);
		Do(Action, (Now + Delta + Count) % Count);
		return;
	}
	if (Action == EAction::Operator)
	{
		// the next operator the team can play (banned and spent ones are skipped)
		const TArray<FName> Names = ABFGameMode::GetOperators(Me->GetSide());
		int32 Next = FMath::Max(0, Names.IndexOfByKey(BFOperators::Base(Me->GetCallsign())));
		for (int32 Try = 0; Try < Names.Num(); ++Try)
		{
			Next = (Next + Delta + Names.Num()) % Names.Num();
			if (Match->IsOperatorAvailable(Me->GetTeam(), Names[Next]))
			{
				Do(Action, Next);
				return;
			}
		}
	}
	else if (Me->GetSide() == EBFSide::Defense)
	{
		const int32 Count = Match->GetObjectiveCount();
		if (Count <= 0)
		{
			return;
		}
		int32 Site = Match->GetSite() == INDEX_NONE ? (Delta > 0 ? -1 : 0) : Match->GetSite();
		for (int32 Try = 0; Try < Count; ++Try)
		{
			Site = (Site + Delta + Count) % Count;
			if (!Match->IsSiteClosed(Me->GetTeam(), Site))
			{
				Do(EAction::Site, Site);
				return;
			}
		}
	}
	else
	{
		const int32 Count = ABFGameMode::GetEntries().Num();
		Do(EAction::Entry, (Me->GetEntry() + Delta + Count) % Count);
	}
}

FReply SBFPickScreen::OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent)
{
	const FKey Key = InKeyEvent.GetKey();
	const ABFMatchState* Match = Owner.IsValid() ? ABFMatchState::Get(Owner.Get()) : nullptr;
	if (Match && Match->GetPhase() == EBFPhase::Banning)
	{
		if (Key == EKeys::Left || Key == EKeys::A || Key == EKeys::Gamepad_DPad_Left)
		{
			Step(EAction::Ban, -1);
			return FReply::Handled();
		}
		if (Key == EKeys::Right || Key == EKeys::D || Key == EKeys::Gamepad_DPad_Right)
		{
			Step(EAction::Ban, 1);
			return FReply::Handled();
		}
		if (Key == EKeys::Delete || Key == EKeys::BackSpace || Key == EKeys::Gamepad_FaceButton_Left)
		{
			Do(EAction::Ban, INDEX_NONE);
			return FReply::Handled();
		}
		if (Key == EKeys::Up || Key == EKeys::Down || Key == EKeys::W || Key == EKeys::S || Key == EKeys::SpaceBar)
		{
			return FReply::Handled(); // nothing else to choose before the bans are over
		}
	}
	if (Key == EKeys::Left || Key == EKeys::A || Key == EKeys::Gamepad_DPad_Left)
	{
		Step(EAction::Operator, -1);
	}
	else if (Key == EKeys::Right || Key == EKeys::D || Key == EKeys::Gamepad_DPad_Right)
	{
		Step(EAction::Operator, 1);
	}
	else if (Key == EKeys::Up || Key == EKeys::W || Key == EKeys::Gamepad_DPad_Up)
	{
		Step(EAction::Site, -1);
	}
	else if (Key == EKeys::Down || Key == EKeys::S || Key == EKeys::Gamepad_DPad_Down)
	{
		Step(EAction::Site, 1);
	}
	else if (Key == EKeys::One || Key == EKeys::Two || Key == EKeys::Three)
	{
		Do(EAction::Weapon, Key == EKeys::One ? 0 : Key == EKeys::Two ? 1 : 2);
	}
	else if (Key == EKeys::SpaceBar || Key == EKeys::Gamepad_FaceButton_Top)
	{
		Do(EAction::Carry, 0);
	}
	else if (Key == EKeys::Enter || Key == EKeys::Gamepad_FaceButton_Bottom)
	{
		Do(EAction::Ready, 0);
	}
	else if (Key == EKeys::Escape || Key == EKeys::P || Key == EKeys::Gamepad_Special_Right)
	{
		if (ABFPlayerController* Player = Owner.Get())
		{
			Player->TogglePauseMenu();
		}
	}
	else
	{
		return FReply::Unhandled();
	}
	return FReply::Handled();
}

FReply SBFPickScreen::OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	const FVector2f At = FVector2f(MyGeometry.AbsoluteToLocal(MouseEvent.GetScreenSpacePosition()));
	for (const FZone& Zone : Zones)
	{
		if (Zone.Area.IsInside(At))
		{
			Do(Zone.Action, Zone.Index);
			return FReply::Handled().SetUserFocus(SharedThis(this), EFocusCause::Mouse);
		}
	}
	return FReply::Handled().SetUserFocus(SharedThis(this), EFocusCause::Mouse);
}

FReply SBFPickScreen::OnMouseMove(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	const FVector2f At = FVector2f(MyGeometry.AbsoluteToLocal(MouseEvent.GetScreenSpacePosition()));
	Hovered = Zones.IndexOfByPredicate([At](const FZone& Zone) { return Zone.Area.IsInside(At); });
	return FReply::Unhandled();
}

// ---------------------------------------------------------------------------------------------
// drawing
// ---------------------------------------------------------------------------------------------
void SBFPickScreen::PaintStorey(const FPainter& P, const FBox2f& Area, const ABFMapInfo& Map) const
{
	const ABFPlayerController* Player = Owner.Get();
	const ABFMatchState* Match = Player ? ABFMatchState::Get(Player) : nullptr;
	const ABFPlayerState* Me = Player ? Player->GetPlayerState<ABFPlayerState>() : nullptr;
	if (!Match || !Me || Map.Floors.IsEmpty())
	{
		return;
	}
	// the defence sees the storey of its objective, lit; the attack, which does not know it, one storey after the other
	const bool bDefense = Me->GetSide() == EBFSide::Defense;
	const TArray<FName> Lit = bDefense && Match->GetSite() != INDEX_NONE ? Match->GetObjectiveRooms() : TArray<FName>();
	const FBFMapRoom* First = Lit.IsEmpty() ? nullptr : Map.FindRoom(Lit[0]);
	const int32 Storey = First ? First->Floor : static_cast<int32>((FSlateApplication::Get().GetCurrentTime() - Opened) / 3.5) % Map.Floors.Num();
	const FBox2D House = Map.GetPlanBox();
	const FBox2D World = bDefense ? House : House.ExpandBy(0.12 * House.GetSize().GetMax());
	const float Scale = FMath::Min(Area.GetSize().X / static_cast<float>(World.GetSize().Y), Area.GetSize().Y / static_cast<float>(World.GetSize().X));
	const FVector2f Middle = Area.GetCenter();
	const FVector2D WorldMiddle = World.GetCenter();
	// north (+X of the map) up, east (+Y) to the right
	const auto At = [&](const FVector2D& Where)
	{
		return Middle + FVector2f(static_cast<float>(Where.Y - WorldMiddle.Y), -static_cast<float>(Where.X - WorldMiddle.X)) * Scale;
	};
	const bool bBombs = Match->GetRules().Objective == EBFObjective::Bomb;
	for (const FBFMapRoom& Room : Map.Rooms)
	{
		if (Room.Floor != Storey || Room.Outline.Num() < 3)
		{
			continue;
		}
		const bool bLit = Lit.Contains(Room.Id) && Lit.Num() < 4;
		TArray<FVector2f> Corners;
		for (const FVector2D& Corner : Room.Outline)
		{
			Corners.Add(At(Corner));
		}
		P.Shape(Corners, bLit ? Hex(0x14506E, 0.95f) : Hex(0x1A222A, 0.95f), 0);
		Corners.Add(FVector2f(Corners[0]));
		P.Line(Corners, bLit ? Accent() : Hex(0xCFE6F7, 0.30f), bLit ? 1.6f : 1.f);
	}
	for (const FBFMapRoom& Room : Map.Rooms)
	{
		if (Room.Floor != Storey || Room.Outline.Num() < 3)
		{
			continue;
		}
		const bool bLit = Lit.Contains(Room.Id) && Lit.Num() < 4;
		const FVector2f Centre = At(FVector2D(Map.MiddleOf(Room)));
		const FSlateFontInfo Face = Caption(7, 20);
		// a name only where it fits: the small rooms keep quiet
		if (bLit || FPainter::Measure(Room.Label, Face).X < static_cast<float>(Room.GetBox().GetSize().Y) * Scale - 2.f)
		{
			P.Text(Room.Label, Face, Centre.X, Centre.Y - 5.f, bLit ? Ink() : Muted(), 0.5f);
		}
		if (bLit && bBombs)
		{
			P.Text(Lit[0] == Room.Id ? LOCTEXT("A", "A") : LOCTEXT("B", "B"), Heading(15, 0), Centre.X, Centre.Y + 4.f, Accent(), 0.5f);
		}
	}
	if (!bDefense)
	{
		// the ways in, at the edge of the plan on their side
		const FBox2D Edge = World.ExpandBy(-0.03 * World.GetSize().GetMax());
		for (int32 Index = 0; Index < Map.Entries.Num(); ++Index)
		{
			const FVector2f Point = At(Edge.GetClosestPointTo(Map.Entries[Index].Place));
			const bool bChosen = Me->GetEntry() == Index;
			P.Symbol("side_attack", Point.X, Point.Y, bChosen ? 24.f : 16.f, bChosen ? Accent() : Muted());
		}
	}
	// which storey, and the others under it
	for (int32 Index = 0; Index < Map.Floors.Num(); ++Index)
	{
		const float Y = Area.Min.Y + 2.f + 15.f * (Map.Floors.Num() - 1 - Index);
		P.Text(Map.Floors[Index], Caption(8, 60), Area.Min.X + 8.f, Y, Index == Storey ? Accent() : Muted().CopyWithNewOpacity(0.55f));
		if (Index == Storey)
		{
			P.Box(Area.Min.X, Y + 1.f, 2.f, 11.f, Accent());
		}
	}
	P.Text(LOCTEXT("North", "N"), Heading(13, 0), Area.Max.X - 14.f, Area.Min.Y + 2.f, Muted(), 0.5f);
	P.Line({ FVector2f(Area.Max.X - 14.f, Area.Min.Y + 34.f), FVector2f(Area.Max.X - 14.f, Area.Min.Y + 20.f) }, Muted(), 2.f);
}

void SBFPickScreen::PaintPlan(const FPainter& P, const FBox2f& Area) const
{
	if (const ABFMapInfo* Map = ABFMapInfo::Current())
	{
		PaintStorey(P, Area, *Map);
		return;
	}
	const ABFPlayerController* Player = Owner.Get();
	const ABFMatchState* Match = Player ? ABFMatchState::Get(Player) : nullptr;
	const ABFPlayerState* Me = Player ? Player->GetPlayerState<ABFPlayerState>() : nullptr;
	if (!Match || !Me)
	{
		return;
	}
	// north (+X of the map) up, east (+Y) to the right; the street at the bottom. The defence sees only the house, larger;
	// the attack the ways in too
	const bool bDefense = Me->GetSide() == EBFSide::Defense;
	const FBox2D World = bDefense ? FBox2D(FVector2D(-200.0, -760.0), FVector2D(1200.0, 760.0)) : FBox2D(FVector2D(-950.0, -900.0), FVector2D(1750.0, 1000.0));
	const float Scale = FMath::Min(Area.GetSize().X / static_cast<float>(World.Max.Y - World.Min.Y), Area.GetSize().Y / static_cast<float>(World.Max.X - World.Min.X));
	const FVector2f Middle = Area.GetCenter();
	const FVector2D WorldMiddle = World.GetCenter();
	auto At = [&](double X, double Y)
	{
		return Middle + FVector2f(static_cast<float>(Y - WorldMiddle.Y), -static_cast<float>(X - WorldMiddle.X)) * Scale;
	};
	auto Rect = [&](const FBox2D& Box, const FLinearColor& Fill, const FLinearColor& Outline)
	{
		const FVector2f A = At(Box.Max.X, Box.Min.Y);
		const FVector2f B = At(Box.Min.X, Box.Max.Y);
		P.Box(A.X, A.Y, B.X - A.X, B.Y - A.Y, Fill);
		if (Outline.A > 0.f)
		{
			P.Line({ A, FVector2f(B.X, A.Y), B, FVector2f(A.X, B.Y), A }, Outline, 1.f);
		}
	};

	// the street, the garden, the house
	if (!bDefense)
	{
		Rect(FBox2D(FVector2D(-950.0, -900.0), FVector2D(-815.0, 1000.0)), Hex(0x1A2026, 0.9f), FLinearColor::Transparent);
	}
	Rect(FBox2D(FVector2D(0.0, -600.0), FVector2D(1000.0, 600.0)), Hex(0x2A323A, 0.95f), Hex(0xCFE6F7, 0.5f));
	// on the small plan of the attack the names of the rooms side by side would touch: a smaller letter
	const FSlateFontInfo RoomFont = Scale < 0.12f ? Caption(7, 30) : Caption(9, 90);
	const bool bBombs = Match->GetRules().Objective == EBFObjective::Bomb;
	const TArray<FName> Lit = bDefense && Match->GetSite() != INDEX_NONE ? Match->GetObjectiveRooms() : TArray<FName>();
	for (const TPair<FName, FBox2D>& Room : GetRooms())
	{
		const bool bLit = Lit.Contains(Room.Key) && Lit.Num() < 4;
		Rect(Room.Value, bLit ? Hex(0x14506E, 0.95f) : Hex(0x161D24, 0.95f), bLit ? Accent() : Hex(0xCFE6F7, 0.22f));
		const FVector2f Centre = At(Room.Value.GetCenter().X, Room.Value.GetCenter().Y);
		P.Text(ABFMatchState::RoomName(Room.Key), RoomFont, Centre.X, Centre.Y - (Scale < 0.12f ? 5.f : 7.f), bLit ? Ink() : Muted(), 0.5f);
		if (bLit && bBombs)
		{
			const bool bA = Lit[0] == Room.Key;
			P.Text(bA ? LOCTEXT("A", "A") : LOCTEXT("B", "B"), Heading(18, 0), Centre.X, Centre.Y + 6.f, Accent(), 0.5f);
		}
	}
	// the ways in: the one chosen in azure
	if (!bDefense)
	{
		const TArray<FVector2D> Entries = GetEntryPoints();
		for (int32 Index = 0; Index < Entries.Num(); ++Index)
		{
			const FVector2f Point = At(Entries[Index].X, Entries[Index].Y);
			const bool bChosen = Me->GetEntry() == Index;
			P.Symbol("side_attack", Point.X, Point.Y, bChosen ? 26.f : 18.f, bChosen ? Accent() : Muted());
			P.Text(ABFGameMode::GetEntries()[Index], Caption(9, 90), Point.X, Point.Y + 14.f, bChosen ? Ink() : Muted(), 0.5f);
		}
	}
	// north
	P.Text(LOCTEXT("North", "N"), Heading(13, 0), Area.Max.X - 14.f, Area.Min.Y + 2.f, Muted(), 0.5f);
	P.Line({ FVector2f(Area.Max.X - 14.f, Area.Min.Y + 34.f), FVector2f(Area.Max.X - 14.f, Area.Min.Y + 20.f) }, Muted(), 2.f);
}

int32 SBFPickScreen::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	Zones.Reset();
	const ABFPlayerController* Player = Owner.Get();
	const ABFMatchState* Match = Player ? ABFMatchState::Get(Player) : nullptr;
	const ABFPlayerState* Me = Player ? Player->GetPlayerState<ABFPlayerState>() : nullptr;
	if (!Match || !Me)
	{
		return LayerId;
	}
	const FPainter P{ OutDrawElements, AllottedGeometry, LayerId, InWidgetStyle.GetColorAndOpacityTint().A };
	const FVector2f Size = FVector2f(AllottedGeometry.GetLocalSize());
	const float Middle = 0.5f * Size.X;
	const bool bAttack = Me->GetSide() == EBFSide::Attack;
	const float Age = static_cast<float>(FSlateApplication::Get().GetCurrentTime() - Opened);
	auto Zone = [this](float X, float Y, float W, float H, EAction Action, int32 Index)
	{
		Zones.Add({ FBox2f(FVector2f(X, Y), FVector2f(X + W, Y + H)), Action, Index });
		return Zones.Num() - 1 == Hovered;
	};

	// the scene behind, darker at the edges
	P.Box(0.f, 0.f, Size.X, Size.Y, Hex(0x05080B, 0.52f));
	P.Fade(0.f, 0.f, Size.X, 260.f, 0.75f, 0.f);
	P.Fade(0.f, Size.Y - 220.f, Size.X, 220.f, 0.f, 0.8f);
	if (Match->GetPhase() == EBFPhase::Banning)
	{
		return PaintBans(P, Size, Match, Me);
	}

	// ---- title, round, score, timer ----
	const int32 MyTeam = Me->GetTeam();
	const FText RoundText = Match->IsOvertime()
		? FText::Format(LOCTEXT("RoundOvertime", "ROUND {0}  ·  SUPPLEMENTARI"), Match->GetRound())
		: FText::Format(LOCTEXT("Round", "ROUND {0}"), Match->GetRound());
	P.Text(RoundText, Caption(13, 220), Middle, 38.f, Accent(), 0.5f);
	P.Text(LOCTEXT("Title", "PREPARA IL ROUND"), Heading(44, 60), Middle, 58.f, Ink(), 0.5f);
	const FText SideText = BFMatch::SideName(Me->GetSide());
	const float SideWidth = FPainter::Measure(SideText, Caption(13, 160)).X;
	P.Symbol(bAttack ? "side_attack" : "role_defense", Middle - 0.5f * SideWidth - 16.f, 129.f, 20.f, Accent());
	P.Text(SideText, Caption(13, 160), Middle + 8.f, 121.f, Soft(), 0.5f);
	if (Match->GetRules().RoundsToWin != 1)
	{
		const FText Score = FText::Format(LOCTEXT("Score", "{0}  –  {1}"), Match->GetScore(MyTeam), Match->GetScore(1 - MyTeam));
		P.Text(Score, Heading(22, 20), Middle, 146.f, Ink(), 0.5f);
	}
	// the clock, top right
	const float Left = Match->GetTimeLeft();
	const bool bHurry = Left <= 5.f;
	P.Cut(Size.X - 64.f - 170.f, 36.f, 170.f, 70.f, 12.f, Board(), Edge(), 12.f);
	P.Text(FBFMissionView::Clock(Left), Mono(30, 0), Size.X - 64.f - 85.f, 42.f, bHurry ? Alert() : Ink(), 0.5f);
	P.Text(LOCTEXT("ToChoose", "PER SCEGLIERE"), Caption(9, 150), Size.X - 64.f - 85.f, 84.f, Muted(), 0.5f);
	const float Line = 146.f * FMath::Clamp(Left / FMath::Max(Match->GetRules().PickSeconds, 1.f), 0.f, 1.f);
	P.Box(Size.X - 64.f - 85.f - 0.5f * Line, 102.f, Line, 2.f, bHurry ? Alert() : Accent(), 1);

	// ---- the team, on the left ----
	float Y = 200.f;
	const float LeftX = 64.f;
	P.Text(LOCTEXT("YourTeam", "LA TUA SQUADRA"), Caption(12, 170), LeftX, Y, Muted());
	Y += 30.f;
	TArray<const ABFPlayerState*> Mates;
	for (const APlayerState* Anyone : Match->PlayerArray)
	{
		const ABFPlayerState* State = Cast<ABFPlayerState>(Anyone);
		if (State && State->GetTeam() == MyTeam && State->GetSide() != EBFSide::None)
		{
			Mates.Add(State);
		}
	}
	Mates.StableSort([Me](const ABFPlayerState& A, const ABFPlayerState& B) { return &A == Me && &B != Me; });
	for (const ABFPlayerState* Mate : Mates)
	{
		const bool bMe = Mate == Me;
		P.Cut(LeftX, Y, 360.f, 66.f, 10.f, bMe ? Hex(0x12303F, 0.92f) : Board(), bMe ? Accent().CopyWithNewOpacity(0.7f) : Edge());
		Badge(P, Mate->GetCallsign(), LeftX + 36.f, Y + 33.f, 40.f, Mate->IsLocked() ? Ink() : Muted());
		P.Text(FText::FromName(Mate->GetCallsign()), Heading(22, 30), LeftX + 66.f, Y + 9.f, Mate->IsLocked() ? Ink() : Soft());
		const FText Who = bMe ? LOCTEXT("You", "TU") : LOCTEXT("Bot", "COMPAGNO");
		P.Text(Who, Caption(9, 140), LeftX + 67.f, Y + 41.f, Muted());
		P.Text(Mate->IsLocked() ? LOCTEXT("Ready", "PRONTO") : LOCTEXT("Choosing", "SCEGLIE…"), Caption(10, 140), LeftX + 344.f, Y + 12.f, Mate->IsLocked() ? Ready() : Muted(), 1.f);
		if (bAttack && Mate->CarriesDefuser())
		{
			P.Symbol("ico_target", LeftX + 330.f, Y + 46.f, 16.f, Accent());
			P.Text(LOCTEXT("Carrier", "DISINNESCATORE"), Caption(8, 120), LeftX + 316.f, Y + 39.f, Accent(), 1.f);
		}
		Y += 74.f;
	}

	// ---- the operators, in the middle ----
	const TArray<FName> Names = ABFGameMode::GetOperators(Me->GetSide());
	// as wide as they can be between the team (left) and the plan (right), in the middle of that space: four cards are
	// narrower than three, with a smaller name
	constexpr float Gap = 26.f;
	const float FreeLeft = 64.f + 360.f + 24.f;
	const float FreeRight = Size.X - 64.f - 430.f - 24.f;
	const float FreeMiddle = 0.5f * (FreeLeft + FreeRight);
	const float CardW = FMath::Min(270.f, (FreeRight - FreeLeft - (Names.Num() - 1) * Gap) / FMath::Max(Names.Num(), 1));
	constexpr float CardH = 360.f;
	const float CardsX = FreeMiddle - 0.5f * (Names.Num() * CardW + (Names.Num() - 1) * Gap);
	const float CardsY = 210.f;
	const int32 NameSize = CardW < 240.f ? 29 : 34;
	P.Text(LOCTEXT("ChooseOperator", "OPERATORE"), Caption(12, 170), FreeMiddle, CardsY - 30.f, Muted(), 0.5f);
	for (int32 Index = 0; Index < Names.Num(); ++Index)
	{
		const float X = CardsX + Index * (CardW + Gap);
		const bool bMine = BFOperators::Base(Me->GetCallsign()) == Names[Index];
		const bool bRecruit = BFOperators::IsRecruit(Names[Index]);
		// a recruit is never taken; an operator banned, or spent by a win of the team, is out of the choice
		const ABFPlayerState* const* Taker = bRecruit ? nullptr
			: Mates.FindByPredicate([&](const ABFPlayerState* Mate) { return Mate != Me && Mate->GetCallsign() == Names[Index]; });
		const bool bBanned = Match->IsOperatorBanned(Names[Index]);
		const bool bSpent = !bBanned && !Match->IsOperatorAvailable(Me->GetTeam(), Names[Index]);
		const bool bTaken = (Taker && (*Taker)->IsLocked()) || bBanned || bSpent;
		const bool bHover = !Me->IsLocked() && !bTaken && Zone(X, CardsY, CardW, CardH, EAction::Operator, Index);
		const float Rise = bMine ? FMath::SmoothStep(0.f, 0.25f, Age) * 6.f : 0.f;
		P.Cut(X, CardsY - Rise, CardW, CardH, 22.f, bMine ? Hex(0x10293A, 0.95f) : bHover ? Hex(0x17222C, 0.95f) : Board(0.9f),
			bMine ? Accent() : bHover ? LineStrong() : Edge(), 22.f);
		if (bMine)
		{
			P.Box(X, CardsY - Rise, 4.f, CardH, Accent(), 1);
		}
		const FLinearColor Tint = bTaken ? Faint() : bMine ? Ink() : Soft();
		Badge(P, Names[Index], X + 0.5f * CardW, CardsY - Rise + 120.f, 150.f, bMine ? Accent() : Tint);
		P.Text(FText::FromName(Names[Index]), Heading(NameSize, 40), X + 0.5f * CardW, CardsY - Rise + 200.f + (34 - NameSize), Tint, 0.5f);
		const float Bearing = WindBearing(FText::FromName(Names[Index]));
		P.Text(bRecruit ? LOCTEXT("RecruitLine", "SENZA ABILITÀ · PER TUTTI") : FText::Format(LOCTEXT("WindFrom", "VENTO DA {0}"), FromWhere(Bearing)),
			Caption(10, 150), X + 0.5f * CardW, CardsY - Rise + 255.f, Muted(), 0.5f);
		// the build: protection and speed in three marks each, and the health it gives
		if (const FBFOperatorInfo* Build = BFOperators::Find(Names[Index]))
		{
			const float RowX = X + 34.f;
			const float Marks = X + CardW - 34.f - 3.f * 22.f;
			const struct { FText Name; int32 Value; } Rows[] = {
				{ LOCTEXT("Armor", "PROTEZIONE"), Build->Armor }, { LOCTEXT("Speed", "VELOCITÀ"), Build->Speed } };
			for (int32 Row = 0; Row < 2; ++Row)
			{
				const float RowY = CardsY - Rise + 274.f + Row * 16.f;
				P.Text(Rows[Row].Name, Caption(9, 150), RowX, RowY - 2.f, bTaken ? Faint() : Muted());
				for (int32 Mark = 0; Mark < 3; ++Mark)
				{
					P.Box(Marks + Mark * 22.f, RowY + 3.f, 18.f, 4.f, Mark < Rows[Row].Value ? (bMine ? Accent() : Tint) : Hex(0xCFE6F7, 0.14f), 1);
				}
			}
		}
		const FText Status = bMine ? (Me->IsLocked() ? LOCTEXT("Locked", "CONFERMATO") : LOCTEXT("Chosen", "SCELTO"))
			: bBanned ? LOCTEXT("Banned", "BANDITO") : bSpent ? LOCTEXT("Spent", "HA GIÀ VINTO UN ROUND")
			: bTaken ? FText::Format(LOCTEXT("TakenBy", "PRESO DA {0}"), LOCTEXT("Mate", "UN COMPAGNO")) : LOCTEXT("Free", "DISPONIBILE");
		P.Text(Status, Caption(10, 160), X + 0.5f * CardW, CardsY - Rise + 326.f, bMine ? Accent() : bTaken ? Faint() : Soft(), 0.5f);
	}

	PaintWeapons(P, FBox2f(FVector2f(FreeLeft, CardsY + CardH + 26.f), FVector2f(FreeRight, Size.Y - 170.f)), Me);

	// ---- the plan and the choices of the side, on the right ----
	const float RightW = 430.f;
	const float RightX = Size.X - 64.f - RightW;
	float RY = 200.f;
	P.Text(bAttack ? LOCTEXT("Entry", "INGRESSO") : LOCTEXT("Objective", "OBIETTIVO"), Caption(12, 170), RightX, RY, Muted());
	RY += 30.f;
	P.Cut(RightX, RY, RightW, 250.f, 14.f, Board(0.9f), Edge());
	PaintPlan(P, FBox2f(FVector2f(RightX + 14.f, RY + 12.f), FVector2f(RightX + RightW - 14.f, RY + 238.f)));
	RY += 262.f;
	if (bAttack)
	{
		const TArray<FText> Entries = ABFGameMode::GetEntries();
		for (int32 Index = 0; Index < Entries.Num(); ++Index)
		{
			const bool bChosen = Me->GetEntry() == Index;
			const bool bHover = !Me->IsLocked() && Zone(RightX, RY, RightW, 40.f, EAction::Entry, Index);
			P.Cut(RightX, RY, RightW, 40.f, 8.f, bChosen ? Hex(0x12303F, 0.92f) : bHover ? Hex(0x17222C, 0.92f) : Board(), bChosen ? Accent().CopyWithNewOpacity(0.8f) : Edge());
			P.Symbol("side_attack", RightX + 22.f, RY + 20.f, 16.f, bChosen ? Accent() : Muted());
			P.Text(Entries[Index], Strong(14), RightX + 44.f, RY + 10.f, bChosen ? Ink() : Soft());
			RY += 46.f;
		}
		// the defuser
		const ABFPlayerState* const* Carrier = Mates.FindByPredicate([](const ABFPlayerState* Mate) { return Mate->CarriesDefuser(); });
		RY += 8.f;
		const bool bMine = Carrier && *Carrier == Me;
		const bool bHover = Zone(RightX, RY, RightW, 48.f, EAction::Carry, 0);
		P.Cut(RightX, RY, RightW, 48.f, 10.f, bMine ? Hex(0x12303F, 0.92f) : bHover ? Hex(0x17222C, 0.92f) : Board(), bMine ? Accent() : Edge());
		P.Symbol("ico_target", RightX + 24.f, RY + 24.f, 18.f, Accent());
		const FText CarrierText = Carrier ? FText::Format(LOCTEXT("CarriedBy", "DISINNESCATORE: {0}"), FText::FromName((*Carrier)->GetCallsign()))
			: LOCTEXT("NoCarrier", "DISINNESCATORE: NESSUNO");
		P.Text(CarrierText, Strong(14), RightX + 46.f, RY + 7.f, Ink());
		P.Text(bMine ? LOCTEXT("YouCarry", "LO PORTI TU") : LOCTEXT("TakeIt", "PRENDILO TU"), Caption(9, 140), RightX + 47.f, RY + 28.f, bMine ? Accent() : Muted());
		P.Key(LOCTEXT("KeySpace", "SPAZIO"), RightX + RightW - 16.f - FPainter::KeyWidth(LOCTEXT("KeySpace", "SPAZIO")), RY + 13.f);
	}
	else
	{
		for (int32 Index = 0; Index < Match->GetObjectiveCount(); ++Index)
		{
			const bool bChosen = Match->GetSite() == Index;
			const bool bClosed = Match->IsSiteClosed(Me->GetTeam(), Index);
			const bool bHover = !bClosed && Zone(RightX, RY, RightW, 40.f, EAction::Site, Index);
			P.Cut(RightX, RY, RightW, 40.f, 8.f, bChosen ? Hex(0x12303F, 0.92f) : bHover ? Hex(0x17222C, 0.92f) : Board(), bChosen ? Accent().CopyWithNewOpacity(0.8f) : Edge());
			P.Symbol("ico_target", RightX + 22.f, RY + 20.f, 16.f, bClosed ? Faint() : bChosen ? Accent() : Muted());
			P.Text(Match->GetObjectiveName(Index), Strong(14), RightX + 44.f, RY + 10.f, bClosed ? Faint() : bChosen ? Ink() : Soft());
			if (bClosed)
			{
				P.Text(LOCTEXT("Closed", "GIÀ DIFESO"), Caption(9, 140), RightX + RightW - 14.f, RY + 14.f, Faint(), 1.f);
			}
			RY += 46.f;
		}
		P.Text(LOCTEXT("ClosedRule", "Un obiettivo già difeso torna dopo tutti gli altri"),
			Body(11), RightX, RY + 4.f, Muted());
	}

	// ---- ready ----
	const float ReadyW = 360.f;
	const float ReadyY = Size.Y - 150.f;
	const bool bLocked = Me->IsLocked();
	const bool bReadyHover = !bLocked && Zone(Middle - 0.5f * ReadyW, ReadyY, ReadyW, 64.f, EAction::Ready, 0);
	P.Cut(Middle - 0.5f * ReadyW, ReadyY, ReadyW, 64.f, 16.f, bLocked ? Board() : bReadyHover ? AccentHover() : Accent(), bLocked ? Ready() : FLinearColor::Transparent, 16.f);
	P.Text(bLocked ? LOCTEXT("Waiting", "PRONTO · ASPETTO LA SQUADRA") : LOCTEXT("Confirm", "SONO PRONTO"), Heading(26, 50), Middle - (bLocked ? 0.f : 30.f), ReadyY + 14.f,
		bLocked ? Ready() : OnAccent(), 0.5f);
	if (!bLocked)
	{
		P.Key(LOCTEXT("KeyEnter", "INVIO"), Middle + 0.5f * ReadyW - 26.f - FPainter::KeyWidth(LOCTEXT("KeyEnter", "INVIO")), ReadyY + 20.f);
	}

	// ---- something to know while waiting ----
	P.Text(FText::Format(LOCTEXT("Tip", "Consiglio: {0}"), BFPhrases::Pick(BFPhrases::Tips(), Match->GetRound() * 5 + FMath::FloorToInt32(Match->GetTimeLeft() / 7.f))),
		Body(12), Middle, Size.Y - 80.f, Muted(), 0.5f);

	// ---- the keys ----
	struct FHint { FText Keys; FText Action; };
	TArray<FHint> Hints = { { INVTEXT("← →"), LOCTEXT("HintOperator", "OPERATORE") },
		{ INVTEXT("1 2 3"), LOCTEXT("HintWeapon", "ARMA") },
		{ INVTEXT("↑ ↓"), bAttack ? LOCTEXT("HintEntry", "INGRESSO") : LOCTEXT("HintSite", "OBIETTIVO") } };
	if (bAttack)
	{
		Hints.Add({ LOCTEXT("KeySpace", "SPAZIO"), LOCTEXT("HintCarry", "DISINNESCATORE") });
	}
	Hints.Add({ LOCTEXT("KeyEnter", "INVIO"), LOCTEXT("HintReady", "PRONTO") });
	float Whole = 0.f;
	for (const FHint& Hint : Hints)
	{
		Whole += FPainter::KeyWidth(Hint.Keys) + 8.f + FPainter::Measure(Hint.Action, Caption(11, 120)).X + 30.f;
	}
	float HX = Middle - 0.5f * (Whole - 30.f);
	for (const FHint& Hint : Hints)
	{
		HX += P.Key(Hint.Keys, HX, Size.Y - 56.f) + 8.f;
		HX += P.Text(Hint.Action, Caption(11, 120), HX, Size.Y - 55.f, Soft()) + 30.f;
	}
	return LayerId + 4;
}

void SBFPickScreen::PaintWeapons(const FPainter& P, const FBox2f& Area, const ABFPlayerState* Me) const
{
	const TArray<FBFWeaponData> Weapons = BFWeaponCatalog::Primaries(Me->GetCallsign());
	constexpr float Gap = 18.f;
	constexpr float Height = 176.f;
	const float Middle = 0.5f * (Area.Min.X + Area.Max.X);
	const float Wide = FMath::Min(306.f, (Area.Max.X - Area.Min.X - (Weapons.Num() - 1) * Gap) / Weapons.Num());
	const float Top = Area.Min.Y + 26.f;
	P.Text(LOCTEXT("MainWeapon", "ARMA PRINCIPALE"), Caption(12, 170), Middle, Area.Min.Y, Muted(), 0.5f);
	for (int32 Index = 0; Index < Weapons.Num(); ++Index)
	{
		const FBFWeaponData& Weapon = Weapons[Index];
		const float X = Middle - 0.5f * (Weapons.Num() * Wide + (Weapons.Num() - 1) * Gap) + Index * (Wide + Gap);
		const bool bMine = Me->GetWeapon() == Index;
		const bool bHover = !Me->IsLocked() && AddZone(X, Top, Wide, Height, EAction::Weapon, Index);
		P.Cut(X, Top, Wide, Height, 14.f, bMine ? Hex(0x10293A, 0.95f) : bHover ? Hex(0x17222C, 0.95f) : Board(0.9f), bMine ? Accent() : bHover ? LineStrong() : Edge());
		if (bMine)
		{
			P.Box(X, Top, 4.f, Height, Accent(), 1);
		}
		P.Text(FText::FromName(Weapon.Name), Heading(24, 40), X + 20.f, Top + 12.f, bMine ? Ink() : Soft());
		if (Weapons.Num() > 1)
		{
			P.Key(FText::AsNumber(Index + 1), X + Wide - 20.f - FPainter::KeyWidth(FText::AsNumber(Index + 1)), Top + 15.f);
		}
		P.Text(FText::Format(INVTEXT("{0} · {1}"), FText::FromString(Weapon.Type.ToUpper()), Weapon.bAutomatic ? LOCTEXT("Automatic", "AUTOMATICA") : LOCTEXT("Single", "COLPO SINGOLO")),
			Caption(8, 90), X + 21.f, Top + 47.f, Muted());
		// what it is good at, against the strongest of the catalogue
		const float WholeShot = Weapon.Damage * Weapon.Pellets;
		const struct { FText Name; FText Value; float Part; } Rows[] = {
			{ LOCTEXT("StatDamage", "DANNO"), FText::AsNumber(FMath::RoundToInt32(WholeShot)), WholeShot / 126.f },
			{ LOCTEXT("StatRate", "CADENZA"), FText::AsNumber(FMath::RoundToInt32(Weapon.RoundsPerMinute)), Weapon.RoundsPerMinute / 950.f },
			{ LOCTEXT("StatRange", "PORTATA"), FText::Format(INVTEXT("{0} m"), FMath::RoundToInt32(Weapon.FalloffStartM)), Weapon.FalloffStartM / 55.f },
			{ LOCTEXT("StatMagazine", "CARICATORE"), FText::AsNumber(Weapon.MagazineSize), Weapon.MagazineSize / 50.f } };
		for (int32 Row = 0; Row < UE_ARRAY_COUNT(Rows); ++Row)
		{
			const float Y = Top + 74.f + Row * 23.f;
			const float BarX = X + 116.f;
			const float BarW = Wide - 116.f - 62.f;
			P.Text(Rows[Row].Name, Caption(9, 110), X + 21.f, Y, Muted());
			P.Box(BarX, Y + 5.f, BarW, 4.f, Hex(0xCFE6F7, 0.14f), 1);
			P.Box(BarX, Y + 5.f, BarW * FMath::Clamp(Rows[Row].Part, 0.04f, 1.f), 4.f, bMine ? Accent() : Soft(), 2);
			P.Text(Rows[Row].Value, Caption(10, 40), X + Wide - 18.f, Y - 1.f, bMine ? Ink() : Soft(), 1.f);
		}
	}
	if (const FBFWeaponData* Pistol = BFWeaponCatalog::Find(BFWeaponCatalog::Pistol(Me->GetCallsign())))
	{
		P.Text(FText::Format(LOCTEXT("PistolLine", "PISTOLA: {0}  ·  {1} COLPI"), FText::FromName(Pistol->Name), Pistol->MagazineSize), Caption(11, 130), Middle, Top + Height + 12.f, Soft(), 0.5f);
	}
}

bool SBFPickScreen::AddZone(float X, float Y, float W, float H, EAction Action, int32 Index) const
{
	Zones.Add({ FBox2f(FVector2f(X, Y), FVector2f(X + W, Y + H)), Action, Index });
	return Zones.Num() - 1 == Hovered;
}

// ---------------------------------------------------------------------------------------------
// the ban phase
// ---------------------------------------------------------------------------------------------
int32 SBFPickScreen::PaintBans(const FPainter& P, const FVector2f& Size, const ABFMatchState* Match, const ABFPlayerState* Me) const
{
	const float Middle = 0.5f * Size.X;
	const int32 MyTeam = Me->GetTeam();
	const EBFSide Facing = Match->GetBanSide(MyTeam);
	const FName Vote = Match->GetBanVote(MyTeam);
	const bool bLocked = Match->IsBanLocked(MyTeam);
	const float Age = static_cast<float>(FSlateApplication::Get().GetCurrentTime() - Opened);

	// ---- title, timer ----
	P.Text(LOCTEXT("BanBefore", "PRIMA DEL ROUND 1"), Caption(13, 220), Middle, 38.f, Accent(), 0.5f);
	P.Text(LOCTEXT("BanTitle", "FASE DI BAN"), Heading(44, 60), Middle, 58.f, Ink(), 0.5f);
	const FText Whom = Facing == EBFSide::Attack ? LOCTEXT("BanAttackers", "BANDISCI UN ATTACCANTE DEGLI AVVERSARI")
		: LOCTEXT("BanDefenders", "BANDISCI UN DIFENSORE DEGLI AVVERSARI");
	P.Text(Whom, Caption(13, 160), Middle, 121.f, Soft(), 0.5f);
	P.Text(LOCTEXT("BanRule", "Nessuno potrà sceglierlo per tutta la partita, in nessuna delle due squadre"), Body(13), Middle, 146.f, Muted(), 0.5f);
	const float Left = Match->GetTimeLeft();
	const bool bHurry = Left <= 5.f;
	P.Cut(Size.X - 64.f - 170.f, 36.f, 170.f, 70.f, 12.f, Board(), Edge(), 12.f);
	P.Text(FBFMissionView::Clock(Left), Mono(30, 0), Size.X - 64.f - 85.f, 42.f, bHurry ? Alert() : Ink(), 0.5f);
	P.Text(LOCTEXT("ToVote", "PER VOTARE"), Caption(9, 150), Size.X - 64.f - 85.f, 84.f, Muted(), 0.5f);
	const float Line = 146.f * FMath::Clamp(Left / BFMatch::BanSeconds, 0.f, 1.f);
	P.Box(Size.X - 64.f - 85.f - 0.5f * Line, 102.f, Line, 2.f, bHurry ? Alert() : Accent(), 1);

	// ---- the two votes, on the left ----
	const float LeftX = 64.f;
	float Y = 200.f;
	P.Text(LOCTEXT("Votes", "I VOTI"), Caption(12, 170), LeftX, Y, Muted());
	Y += 30.f;
	for (const int32 Team : { MyTeam, 1 - MyTeam })
	{
		const bool bMine = Team == MyTeam;
		const bool bDone = Match->IsBanLocked(Team);
		P.Cut(LeftX, Y, 360.f, 66.f, 10.f, bMine ? Hex(0x12303F, 0.92f) : Board(), bMine ? Accent().CopyWithNewOpacity(0.7f) : Edge());
		P.Symbol(bMine ? "ico_friends" : "ico_user", LeftX + 34.f, Y + 33.f, 24.f, bDone ? Ink() : Muted());
		P.Text(bMine ? LOCTEXT("OurTeam", "LA TUA SQUADRA") : LOCTEXT("TheirTeam", "AVVERSARI"), Heading(20, 30), LeftX + 62.f, Y + 10.f, bDone ? Ink() : Soft());
		// the other team's vote stays secret until the end of the phase
		const FText What = bMine ? (Vote.IsNone() ? LOCTEXT("VoteNone", "VOTO: NESSUN BAN") : FText::Format(LOCTEXT("VoteFor", "VOTO: {0}"), FText::FromName(Vote)))
			: LOCTEXT("VoteSecret", "IL LORO VOTO SI SCOPRE ALLA FINE");
		P.Text(What, Caption(9, 140), LeftX + 63.f, Y + 41.f, bMine && !Vote.IsNone() ? Alert() : Muted());
		P.Text(bDone ? LOCTEXT("Voted", "CONFERMATO") : LOCTEXT("Voting", "VOTA…"), Caption(10, 140), LeftX + 344.f, Y + 12.f, bDone ? Ready() : Muted(), 1.f);
		Y += 74.f;
	}

	// ---- the operators that can be banned, and no ban ----
	const TArray<FName> Names = BFOperators::Specialists(Facing);
	const int32 Cards = Names.Num() + 1;
	// between the votes (left) and the rule (right), in the middle of that space
	constexpr float Gap = 26.f;
	const float FreeLeft = 64.f + 360.f + 24.f;
	const float FreeRight = Size.X - 64.f - 430.f - 24.f;
	const float FreeMiddle = 0.5f * (FreeLeft + FreeRight);
	const float CardW = FMath::Min(250.f, (FreeRight - FreeLeft - (Cards - 1) * Gap) / Cards);
	constexpr float CardH = 360.f;
	const float CardsX = FreeMiddle - 0.5f * (Cards * CardW + (Cards - 1) * Gap);
	const float CardsY = 210.f;
	const int32 NameSize = CardW < 240.f ? 29 : 34;
	P.Text(Facing == EBFSide::Attack ? LOCTEXT("TheirAttack", "ATTACCANTI") : LOCTEXT("TheirDefense", "DIFENSORI"), Caption(12, 170), FreeMiddle, CardsY - 30.f, Muted(), 0.5f);
	for (int32 Index = 0; Index < Cards; ++Index)
	{
		const bool bNone = Index == Names.Num();
		const FName Name = bNone ? NAME_None : Names[Index];
		const bool bVoted = Vote == Name;
		const float X = CardsX + Index * (CardW + Gap);
		const bool bHover = !bLocked && AddZone(X, CardsY, CardW, CardH, EAction::Ban, bNone ? INDEX_NONE : Index);
		const float Rise = bVoted ? FMath::SmoothStep(0.f, 0.25f, Age) * 6.f : 0.f;
		const FLinearColor Mark = bNone ? Accent() : Alert();
		P.Cut(X, CardsY - Rise, CardW, CardH, 22.f, bVoted ? (bNone ? Hex(0x10293A, 0.95f) : Hex(0x2A1216, 0.95f)) : bHover ? Hex(0x17222C, 0.95f) : Board(0.9f),
			bVoted ? Mark : bHover ? LineStrong() : Edge(), 22.f);
		if (bVoted)
		{
			P.Box(X, CardsY - Rise, 4.f, CardH, Mark, 1);
		}
		const FLinearColor Tint = bVoted ? Ink() : Soft();
		if (bNone)
		{
			P.Symbol("ico_check", X + 0.5f * CardW, CardsY - Rise + 120.f, 90.f, bVoted ? Accent() : Muted());
			P.Text(LOCTEXT("NoBan", "NESSUN BAN"), Heading(NameSize - 4, 40), X + 0.5f * CardW, CardsY - Rise + 200.f + (34 - NameSize), Tint, 0.5f);
			P.Text(LOCTEXT("NoBanLine", "TUTTI GLI OPERATORI IN GIOCO"), Caption(10, 150), X + 0.5f * CardW, CardsY - Rise + 255.f, Muted(), 0.5f);
		}
		else
		{
			Badge(P, Name, X + 0.5f * CardW, CardsY - Rise + 120.f, 150.f, bVoted ? Faint() : Tint);
			if (bVoted)
			{
				P.Symbol("ico_ban", X + 0.5f * CardW, CardsY - Rise + 120.f, 150.f, Alert());
			}
			P.Text(FText::FromName(Name), Heading(NameSize, 40), X + 0.5f * CardW, CardsY - Rise + 200.f + (34 - NameSize), Tint, 0.5f);
			P.Text(FText::Format(LOCTEXT("BanWindFrom", "VENTO DA {0}"), FromWhere(WindBearing(FText::FromName(Name)))), Caption(10, 150), X + 0.5f * CardW,
				CardsY - Rise + 255.f, Muted(), 0.5f);
			if (const FBFOperatorInfo* Build = BFOperators::Find(Name))
			{
				const float RowX = X + 30.f;
				const float Marks = X + CardW - 30.f - 3.f * 22.f;
				const struct { FText Label; int32 Value; } Rows[] = {
					{ LOCTEXT("BanArmor", "PROTEZIONE"), Build->Armor }, { LOCTEXT("BanSpeed", "VELOCITÀ"), Build->Speed } };
				for (int32 Row = 0; Row < 2; ++Row)
				{
					const float RowY = CardsY - Rise + 274.f + Row * 16.f;
					P.Text(Rows[Row].Label, Caption(9, 150), RowX, RowY - 2.f, Muted());
					for (int32 Notch = 0; Notch < 3; ++Notch)
					{
						P.Box(Marks + Notch * 22.f, RowY + 3.f, 18.f, 4.f, Notch < Rows[Row].Value ? Tint : Hex(0xCFE6F7, 0.14f), 1);
					}
				}
			}
		}
		const FText Status = bVoted ? (bLocked ? LOCTEXT("VoteLocked", "VOTO CONFERMATO") : LOCTEXT("VoteMine", "IL TUO VOTO")) : LOCTEXT("VoteFree", "VOTA");
		P.Text(Status, Caption(10, 160), X + 0.5f * CardW, CardsY - Rise + 326.f, bVoted ? Mark : Soft(), 0.5f);
	}

	// ---- the rule, on the right ----
	const float RightW = 430.f;
	const float RightX = Size.X - 64.f - RightW;
	P.Text(LOCTEXT("HowBans", "COME FUNZIONA"), Caption(12, 170), RightX, 200.f, Muted());
	P.Cut(RightX, 230.f, RightW, 236.f, 14.f, Board(0.9f), Edge());
	const FText Lines[] = {
		LOCTEXT("BanHow1", "Ogni squadra bandisce un avversario."),
		LOCTEXT("BanHow2", "I voti si scoprono allo scadere del tempo."),
		LOCTEXT("BanHow3", "Il bandito resta fuori per tutta la partita."),
		LOCTEXT("BanHow4", "Le reclute non si bandiscono mai."),
		LOCTEXT("BanHow5", "Senza voto, nessun ban per la tua squadra.") };
	float RY = 248.f;
	for (const FText& Text : Lines)
	{
		P.Box(RightX + 20.f, RY + 8.f, 6.f, 2.f, Accent(), 1);
		P.Text(Text, Body(13), RightX + 36.f, RY, Soft());
		RY += 42.f;
	}

	// ---- confirm ----
	const float ReadyW = 380.f;
	const float ReadyY = Size.Y - 150.f;
	const bool bReadyHover = !bLocked && AddZone(Middle - 0.5f * ReadyW, ReadyY, ReadyW, 64.f, EAction::Ready, 0);
	P.Cut(Middle - 0.5f * ReadyW, ReadyY, ReadyW, 64.f, 16.f, bLocked ? Board() : bReadyHover ? AccentHover() : Accent(), bLocked ? Ready() : FLinearColor::Transparent, 16.f);
	P.Text(bLocked ? LOCTEXT("BanWaiting", "CONFERMATO · ASPETTO GLI AVVERSARI") : Vote.IsNone() ? LOCTEXT("ConfirmNoBan", "NESSUN BAN") : LOCTEXT("ConfirmBan", "CONFERMA IL BAN"),
		Heading(bLocked ? 22 : 26, 50), Middle - (bLocked ? 0.f : 30.f), ReadyY + (bLocked ? 17.f : 14.f), bLocked ? Ready() : OnAccent(), 0.5f);
	if (!bLocked)
	{
		P.Key(LOCTEXT("KeyEnter", "INVIO"), Middle + 0.5f * ReadyW - 26.f - FPainter::KeyWidth(LOCTEXT("KeyEnter", "INVIO")), ReadyY + 20.f);
	}

	// ---- something to know while waiting ----
	P.Text(FText::Format(LOCTEXT("Tip", "Consiglio: {0}"), BFPhrases::Pick(BFPhrases::Tips(), Match->GetRound() * 5 + FMath::FloorToInt32(Match->GetTimeLeft() / 7.f))),
		Body(12), Middle, Size.Y - 80.f, Muted(), 0.5f);

	// ---- the keys ----
	struct FHint { FText Keys; FText Action; };
	const FHint Hints[] = { { INVTEXT("← →"), LOCTEXT("HintBan", "OPERATORE DA BANDIRE") }, { LOCTEXT("KeyDelete", "CANC"), LOCTEXT("HintNoBan", "NESSUN BAN") },
		{ LOCTEXT("KeyEnter", "INVIO"), LOCTEXT("HintConfirm", "CONFERMA") } };
	float Whole = 0.f;
	for (const FHint& Hint : Hints)
	{
		Whole += FPainter::KeyWidth(Hint.Keys) + 8.f + FPainter::Measure(Hint.Action, Caption(11, 120)).X + 30.f;
	}
	float HX = Middle - 0.5f * (Whole - 30.f);
	for (const FHint& Hint : Hints)
	{
		HX += P.Key(Hint.Keys, HX, Size.Y - 56.f) + 8.f;
		HX += P.Text(Hint.Action, Caption(11, 120), HX, Size.Y - 55.f, Soft()) + 30.f;
	}
	return P.Layer + 4;
}

#undef LOCTEXT_NAMESPACE
