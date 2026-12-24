#include "UI/BFMissionView.h"

#include "Comms/BFWatchTool.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Game/BFMatchState.h"
#include "Game/BFPlayerState.h"
#include "Gadgets/BFDrone.h"
#include "Gadgets/BFObservationTool.h"
#include "Gadgets/BFSecurityCamera.h"
#include "World/BFBomb.h"
#include "World/BFDefuser.h"
#include "World/BFHostage.h"
#include "GameFramework/HUD.h"
#include "Player/BFCharacter.h"
#include "Player/BFPlayerController.h"

#define LOCTEXT_NAMESPACE "BFMissionView"

void FBFMissionView::Read(const ABFPlayerController* Player, float DeltaSeconds)
{
	Screen = EScreen::Nothing;
	Operator = nullptr;
	Team.Reset();
	Enemies.Reset();
	Marks.Reset();
	Drones.Reset();
	Devices.Reset();
	CamerasWorking = CamerasTotal = 0;
	bMission = bOut = bWatching = bDeviceIsDrone = bBoosting = bCanLeaveDevice = false;
	bDowned = bPressing = bHelped = false;
	BloodLeft = BleedSeconds = 0.f;
	DownedMates.Reset();
	Pings.Reset();
	Calls.Reset();
	MatesLeft = 0;
	ReplayKiller = ReplayWeapon = NAME_None;
	ReplayDistance = ReplayAlpha = 0.f;
	bSignal = true;
	BoostReserve = BoostRecharge = 0.f;
	RoundsWon.Reset();
	RoundSides.Reset();
	Feed.Reset();
	Rows.Reset();
	Objectives.Reset();
	ReturnLeft = AreaProgress = 0.f;
	bAreaContested = false;
	bMyMatchPoint = bTheirMatchPoint = bRanked = bScored = bOvertime = bRoundWon = bMatchOver = bMatchWon = bSiteFound = bCarrier = bWorking = false;
	Round = MyScore = TheirScore = Reinforcements = 0;
	WorkProgress = 0.f;
	RoundEnd = EBFRoundEnd::None;

	const ABFMatchState* Match = Player ? ABFMatchState::Get(Player) : nullptr;
	const ABFPlayerState* Me = Player ? Player->GetPlayerState<ABFPlayerState>() : nullptr;
	if (!Match)
	{
		return;
	}
	const UBFObservationTool* Tool = Player->GetObservationTool();
	const UBFWatchTool* Watch = Player->GetWatchTool();
	const AActor* View = Player->GetViewTarget();
	// "ShowHUD" in the console takes everything away, for a clean picture
	if (const AHUD* Display = Player->GetHUD(); !Player->IsPauseMenuOpen() && (!Display || Display->bShowHUD))
	{
		if (Tool->IsOpen() && View == Tool->GetDevice())
		{
			Screen = EScreen::Device;
		}
		else if (const ABFCharacter* Own = Cast<ABFCharacter>(Player->GetPawn()); Own && View == Own)
		{
			Screen = EScreen::Operator;
			Operator = Own;
		}
		else if (Watch->IsReplaying() && View == Watch->GetClip().Killer)
		{
			Screen = EScreen::Replay;
			ReplayKiller = Watch->GetClip().Killer->GetCallsign();
			ReplayWeapon = Watch->GetClip().Weapon;
			ReplayDistance = Watch->GetClip().Distance;
			ReplayAlpha = Watch->GetReplayAlpha();
		}
		else if (IsValid(Watch->GetWatched()) && View == Watch->GetWatched())
		{
			Screen = EScreen::Operator;
			Operator = Watch->GetWatched();
			bWatching = true;
		}
	}

	// the mission
	Side = Me ? Me->GetSide() : EBFSide::None;
	PhaseAge = Match->GetPhase() == Phase ? PhaseAge + DeltaSeconds : 0.f;
	Phase = Match->GetPhase();
	TimeLeft = Match->GetTimeLeft();
	PhaseLength = Match->GetPhaseLength();
	bMission = Side != EBFSide::None && Phase != EBFPhase::Free;
	if (!bMission)
	{
		return;
	}
	bOut = Me->IsOut();
	MatesLeft = bOut ? Watch->GetMates().Num() : 0;
	Pings = Match->GetPings(Side);
	Calls = Match->GetCalls(Side);

	// the floor: the player's own operator (also while looking through a device), and the comrades waiting for help
	const ABFCharacter* Mine = Cast<ABFCharacter>(Player->GetPawn());
	if (!Mine)
	{
		Mine = Tool->GetOperator();
	}
	if (Mine && Mine->IsDowned())
	{
		bDowned = true;
		BloodLeft = FMath::Clamp(Mine->GetBlood() / ABFCharacter::DownedBlood, 0.f, 1.f);
		BleedSeconds = Mine->GetBleedSecondsLeft();
		bPressing = Mine->IsPressingWound();
		bHelped = Mine->IsBeingRevived();
	}
	TSet<FName> Floor;
	for (TActorIterator<ABFCharacter> It(Player->GetWorld()); It; ++It)
	{
		if (!It->IsDowned() || It->GetSide() != Side)
		{
			continue;
		}
		Floor.Add(It->GetCallsign());
		if (*It != Mine)
		{
			FBFDownedMate& Mate = DownedMates.AddDefaulted_GetRef();
			Mate.Location = It->GetChest();
			Mate.Callsign = It->GetCallsign();
			Mate.Blood = FMath::Clamp(It->GetBlood() / ABFCharacter::DownedBlood, 0.f, 1.f);
			Mate.bHelped = It->IsBeingRevived();
		}
	}
	bWon = Match->GetResult() == (Side == EBFSide::Attack ? EBFResult::AttackWins : EBFResult::DefenseWins);
	bByTime = Match->EndedByTime();

	// rounds and score
	MyTeam = static_cast<uint8>(Me->GetTeam());
	Rules = Match->GetRules();
	bRanked = Match->IsRanked();
	bScored = Rules.IsDeathmatch() || Rules.RoundsToWin != 1;
	ReturnLeft = Me->GetReturnTime() > 0.0 ? static_cast<float>(FMath::Max(0.0, Me->GetReturnTime() - Match->GetServerWorldTimeSeconds())) : 0.f;
	Round = Match->GetRound();
	bOvertime = Match->IsOvertime();
	MyScore = Match->GetScore(MyTeam);
	TheirScore = Match->GetScore(1 - MyTeam);
	for (const FBFRoundRecord& Record : Match->GetHistory())
	{
		const bool bMine = Record.WinnerTeam == MyTeam;
		RoundsWon.Add(bMine);
		RoundSides.Add(bMine ? Record.WinnerSide : BFMatch::Opponent(Record.WinnerSide));
	}
	RoundEnd = Match->GetRoundEnd();
	const EBFSide Team0Now = Match->GetAttackTeam() == 0 ? EBFSide::Attack : EBFSide::Defense;
	const EBFSide Team0First = Rules.SideInRound(Round, EBFSide::Attack) == EBFSide::Attack ? Team0Now : BFMatch::Opponent(Team0Now);
	const EBFSide Team0Next = Rules.SideInRound(Round + 1, Team0First);
	NextSide = MyTeam == 0 ? Team0Next : BFMatch::Opponent(Team0Next);
	const bool bRounds = !Rules.IsDeathmatch() && Rules.RoundsToWin > 1;
	bMyMatchPoint = bRounds && Rules.HasWon(MyScore + 1, TheirScore);
	bTheirMatchPoint = bRounds && Rules.HasWon(TheirScore + 1, MyScore);
	bRoundWon = bWon;
	bMatchOver = Phase == EBFPhase::Ended;
	bMatchWon = bMatchOver && (bScored ? Match->GetMatchWinner() == MyTeam : bWon);
	Feed = Match->GetFeed();
	Now = Match->GetServerWorldTimeSeconds();
	for (const APlayerState* Anyone : Match->PlayerArray)
	{
		if (const ABFPlayerState* State = Cast<ABFPlayerState>(Anyone); State && State->GetSide() != EBFSide::None)
		{
			FBFScoreRow& Row = Rows.AddDefaulted_GetRef();
			Row.Callsign = State->GetCallsign();
			Row.Team = State->GetTeam();
			Row.Kills = State->GetKills();
			Row.Deaths = State->GetDeaths();
			Row.Assists = State->GetAssists();
			Row.bOut = State->IsOut();
			Row.bPlayer = State == Me;
			Row.bCarrier = State->CarriesDefuser() && State->GetTeam() == MyTeam;
			Row.bBot = State->IsABot();
		}
	}
	Rows.StableSort([](const FBFScoreRow& A, const FBFScoreRow& B) { return A.Kills != B.Kills ? A.Kills > B.Kills : A.Deaths < B.Deaths; });

	// the objective: the defence knows its bombs, the attack once it has seen them
	SiteName = Match->GetSite() != INDEX_NONE ? Match->GetObjectiveName(Match->GetSite()) : FText::GetEmpty();
	bSiteFound = Side == EBFSide::Defense || Match->IsSiteFound();
	bCarrier = Me->CarriesDefuser();
	Reinforcements = Match->GetReinforcements();
	const ABFDefuser* Defuser = Match->GetDefuser();
	const bool bPlanted = Defuser && Defuser->GetState() == EBFDefuserState::Planted;
	if (bSiteFound && Phase != EBFPhase::Picking)
	{
		for (const ABFBomb* Bomb : Match->GetSiteBombs())
		{
			if (Bomb && Bomb->IsArmed())
			{
				FBFObjectivePoint& Point = Objectives.AddDefaulted_GetRef();
				Point.Location = Bomb->GetSightPoint();
				Point.Letter = Bomb->GetLetter();
				Point.bHot = bPlanted && Defuser->GetBomb() == Bomb;
			}
		}
	}
	// the hostage and the room of the area, once known
	AreaProgress = Match->GetAreaProgress();
	bAreaContested = Match->IsAreaContested();
	if (bSiteFound && Phase != EBFPhase::Picking && Phase != EBFPhase::Banning)
	{
		if (const ABFHostage* Hostage = Match->GetHostage(); Hostage && Hostage->IsAlive())
		{
			FBFObjectivePoint& Point = Objectives.AddDefaulted_GetRef();
			Point.Location = Hostage->GetSightPoint() + FVector(0.f, 0.f, 24.f);
			Point.Symbol = TEXT("ico_user");
			Point.bHot = Hostage->GetEscort() != nullptr;
		}
		if (Rules.Objective == EBFObjective::Area && Match->GetSite() != INDEX_NONE)
		{
			for (const FName& Room : Match->GetObjectiveRooms())
			{
				FBFObjectivePoint& Point = Objectives.AddDefaulted_GetRef();
				Point.Location = ABFMatchState::GetRoomMiddle(Room, 130.f);
				Point.Symbol = TEXT("ico_target");
				Point.bHot = AreaProgress > 0.f;
			}
		}
	}
	// the defuser on the floor: the attack always knows where it is; once at work everybody hears it
	if (Defuser && (bPlanted || (Defuser->GetState() == EBFDefuserState::Dropped && Side == EBFSide::Attack)))
	{
		FBFObjectivePoint& Point = Objectives.AddDefaulted_GetRef();
		Point.Location = Defuser->GetSightPoint();
		Point.bDefuser = true;
		Point.bHot = bPlanted;
	}
	if (const ABFCharacter* Own = Cast<ABFCharacter>(Player->GetPawn()); Own && Own->IsWorking())
	{
		bWorking = true;
		WorkProgress = Own->GetWorkProgress();
		WorkText = Own->GetWorkText();
	}
	Marks = Match->GetMarks(Side);
	for (const FBFMark& Mark : Marks)
	{
		if (const ABFCharacter* Seen = Cast<ABFCharacter>(Mark.Target.Get()))
		{
			Known.Add(Seen->GetCallsign());
		}
	}
	for (const APlayerState* Anyone : Match->PlayerArray)
	{
		const ABFPlayerState* State = Cast<ABFPlayerState>(Anyone);
		if (State && State->GetSide() != EBFSide::None)
		{
			FBFTeamCell Cell;
			Cell.Callsign = State->GetCallsign();
			Cell.bPlayer = State == Me;
			Cell.bOut = State->IsOut();
			Cell.bDowned = !Cell.bOut && State->GetSide() == Side && Floor.Contains(Cell.Callsign);
			Cell.bKnown = State->GetSide() == Side || Cell.bOut || Known.Contains(Cell.Callsign);
			(State->GetSide() == Side ? Team : Enemies).Add(Cell);
		}
	}
	// the player next to the clock, then the others
	Team.StableSort([](const FBFTeamCell& A, const FBFTeamCell& B) { return A.bPlayer && !B.bPlayer; });

	// drones and cameras
	const AActor* Open = Tool->GetDevice();
	bCanLeaveDevice = Tool->CanClose();
	bSignal = !Open || Tool->HasSignal();
	if (Side == EBFSide::Attack)
	{
		for (const FBFDroneUnit& Unit : Me->Drones->GetUnits())
		{
			Drones.Add(Unit.State);
			if (Unit.State != EBFDroneState::Carried)
			{
				FBFDeviceCell& Cell = Devices.AddDefaulted_GetRef();
				Cell.Name = FText::Format(LOCTEXT("Drone", "DRONE {0}"), Drones.Num());
				Cell.bWorking = Unit.State == EBFDroneState::Deployed;
				Cell.bOpen = Open && Unit.Drone == Open;
			}
		}
	}
	else
	{
		TArray<const ABFSecurityCamera*> Cameras;
		for (TActorIterator<ABFSecurityCamera> It(Player->GetWorld()); It; ++It)
		{
			Cameras.Add(*It);
		}
		Cameras.Sort([](const ABFSecurityCamera& A, const ABFSecurityCamera& B) { return A.Order < B.Order; });
		for (const ABFSecurityCamera* Camera : Cameras)
		{
			FBFDeviceCell& Cell = Devices.AddDefaulted_GetRef();
			Cell.Name = Camera->DeviceName;
			Cell.bWorking = !Camera->IsBroken();
			Cell.bOpen = Camera == Open;
			CamerasWorking += Cell.bWorking ? 1 : 0;
		}
		CamerasTotal = Cameras.Num();
	}
	const FBFDeviceCell* Opened = Devices.FindByPredicate([](const FBFDeviceCell& One) { return One.bOpen; });
	if (Opened || LastOpen != Open)
	{
		OpenDevice = Opened ? Opened->Name : FText::GetEmpty();
	}
	LastOpen = Open;
	if (const ABFDrone* Drone = Cast<ABFDrone>(Open))
	{
		const double ServerNow = Match->GetServerWorldTimeSeconds();
		bDeviceIsDrone = true;
		bBoosting = Drone->IsBoosting();
		BoostReserve = Drone->GetBoost().GetReserve(ServerNow);
		BoostRecharge = Drone->GetBoost().GetRecharge(ServerNow);
	}
}

FText FBFMissionView::Clock(float Seconds)
{
	const int32 Whole = FMath::Max(0, FMath::CeilToInt32(Seconds - 0.001f));
	return FText::FromString(FString::Printf(TEXT("%d:%02d"), Whole / 60, Whole % 60));
}

FText FBFMissionView::GetRoundName() const
{
	if (Rules.IsDeathmatch())
	{
		return FText::Format(LOCTEXT("KillsName", "PRIMI A {0}"), Rules.KillsToWin);
	}
	return bOvertime ? FText::Format(LOCTEXT("RoundOvertime", "ROUND {0} · SUPPLEMENTARI"), Round) : FText::Format(LOCTEXT("RoundName", "ROUND {0}"), Round);
}

FText FBFMissionView::GetRoundTitle() const
{
	return bRoundWon ? LOCTEXT("RoundWon", "ROUND VINTO") : LOCTEXT("RoundLost", "ROUND PERSO");
}

FText FBFMissionView::GetRoundText() const
{
	return BFMatch::EndName(RoundEnd);
}

FText FBFMissionView::GetPhaseTitle() const
{
	if (Rules.IsDeathmatch())
	{
		return BFMatch::ObjectiveName(EBFObjective::Deathmatch);
	}
	if (Phase == EBFPhase::Action && Rules.Objective == EBFObjective::Area)
	{
		return Side == EBFSide::Attack ? LOCTEXT("AreaAttack", "PRENDI LA STANZA") : LOCTEXT("AreaDefense", "TIENI LA STANZA");
	}
	if (Phase == EBFPhase::Action && Rules.Objective == EBFObjective::Hostage)
	{
		return Side == EBFSide::Attack ? LOCTEXT("HostageAttack", "LIBERA L'OSTAGGIO") : LOCTEXT("HostageDefense", "TIENI L'OSTAGGIO");
	}
	if (Phase == EBFPhase::Planted)
	{
		return Side == EBFSide::Attack ? LOCTEXT("PlantedAttack", "DIFENDI IL DISINNESCATORE") : LOCTEXT("PlantedDefense", "SPEGNI IL DISINNESCATORE");
	}
	if (Phase == EBFPhase::Droning)
	{
		return Side == EBFSide::Attack ? LOCTEXT("DroningAttack", "TROVA I DIFENSORI") : LOCTEXT("DroningDefense", "DRONI IN ARRIVO");
	}
	return Side == EBFSide::Attack ? LOCTEXT("ActionAttack", "ENTRA IN AZIONE") : LOCTEXT("ActionDefense", "DIFENDI LA CASA");
}

FText FBFMissionView::GetPhaseText() const
{
	if (Rules.IsDeathmatch())
	{
		return LOCTEXT("DeathmatchText", "Elimina più nemici che puoi: chi cade torna in gioco dopo pochi secondi");
	}
	if (Phase == EBFPhase::Action && Rules.Objective == EBFObjective::Area)
	{
		return Side == EBFSide::Attack
			? FText::Format(LOCTEXT("AreaAttackText", "Entra in {0} e restaci dieci secondi senza difensori dentro"), SiteName)
			: FText::Format(LOCTEXT("AreaDefenseText", "Non lasciare {0} agli attaccanti: basta un difensore dentro per fermarli"), SiteName);
	}
	if (Phase == EBFPhase::Action && Rules.Objective == EBFObjective::Hostage)
	{
		return Side == EBFSide::Attack
			? FText::Format(LOCTEXT("HostageAttackText", "L'ostaggio è in {0}: raggiungilo, tieni premuto F e portalo fuori dalla casa"), SiteName)
			: LOCTEXT("HostageDefenseText", "Non farlo portare fuori. Attento: chi uccide l'ostaggio perde il round");
	}
	if (Phase == EBFPhase::Planted)
	{
		return Side == EBFSide::Attack ? LOCTEXT("PlantedAttackText", "Il disinnescatore lavora: tienilo acceso fino alla fine")
			: LOCTEXT("PlantedDefenseText", "Raggiungilo e tieni premuto F per spegnerlo prima che finisca");
	}
	if (Phase == EBFPhase::Droning)
	{
		return Side == EBFSide::Attack ? LOCTEXT("DroningAttackText", "Hai un minuto: entra con il drone, trova l'obiettivo e chi lo difende")
			: LOCTEXT("DroningDefenseText", "Per un minuto gli attaccanti ti cercano con i droni: rinforza i muri e distruggi i droni");
	}
	return Side == EBFSide::Attack ? LOCTEXT("ActionAttackText", "Piazza il disinnescatore sull'ordigno o elimina i difensori")
		: LOCTEXT("ActionDefenseText", "Proteggi l'obiettivo fino allo scadere del tempo");
}

FText FBFMissionView::GetEndTitle() const
{
	return (bScored ? bMatchWon : bWon) ? LOCTEXT("Won", "VITTORIA") : LOCTEXT("Lost", "SCONFITTA");
}

FText FBFMissionView::GetEndText() const
{
	if (Rules.IsDeathmatch())
	{
		return FText::Format(LOCTEXT("FinalKills", "Eliminazioni {0} – {1}"), MyScore, TheirScore);
	}
	if (bScored)
	{
		// the same words for both teams: the score of the winners first
		const int32 High = FMath::Max(MyScore, TheirScore);
		const int32 Low = FMath::Min(MyScore, TheirScore);
		return FText::Format(LOCTEXT("FinalScore", "Risultato finale {0} – {1} · {2}"), High, Low, BFMatch::EndName(RoundEnd));
	}
	return BFMatch::EndName(RoundEnd);
}

#undef LOCTEXT_NAMESPACE
