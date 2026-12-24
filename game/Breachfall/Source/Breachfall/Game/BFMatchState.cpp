#include "Game/BFMatchState.h"

#include "Engine/World.h"
#include "EngineUtils.h"
#include "Gadgets/BFObservationDevice.h"
#include "Kismet/GameplayStatics.h"
#include "Game/BFOperators.h"
#include "Net/UnrealNetwork.h"
#include "Player/BFCharacter.h"
#include "World/BFBomb.h"
#include "World/BFMapInfo.h"

#define LOCTEXT_NAMESPACE "BFMatch"

EBFSide BFMatch::Opponent(EBFSide Side)
{
	return Side == EBFSide::Attack ? EBFSide::Defense : Side == EBFSide::Defense ? EBFSide::Attack : EBFSide::None;
}

FText BFMatch::SideName(EBFSide Side)
{
	switch (Side)
	{
	case EBFSide::Attack: return LOCTEXT("Attack", "ATTACCO");
	case EBFSide::Defense: return LOCTEXT("Defense", "DIFESA");
	default: return FText::GetEmpty();
	}
}

FText BFMatch::PhaseName(EBFPhase Phase)
{
	switch (Phase)
	{
	case EBFPhase::Banning: return LOCTEXT("Banning", "BAN");
	case EBFPhase::Picking: return LOCTEXT("Picking", "SCELTA");
	case EBFPhase::Droning: return LOCTEXT("Droning", "DRONAGGIO");
	case EBFPhase::Action: return LOCTEXT("Action", "AZIONE");
	case EBFPhase::Planted: return LOCTEXT("Planted", "DISINNESCO");
	case EBFPhase::RoundOver: return LOCTEXT("RoundOver", "FINE ROUND");
	case EBFPhase::Ended: return LOCTEXT("Ended", "FINE");
	default: return FText::GetEmpty();
	}
}

FText BFMatch::EndName(EBFRoundEnd End)
{
	switch (End)
	{
	case EBFRoundEnd::DefendersOut: return LOCTEXT("EndDefendersOut", "Tutti i difensori sono fuori gioco");
	case EBFRoundEnd::AttackersOut: return LOCTEXT("EndAttackersOut", "Tutti gli attaccanti sono fuori gioco");
	case EBFRoundEnd::TimeUp: return LOCTEXT("EndTimeUp", "Tempo scaduto: la casa ha resistito");
	case EBFRoundEnd::DefuserDone: return LOCTEXT("EndDefuserDone", "Il disinnescatore ha finito il lavoro");
	case EBFRoundEnd::DefuserStopped: return LOCTEXT("EndDefuserStopped", "Il disinnescatore è stato spento");
	case EBFRoundEnd::AreaSecured: return LOCTEXT("EndAreaSecured", "Gli attaccanti hanno preso la stanza");
	case EBFRoundEnd::HostageRescued: return LOCTEXT("EndHostageRescued", "L'ostaggio è fuori dalla casa, vivo");
	case EBFRoundEnd::HostageKilled: return LOCTEXT("EndHostageKilled", "L'ostaggio è stato ucciso: perde chi ha sparato");
	case EBFRoundEnd::KillsReached: return LOCTEXT("EndKillsReached", "Una squadra ha fatto più eliminazioni");
	default: return FText::GetEmpty();
	}
}

EBFSide BFMatch::ParseSide(const FString& Option)
{
	return Option.Equals(TEXT("Attack"), ESearchCase::IgnoreCase) ? EBFSide::Attack
		: Option.Equals(TEXT("Defense"), ESearchCase::IgnoreCase) ? EBFSide::Defense : EBFSide::None;
}

FString BFMatch::SideOption(EBFSide Side)
{
	return Side == EBFSide::Attack ? TEXT("Attack") : Side == EBFSide::Defense ? TEXT("Defense") : TEXT("None");
}

EBFSide BFMatch::SideInRound(int32 Round, EBFSide FirstSide)
{
	if (FirstSide == EBFSide::None || Round < 1)
	{
		return FirstSide;
	}
	// three rounds on a side, three on the other, then in overtime the side changes every round
	const bool bSwapped = Round <= 2 * RoundsPerHalf ? Round > RoundsPerHalf : (Round - 2 * RoundsPerHalf) % 2 == 0;
	return bSwapped ? Opponent(FirstSide) : FirstSide;
}

bool BFMatch::HasWonMatch(int32 Mine, int32 Theirs)
{
	return Mine >= RoundsToWin + 1 || (Mine >= RoundsToWin && Mine - Theirs >= 2);
}

bool BFMatch::IsOvertime(int32 Round)
{
	return Round > 2 * RoundsPerHalf;
}

FText BFMatch::ModeName(EBFMode Mode)
{
	switch (Mode)
	{
	case EBFMode::Ranked: return LOCTEXT("ModeRanked", "CLASSIFICATA");
	case EBFMode::Unranked: return LOCTEXT("ModeUnranked", "NON CLASSIFICATA");
	case EBFMode::Arcade: return LOCTEXT("ModeArcade", "ARCADE");
	case EBFMode::Training: return LOCTEXT("ModeTraining", "ALLENAMENTO");
	case EBFMode::Custom: return LOCTEXT("ModeCustom", "PERSONALIZZATA");
	default: return LOCTEXT("ModeQuick", "PARTITA VELOCE");
	}
}

FText BFMatch::ObjectiveName(EBFObjective Objective)
{
	switch (Objective)
	{
	case EBFObjective::Area: return LOCTEXT("GoalArea", "AREA SICURA");
	case EBFObjective::Hostage: return LOCTEXT("GoalHostage", "OSTAGGIO");
	case EBFObjective::Deathmatch: return LOCTEXT("GoalDeathmatch", "DEATHMATCH A SQUADRE");
	default: return LOCTEXT("GoalBomb", "ORDIGNO");
	}
}

float BFMatch::SkillOfLevel(int32 Level)
{
	static const float Skills[] = { 0.15f, 0.45f, 0.72f, 1.f };
	return Skills[FMath::Clamp(Level, 0, 3)];
}

int32 BFMatch::LevelOfSkill(float Skill)
{
	int32 Best = 0;
	for (int32 Level = 1; Level < 4; ++Level)
	{
		Best = FMath::Abs(SkillOfLevel(Level) - Skill) < FMath::Abs(SkillOfLevel(Best) - Skill) ? Level : Best;
	}
	return Best;
}

FText BFMatch::SkillName(int32 Level)
{
	switch (FMath::Clamp(Level, 0, 3))
	{
	case 0: return LOCTEXT("SkillEasy", "FACILI");
	case 2: return LOCTEXT("SkillHard", "DIFFICILI");
	case 3: return LOCTEXT("SkillReal", "REALISTICI");
	default: return LOCTEXT("SkillNormal", "NORMALI");
	}
}

// ---------------------------------------------------------------------------------------------
// the rules of a match
// ---------------------------------------------------------------------------------------------
int32 FBFRules::GetMaxRounds() const
{
	if (IsEndless())
	{
		return 0;
	}
	return bOvertime ? 2 * RoundsToWin + 1 : 2 * RoundsToWin - 1;
}

bool FBFRules::HasWon(int32 Mine, int32 Theirs) const
{
	if (IsEndless())
	{
		return false;
	}
	if (bOvertime)
	{
		return Mine >= RoundsToWin + 1 || (Mine >= RoundsToWin && Mine - Theirs >= 2);
	}
	return Mine >= RoundsToWin;
}

EBFSide FBFRules::SideInRound(int32 Round, EBFSide FirstSide) const
{
	if (FirstSide == EBFSide::None || Round < 1 || RoundsPerHalf == 0)
	{
		return FirstSide;
	}
	// a half on a side, a half on the other; in overtime the side changes every round
	const bool bSwapped = IsOvertime(Round) ? (Round - 2 * RoundsPerHalf) % 2 == 0 : ((Round - 1) / RoundsPerHalf) % 2 == 1;
	return bSwapped ? BFMatch::Opponent(FirstSide) : FirstSide;
}

bool FBFRules::IsOvertime(int32 Round) const
{
	return bOvertime && RoundsPerHalf > 0 && Round > 2 * RoundsPerHalf;
}

FText FBFRules::Describe() const
{
	const FText Teams = FText::Format(LOCTEXT("Teams", "{0} CONTRO {0}"), TeamSize);
	if (IsDeathmatch())
	{
		if (bHeadshotsOnly)
		{
			return FText::Format(LOCTEXT("DescribeHeads", "{0}  ·  {1} ELIMINAZIONI  ·  SOLO TESTA"), Teams, KillsToWin);
		}
		return FText::Format(LOCTEXT("DescribeKills", "{0}  ·  {1} ELIMINAZIONI O {2} MINUTI"), Teams, KillsToWin, FMath::RoundToInt32(ActionSeconds / 60.f));
	}
	if (IsEndless())
	{
		return FText::Format(LOCTEXT("DescribeEndless", "{0}  ·  ROUND DOPO ROUND"), Teams);
	}
	if (RoundsToWin <= 1)
	{
		return FText::Format(LOCTEXT("DescribeOne", "{0}  ·  UN ROUND"), Teams);
	}
	return FText::Format(LOCTEXT("DescribeRounds", "{0}  ·  VINCE CHI ARRIVA A {1}"), Teams, RoundsToWin);
}

FBFRules FBFRules::For(EBFMode Mode)
{
	FBFRules Rules;
	Rules.Mode = Mode;
	switch (Mode)
	{
	case EBFMode::Ranked:
	case EBFMode::Unranked:
		// the first to four with two of lead, or to five: at most nine rounds, three on a side, then one each
		Rules.RoundsToWin = 4;
		Rules.bOvertime = true;
		Rules.RoundsPerHalf = 3;
		Rules.bFriendlyFire = true;
		Rules.bBans = true;
		break;
	case EBFMode::Arcade:
		return Arcade(0);
	case EBFMode::Training:
		Rules.RoundsToWin = 0;
		break;
	case EBFMode::Custom:
		Rules.RoundsToWin = 2;
		Rules.RoundsPerHalf = 1;
		break;
	default:
		break;
	}
	return Rules;
}

FBFRules FBFRules::Arcade(int32 Kind)
{
	FBFRules Rules;
	Rules.Mode = EBFMode::Arcade;
	Rules.ArcadeKind = static_cast<uint8>(FMath::Clamp(Kind, 0, 3));
	switch (Rules.ArcadeKind)
	{
	case 1:
		// one against one: half a minute to get ready, the first to four, sides changed every round, and who wins a
		// round leaves that operator behind
		Rules.TeamSize = 1;
		Rules.RoundsToWin = 4;
		Rules.RoundsPerHalf = 1;
		Rules.DroneSeconds = 30.f;
		Rules.ActionSeconds = 150.f;
		Rules.PickSeconds = 15.f;
		Rules.bAttrition = true;
		break;
	case 3:
		// team deathmatch where only the head counts: fewer kills, the same five minutes
		Rules.Objective = EBFObjective::Deathmatch;
		Rules.TeamSize = 5;
		Rules.RoundsToWin = 1;
		Rules.DroneSeconds = 0.f;
		Rules.ActionSeconds = 300.f;
		Rules.PickSeconds = 15.f;
		Rules.KillsToWin = 50;
		Rules.RespawnSeconds = 5.f;
		Rules.bHeadshotsOnly = true;
		break;
	case 2:
		// three against three: half a minute to get ready, the first to three, the fifth round decides
		Rules.TeamSize = 3;
		Rules.RoundsToWin = 3;
		Rules.RoundsPerHalf = 2;
		Rules.DroneSeconds = 30.f;
		Rules.ActionSeconds = 150.f;
		Rules.PickSeconds = 15.f;
		break;
	default:
		// team deathmatch: five minutes or seventy-five kills, back in the fight after five seconds
		Rules.Objective = EBFObjective::Deathmatch;
		Rules.TeamSize = 5;
		Rules.RoundsToWin = 1;
		Rules.DroneSeconds = 0.f;
		Rules.ActionSeconds = 300.f;
		Rules.PickSeconds = 15.f;
		Rules.KillsToWin = 75;
		Rules.RespawnSeconds = 5.f;
		break;
	}
	return Rules;
}

FBFRules FBFRules::FromOptions(const FString& InOptions)
{
	// the engine reads options only after a question mark, as they come in the address of a map: "?Mode=Custom?Team=3"
	const FString Options = InOptions.StartsWith(TEXT("?")) ? InOptions : TEXT("?") + InOptions;
	const FString ModeOption = UGameplayStatics::ParseOption(Options, TEXT("Mode"));
	const int64 ModeValue = ModeOption.IsEmpty() ? INDEX_NONE : StaticEnum<EBFMode>()->GetValueByNameString(ModeOption);
	const EBFMode Mode = ModeValue == INDEX_NONE ? EBFMode::Quick : static_cast<EBFMode>(ModeValue);
	FBFRules Rules = Mode == EBFMode::Arcade ? Arcade(UGameplayStatics::GetIntOption(Options, TEXT("Kind"), 0)) : For(Mode);

	const FString Goal = UGameplayStatics::ParseOption(Options, TEXT("Goal"));
	const int64 GoalValue = Goal.IsEmpty() ? INDEX_NONE : StaticEnum<EBFObjective>()->GetValueByNameString(Goal);
	if (GoalValue != INDEX_NONE)
	{
		Rules.Objective = static_cast<EBFObjective>(GoalValue);
		if (Rules.IsDeathmatch() && Rules.KillsToWin <= 0)
		{
			// a deathmatch chosen by the player: the kills grow with the teams
			Rules.KillsToWin = 15 * Rules.TeamSize;
			Rules.RespawnSeconds = 5.f;
			Rules.DroneSeconds = 0.f;
		}
	}
	if (UGameplayStatics::HasOption(Options, TEXT("Team")))
	{
		Rules.TeamSize = static_cast<uint8>(FMath::Clamp(UGameplayStatics::GetIntOption(Options, TEXT("Team"), Rules.TeamSize), 1, 5));
		if (Rules.IsDeathmatch() && Mode != EBFMode::Arcade && GoalValue != INDEX_NONE)
		{
			Rules.KillsToWin = 15 * Rules.TeamSize;
		}
	}
	if (UGameplayStatics::HasOption(Options, TEXT("Win")))
	{
		Rules.RoundsToWin = static_cast<uint8>(FMath::Clamp(UGameplayStatics::GetIntOption(Options, TEXT("Win"), Rules.RoundsToWin), 0, 5));
		Rules.RoundsPerHalf = static_cast<uint8>(FMath::Max(Rules.RoundsToWin - 1, 0));
		Rules.bOvertime = false;
	}
	if (UGameplayStatics::HasOption(Options, TEXT("Time")))
	{
		Rules.ActionSeconds = FMath::Clamp(static_cast<float>(UGameplayStatics::GetIntOption(Options, TEXT("Time"), 180)), 30.f, 900.f);
	}
	if (UGameplayStatics::HasOption(Options, TEXT("Skill")))
	{
		Rules.BotSkill = FMath::Clamp(FCString::Atof(*UGameplayStatics::ParseOption(Options, TEXT("Skill"))), 0.f, 1.f);
	}
	if (UGameplayStatics::HasOption(Options, TEXT("FF")))
	{
		Rules.bFriendlyFire = UGameplayStatics::GetIntOption(Options, TEXT("FF"), 0) != 0;
	}
	return Rules;
}

FString FBFRules::ToOptions() const
{
	FString Options = TEXT("Mode=") + StaticEnum<EBFMode>()->GetNameStringByValue(static_cast<int64>(Mode));
	if (Mode == EBFMode::Arcade)
	{
		return Options + FString::Printf(TEXT("?Kind=%d"), ArcadeKind);
	}
	if (Mode == EBFMode::Ranked || Mode == EBFMode::Unranked)
	{
		return Options;
	}
	Options += TEXT("?Goal=") + StaticEnum<EBFObjective>()->GetNameStringByValue(static_cast<int64>(Objective));
	Options += FString::Printf(TEXT("?Team=%d?Skill=%.2f"), TeamSize, BotSkill);
	if (Mode == EBFMode::Custom)
	{
		Options += FString::Printf(TEXT("?Win=%d?Time=%d?FF=%d"), RoundsToWin, FMath::RoundToInt32(ActionSeconds), bFriendlyFire ? 1 : 0);
	}
	return Options;
}

void ABFMatchState::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ABFMatchState, Phase);
	DOREPLIFETIME(ABFMatchState, Rules);
	DOREPLIFETIME(ABFMatchState, Spent0);
	DOREPLIFETIME(ABFMatchState, Spent1);
	DOREPLIFETIME(ABFMatchState, Banned);
	DOREPLIFETIME(ABFMatchState, Result);
	DOREPLIFETIME(ABFMatchState, RoundEnd);
	DOREPLIFETIME(ABFMatchState, PhaseEnds);
	DOREPLIFETIME(ABFMatchState, PhaseLength);
	DOREPLIFETIME(ABFMatchState, Round);
	DOREPLIFETIME(ABFMatchState, Score0);
	DOREPLIFETIME(ABFMatchState, Score1);
	DOREPLIFETIME(ABFMatchState, AttackTeam);
	DOREPLIFETIME(ABFMatchState, MatchWinner);
	DOREPLIFETIME(ABFMatchState, History);
	DOREPLIFETIME(ABFMatchState, Site);
	DOREPLIFETIME(ABFMatchState, bSiteFound);
	DOREPLIFETIME(ABFMatchState, BanVote0);
	DOREPLIFETIME(ABFMatchState, BanVote1);
	DOREPLIFETIME(ABFMatchState, BanLocked);
	DOREPLIFETIME(ABFMatchState, AreaProgress);
	DOREPLIFETIME(ABFMatchState, bAreaContested);
	DOREPLIFETIME(ABFMatchState, Hostage);
	DOREPLIFETIME(ABFMatchState, Defuser);
	DOREPLIFETIME(ABFMatchState, Reinforcements);
	DOREPLIFETIME(ABFMatchState, ClosedSites);
	DOREPLIFETIME(ABFMatchState, Feed);
	DOREPLIFETIME(ABFMatchState, Marks);
	DOREPLIFETIME(ABFMatchState, Pings);
	DOREPLIFETIME(ABFMatchState, Calls);
}

ABFMatchState* ABFMatchState::Get(const UObject* WorldContext)
{
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	return World ? World->GetGameState<ABFMatchState>() : nullptr;
}

bool ABFMatchState::IsOperatorSpent(int32 Team, FName Callsign) const
{
	return (Team == 0 ? Spent0 : Spent1).Contains(BFOperators::Base(Callsign));
}

void ABFMatchState::SpendOperator(int32 Team, FName Callsign)
{
	if (!BFOperators::IsRecruit(Callsign))
	{
		(Team == 0 ? Spent0 : Spent1).AddUnique(Callsign);
	}
}

bool ABFMatchState::IsOperatorBanned(FName Callsign) const
{
	return Banned.Contains(BFOperators::Base(Callsign));
}

bool ABFMatchState::IsOperatorAvailable(int32 Team, FName Callsign) const
{
	return BFOperators::IsRecruit(Callsign) || (!IsOperatorBanned(Callsign) && !IsOperatorSpent(Team, Callsign));
}

void ABFMatchState::AddKillPoint(int32 Team)
{
	(Team == 0 ? Score0 : Score1) += 1;
}

EBFSide ABFMatchState::GetSideOfTeam(int32 Team) const
{
	return Round <= 0 ? EBFSide::None : Team == AttackTeam ? EBFSide::Attack : EBFSide::Defense;
}

float ABFMatchState::GetTimeLeft() const
{
	return PhaseEnds > 0.0 ? static_cast<float>(FMath::Max(0.0, PhaseEnds - GetServerWorldTimeSeconds())) : 0.f;
}

void ABFMatchState::StartPhase(EBFPhase NewPhase, float Seconds)
{
	if (!HasAuthority())
	{
		return;
	}
	Phase = NewPhase;
	PhaseLength = Seconds;
	PhaseEnds = Seconds > 0.f ? GetServerWorldTimeSeconds() + Seconds : 0.0;
	OnRep_Phase();
	ForceNetUpdate();
}

void ABFMatchState::SetTimeLeft(float Seconds)
{
	if (HasAuthority() && PhaseEnds > 0.0)
	{
		PhaseEnds = GetServerWorldTimeSeconds() + FMath::Max(Seconds, 0.01f);
	}
}

void ABFMatchState::BeginRound(int32 NewRound, int32 NewAttackTeam)
{
	if (!HasAuthority())
	{
		return;
	}
	Round = NewRound;
	AttackTeam = static_cast<uint8>(FMath::Clamp(NewAttackTeam, 0, 1));
	Result = EBFResult::None;
	RoundEnd = EBFRoundEnd::None;
	Site = INDEX_NONE;
	bSiteFound = false;
	AreaProgress = 0.f;
	bAreaContested = false;
	Defuser = nullptr;
	Reinforcements = 0;
	Marks.Reset();
	Pings.Reset();
	Calls.Reset();
}

void ABFMatchState::FinishRound(EBFSide Winner, EBFRoundEnd Why, bool bMatchOver)
{
	if (!HasAuthority() || Phase == EBFPhase::RoundOver || Phase == EBFPhase::Ended || Winner == EBFSide::None)
	{
		return;
	}
	const int32 WinnerTeam = Winner == EBFSide::Attack ? AttackTeam : 1 - AttackTeam;
	if (!Rules.IsDeathmatch())
	{
		(WinnerTeam == 0 ? Score0 : Score1) += 1; // in a deathmatch the score is the kills, already counted
	}
	FBFRoundRecord& Record = History.AddDefaulted_GetRef();
	Record.WinnerTeam = static_cast<uint8>(WinnerTeam);
	Record.WinnerSide = Winner;
	Record.End = Why;
	Result = Winner == EBFSide::Attack ? EBFResult::AttackWins : EBFResult::DefenseWins;
	RoundEnd = Why;
	if (Winner == EBFSide::Defense && Site != INDEX_NONE)
	{
		CloseSite(WinnerTeam, Site);
	}
	if (bMatchOver)
	{
		MatchWinner = Score0 == Score1 ? WinnerTeam : Score0 > Score1 ? 0 : 1;
		StartPhase(EBFPhase::Ended, 0.f);
	}
	else
	{
		StartPhase(EBFPhase::RoundOver, BFMatch::RoundOverSeconds);
	}
}

bool ABFMatchState::IsSiteClosed(int32 Team, int32 Which) const
{
	return Which >= 0 && Which < 8 && (ClosedSites & (1 << (FMath::Clamp(Team, 0, 1) * 8 + Which))) != 0;
}

void ABFMatchState::CloseSite(int32 Team, int32 Which)
{
	if (Which < 0 || Which >= 8)
	{
		return;
	}
	ClosedSites |= 1 << (FMath::Clamp(Team, 0, 1) * 8 + Which);
	// all of them won once: the team can choose any of them again
	const int32 All = (1 << GetSites().Num()) - 1;
	if (((ClosedSites >> (FMath::Clamp(Team, 0, 1) * 8)) & All) == All)
	{
		ClosedSites &= ~(All << (FMath::Clamp(Team, 0, 1) * 8));
	}
}

void ABFMatchState::PostInitializeComponents()
{
	Super::PostInitializeComponents();
	ABFMapInfo::Choose(GetWorld());
}

TArray<TPair<FName, FName>> ABFMatchState::GetSites()
{
	if (const ABFMapInfo* Map = ABFMapInfo::Current())
	{
		TArray<TPair<FName, FName>> Sites;
		for (const FBFMapSite& One : Map->Sites)
		{
			Sites.Emplace(One.A, One.B);
		}
		return Sites;
	}
	// four rooms in a ring: each site is two rooms side by side
	return {
		{ TEXT("SOGGIORNO"), TEXT("STUDIO") },
		{ TEXT("CUCINA"), TEXT("LAVANDERIA") },
		{ TEXT("STUDIO"), TEXT("CUCINA") },
		{ TEXT("LAVANDERIA"), TEXT("SOGGIORNO") }
	};
}

FText ABFMatchState::RoomName(FName Room)
{
	if (const ABFMapInfo* Map = ABFMapInfo::Current())
	{
		const FBFMapRoom* Known = Map->FindRoom(Room);
		return Known && !Known->Label.IsEmpty() ? Known->Label : FText::FromName(Room);
	}
	if (Room == TEXT("SOGGIORNO")) { return LOCTEXT("RoomLiving", "SOGGIORNO"); }
	if (Room == TEXT("STUDIO")) { return LOCTEXT("RoomStudy", "STUDIO"); }
	if (Room == TEXT("CUCINA")) { return LOCTEXT("RoomKitchen", "CUCINA"); }
	if (Room == TEXT("LAVANDERIA")) { return LOCTEXT("RoomLaundry", "LAVANDERIA"); }
	return FText::FromName(Room);
}

FText ABFMatchState::SiteName(int32 Which)
{
	const TArray<TPair<FName, FName>> Sites = GetSites();
	if (!Sites.IsValidIndex(Which))
	{
		return FText::GetEmpty();
	}
	return FText::Format(LOCTEXT("SiteName", "{0} · {1}"), RoomName(Sites[Which].Key), RoomName(Sites[Which].Value));
}

TArray<FName> ABFMatchState::GetRooms()
{
	if (const ABFMapInfo* Map = ABFMapInfo::Current())
	{
		TArray<FName> Rooms;
		for (const FBFMapRoom& One : Map->Rooms)
		{
			if (One.bObjective)
			{
				Rooms.Add(One.Id);
			}
		}
		return Rooms;
	}
	return { TEXT("SOGGIORNO"), TEXT("STUDIO"), TEXT("LAVANDERIA"), TEXT("CUCINA") };
}

FVector ABFMatchState::GetRoomMiddle(FName Room, float Above)
{
	const ABFMapInfo* Map = ABFMapInfo::Current();
	const FBFMapRoom* Known = Map ? Map->FindRoom(Room) : nullptr;
	const FVector Middle = Known ? Map->MiddleOf(*Known) : GetRoomBox(Room).GetCenter() * FVector(1.f, 1.f, 0.f);
	return Middle + FVector(0.f, 0.f, Above);
}

FBox ABFMatchState::GetRoomBox(FName Room)
{
	if (const ABFMapInfo* Map = ABFMapInfo::Current())
	{
		const FBFMapRoom* Known = Map->FindRoom(Room);
		const FBox2D Flat = Known ? Known->GetBox() : FBox2D(ForceInit);
		return Known ? FBox(FVector(Flat.Min, Known->MinZ), FVector(Flat.Max, Known->MaxZ)) : FBox(ForceInit);
	}
	// the plan of the villa (tools/unreal/build_test_range.py): inside the outer walls, between the partitions
	if (Room == TEXT("SOGGIORNO")) { return FBox(FVector(22.f, -578.f, 0.f), FVector(620.f, 144.f, 320.f)); }
	if (Room == TEXT("STUDIO")) { return FBox(FVector(632.f, -578.f, 0.f), FVector(978.f, 144.f, 320.f)); }
	if (Room == TEXT("LAVANDERIA")) { return FBox(FVector(22.f, 156.f, 0.f), FVector(460.f, 578.f, 320.f)); }
	if (Room == TEXT("CUCINA")) { return FBox(FVector(472.f, 156.f, 0.f), FVector(978.f, 578.f, 320.f)); }
	return FBox(ForceInit);
}

void ABFMatchState::SetBanVote(int32 Team, FName Callsign, bool bLock)
{
	if (!HasAuthority())
	{
		return;
	}
	(Team == 0 ? BanVote0 : BanVote1) = Callsign;
	const uint8 Bit = static_cast<uint8>(1 << FMath::Clamp(Team, 0, 1));
	BanLocked = bLock ? (BanLocked | Bit) : (BanLocked & ~Bit);
	ForceNetUpdate();
}

bool ABFMatchState::IsOutOfHouse(const FVector& Where)
{
	if (const ABFMapInfo* Map = ABFMapInfo::Current())
	{
		return Map->IsOutOfHouse(Where);
	}
	// the outer walls of the villa (tools/unreal/build_test_range.py), with a metre and a half of garden
	return !FBox(FVector(-150.f, -750.f, -200.f), FVector(1150.f, 750.f, 600.f)).IsInsideOrOn(Where);
}

FName ABFMatchState::RoomAt(const FVector& Where)
{
	if (const ABFMapInfo* Map = ABFMapInfo::Current())
	{
		const FBFMapRoom* Known = Map->RoomAt(Where);
		return Known ? Known->Id : NAME_None;
	}
	for (const FName& Room : GetRooms())
	{
		if (GetRoomBox(Room).IsInsideOrOn(Where))
		{
			return Room;
		}
	}
	return NAME_None;
}

int32 ABFMatchState::GetObjectiveCount() const
{
	switch (Rules.Objective)
	{
	case EBFObjective::Bomb: return GetSites().Num();
	case EBFObjective::Deathmatch: return 0;
	default: return GetRooms().Num();
	}
}

FText ABFMatchState::GetObjectiveName(int32 Which) const
{
	if (Rules.Objective == EBFObjective::Bomb)
	{
		return SiteName(Which);
	}
	const TArray<FName> Rooms = GetRooms();
	return Rooms.IsValidIndex(Which) ? RoomName(Rooms[Which]) : FText::GetEmpty();
}

TArray<FName> ABFMatchState::GetObjectiveRooms() const
{
	const TArray<TPair<FName, FName>> Sites = GetSites();
	const TArray<FName> Rooms = GetRooms();
	switch (Rules.Objective)
	{
	case EBFObjective::Bomb:
		return Sites.IsValidIndex(Site) ? TArray<FName>{ Sites[Site].Key, Sites[Site].Value } : TArray<FName>();
	case EBFObjective::Deathmatch:
		return Rooms;
	default:
		return Rooms.IsValidIndex(Site) ? TArray<FName>{ Rooms[Site] } : TArray<FName>();
	}
}

TArray<ABFBomb*> ABFMatchState::GetSiteBombs() const
{
	TArray<ABFBomb*> Found;
	const TArray<TPair<FName, FName>> Sites = GetSites();
	if (Rules.Objective != EBFObjective::Bomb || !Sites.IsValidIndex(Site) || !GetWorld())
	{
		return Found;
	}
	for (const FName Room : { Sites[Site].Key, Sites[Site].Value })
	{
		for (TActorIterator<ABFBomb> It(GetWorld()); It; ++It)
		{
			if (It->Room == Room)
			{
				Found.Add(*It);
				break;
			}
		}
	}
	return Found;
}

void ABFMatchState::AddFeed(const FBFFeedLine& Line)
{
	if (!HasAuthority())
	{
		return;
	}
	Feed.Add(Line);
	if (Feed.Num() > 8)
	{
		Feed.RemoveAt(0, Feed.Num() - 8);
	}
}

void ABFMatchState::OnRep_Phase()
{
	OnPhaseChanged.Broadcast();
}

void ABFMatchState::Mark(AActor* Target, EBFSide SeenBy)
{
	if (!HasAuthority() || !Target || SeenBy == EBFSide::None)
	{
		return;
	}
	const double Now = GetServerWorldTimeSeconds();
	Marks.RemoveAll([Target, SeenBy, Now](const FBFMark& Old) { return !IsValid(Old.Target) || Old.Until < Now || (Old.Target == Target && Old.SeenBy == SeenBy); });

	FBFMark& New = Marks.AddDefaulted_GetRef();
	New.Target = Target;
	New.Location = Target->GetActorLocation();
	New.SeenBy = SeenBy;
	New.Until = Now + MarkSeconds;
	if (const ABFCharacter* Operator = Cast<ABFCharacter>(Target))
	{
		New.Name = FText::FromName(Operator->GetCallsign());
	}
	else if (Cast<IBFObservationDevice>(Target))
	{
		New.Name = LOCTEXT("EnemyDrone", "DRONE NEMICO");
		New.bMachine = true;
	}
}

void ABFMatchState::Unmark(const AActor* Target)
{
	if (HasAuthority())
	{
		Marks.RemoveAll([Target](const FBFMark& Old) { return Old.Target == Target; });
	}
}

TArray<FBFMark> ABFMatchState::GetMarks(EBFSide Side) const
{
	const double Now = GetServerWorldTimeSeconds();
	return Marks.FilterByPredicate([Side, Now](const FBFMark& One) { return One.SeenBy == Side && One.Until > Now && IsValid(One.Target); });
}

void ABFMatchState::AddPing(EBFSide Side, FName By, const FVector& Where, int32 Phrase)
{
	if (!HasAuthority() || Side == EBFSide::None)
	{
		return;
	}
	const double Now = GetServerWorldTimeSeconds();
	Pings.RemoveAll([Side, By, Now](const FBFPing& Old) { return Now - Old.Time > PingSeconds || (Old.Side == Side && Old.By == By); });
	FBFPing& New = Pings.AddDefaulted_GetRef();
	New.Location = Where;
	New.Side = Side;
	New.By = By;
	New.Phrase = Phrase >= 0 && Phrase < FBFPing::NoPhrase ? static_cast<uint8>(Phrase) : FBFPing::NoPhrase;
	New.Time = Now;
	ForceNetUpdate();
}

void ABFMatchState::AddCall(EBFSide Side, FName By, int32 Phrase)
{
	if (!HasAuthority() || Side == EBFSide::None || Phrase < 0 || Phrase >= FBFPing::NoPhrase)
	{
		return;
	}
	const double Now = GetServerWorldTimeSeconds();
	Calls.RemoveAll([Now](const FBFCall& Old) { return Now - Old.Time > CallSeconds; });
	FBFCall& New = Calls.AddDefaulted_GetRef();
	New.Side = Side;
	New.By = By;
	New.Phrase = static_cast<uint8>(Phrase);
	New.Time = Now;
	ForceNetUpdate();
}

TArray<FBFPing> ABFMatchState::GetPings(EBFSide Side) const
{
	const double Now = GetServerWorldTimeSeconds();
	return Pings.FilterByPredicate([Side, Now](const FBFPing& One) { return One.Side == Side && Now - One.Time <= PingSeconds; });
}

TArray<FBFCall> ABFMatchState::GetCalls(EBFSide Side) const
{
	const double Now = GetServerWorldTimeSeconds();
	return Calls.FilterByPredicate([Side, Now](const FBFCall& One) { return One.Side == Side && Now - One.Time <= CallSeconds; });
}

#undef LOCTEXT_NAMESPACE
