#include "Game/BFGameMode.h"

#include "AI/BFBotController.h"
#include "AI/BFNavGrid.h"
#include "Breachfall.h"
#include "Characters/BFOperatorBody.h"
#include "Game/BFCareer.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Game/BFMatchState.h"
#include "Game/BFOperators.h"
#include "Game/BFPlayerState.h"
#include "Gadgets/BFDrone.h"
#include "Gadgets/BFDroneKit.h"
#include "Gadgets/BFObservationTool.h"
#include "World/BFHostage.h"
#include "GameFramework/HUD.h"
#include "GameFramework/PlayerStart.h"
#include "GameFramework/PlayerState.h"
#include "Kismet/GameplayStatics.h"
#include "Player/BFCharacter.h"
#include "Player/BFPlayerController.h"
#include "UI/BFHUD.h"
#include "Weapons/BFImpactEffect.h"
#include "World/BFBomb.h"
#include "World/BFDefuser.h"
#include "World/BFMapInfo.h"
#include "World/BFWall.h"

#define LOCTEXT_NAMESPACE "BFGameMode"

ABFGameMode::ABFGameMode()
{
	PrimaryActorTick.bCanEverTick = true;
	DefaultPawnClass = ABFCharacter::StaticClass();
	PlayerControllerClass = ABFPlayerController::StaticClass();
	PlayerStateClass = ABFPlayerState::StaticClass();
	GameStateClass = ABFMatchState::StaticClass();
	HUDClass = ABFHUD::StaticClass();
}

TArray<FName> ABFGameMode::GetOperators(EBFSide Side)
{
	return BFOperators::OfSide(Side);
}

TArray<FText> ABFGameMode::GetEntries()
{
	if (const ABFMapInfo* Map = ABFMapInfo::Current())
	{
		TArray<FText> Names;
		for (const FBFMapEntry& Entry : Map->Entries)
		{
			Names.Add(Entry.Label);
		}
		return Names;
	}
	return { LOCTEXT("EntryStreet", "STRADA"), LOCTEXT("EntryPath", "VIALETTO"), LOCTEXT("EntryGarden", "GIARDINO") };
}

EBFSide ABFGameMode::GetPlayerSide() const
{
	const ABFMatchState* Match = GetGameState<ABFMatchState>();
	return Match && Match->GetRound() > 0 ? Match->GetSideOfTeam(0) : FirstSide;
}

ABFPlayerState* ABFGameMode::StateOf(const AController* Who) const
{
	return Who ? Who->GetPlayerState<ABFPlayerState>() : nullptr;
}

void ABFGameMode::InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage)
{
	Super::InitGame(MapName, Options, ErrorMessage);
	const FString SideOption = UGameplayStatics::ParseOption(Options, TEXT("Side"));
	bRandomSide = SideOption.Equals(TEXT("Random"), ESearchCase::IgnoreCase);
	FirstSide = bRandomSide ? (FMath::RandBool() ? EBFSide::Attack : EBFSide::Defense) : BFMatch::ParseSide(SideOption);
	Rules = FBFRules::FromOptions(Options);
	bPicking = UGameplayStatics::GetIntOption(Options, TEXT("Pick"), 0) != 0;
	bWithBots = UGameplayStatics::GetIntOption(Options, TEXT("Bots"), 1) != 0;
	FirstSite = UGameplayStatics::GetIntOption(Options, TEXT("Site"), 0);
	if (FirstSide != EBFSide::None)
	{
		PreloadOperators();
	}
}

void ABFGameMode::PreloadOperators()
{
	for (const EBFSide Side : { EBFSide::Attack, EBFSide::Defense })
	{
		// the recruits wear the bodies of these
		for (const FName& Callsign : BFOperators::Specialists(Side))
		{
			UBFOperatorBody::Preload(Callsign, Preloaded);
		}
	}
}

void ABFGameMode::HandleStartingNewPlayer_Implementation(APlayerController* NewPlayer)
{
	if (FirstSide == EBFSide::None)
	{
		Super::HandleStartingNewPlayer_Implementation(NewPlayer);
		return;
	}
	Team0.Add(NewPlayer);
	if (ABFPlayerState* State = StateOf(NewPlayer))
	{
		State->SetTeam(0);
	}
	// the match starts for everybody in StartPlay; whoever arrives later joins the round that is on
	const ABFMatchState* Match = GetGameState<ABFMatchState>();
	if (!HasMatchStarted() || !Match || Match->GetRound() <= 0)
	{
		return;
	}
	const EBFSide Side = Match->GetSideOfTeam(0);
	TArray<TObjectPtr<AController>>& Members = Side == EBFSide::Attack ? Attackers : Defenders;
	Members.Add(NewPlayer);
	Enlist(NewPlayer, Side, Members.Num() - 1);
	if (Side == EBFSide::Defense || Match->GetPhase() == EBFPhase::Action || Match->GetPhase() == EBFPhase::Planted)
	{
		SendIn(NewPlayer);
	}
	else if (Match->GetPhase() == EBFPhase::Droning)
	{
		LaunchFirstDrone(NewPlayer, Members.Num() - 1);
	}
}

void ABFGameMode::StartPlay()
{
	Super::StartPlay();
	ABFMatchState* Match = GetGameState<ABFMatchState>();
	if (!Match)
	{
		return;
	}
	if (FirstSide == EBFSide::None)
	{
		Match->StartPhase(EBFPhase::Free, 0.f);
		return;
	}
	Match->SetRules(Rules);
	if (bWithBots)
	{
		// in a ranked match the bots play at the player's level, otherwise at the one chosen
		const UBFCareer* Career = Rules.IsRanked() ? UBFCareer::Load() : nullptr;
		const float Skill = Career ? Career->GetBotSkill() : Rules.BotSkill;
		// where nobody chooses it, the enemies of a person follow how that person is doing; the comrades stay the same
		const bool bFollow = Rules.FollowsPlayer() && !Cast<ABFBotController>(Team0.IsEmpty() ? nullptr : Team0[0].Get()) && !Team0.IsEmpty();
		const float EnemySkill = bFollow ? UBFCareer::Load()->GetCasualSkill() : Skill;
		for (int32 Team = 0; Team < 2; ++Team)
		{
			TArray<TObjectPtr<AController>>& Members = Team == 0 ? Team0 : Team1;
			while (Members.Num() < Rules.TeamSize)
			{
				ABFBotController* Bot = GetWorld()->SpawnActor<ABFBotController>();
				if (!Bot)
				{
					break;
				}
				Bot->SetSkill(Team == 1 ? EnemySkill : Skill);
				Members.Add(Bot);
				if (ABFPlayerState* State = StateOf(Bot))
				{
					State->SetTeam(Team);
				}
			}
		}
	}
	BeginRound();
}

FName ABFGameMode::DefaultOperator(EBFSide Side, int32 Team, int32 Number) const
{
	// the side's operators in their order, without those banned or already spent, then the recruits
	const ABFMatchState* Match = GetGameState<ABFMatchState>();
	TArray<FName> Free;
	for (const FName& Name : BFOperators::Specialists(Side))
	{
		if (!Match || Match->IsOperatorAvailable(Team, Name))
		{
			Free.Add(Name);
		}
	}
	return Number < Free.Num() ? Free[Number] : BFOperators::RecruitCalled(Number - Free.Num() + 1);
}

void ABFGameMode::Enlist(AController* Who, EBFSide Side, int32 Number)
{
	if (ABFPlayerState* State = StateOf(Who))
	{
		State->Enlist(Side, DefaultOperator(Side, State->GetTeam(), Number));
		if (Side == EBFSide::Attack)
		{
			// the street and the side path of the villa, unless they choose otherwise; elsewhere one or two at each way in,
			// not the same ones every round
			const int32 Ways = GetEntries().Num();
			State->SetEntry(ABFMapInfo::Current() && Ways > 0 ? (Number + EntryTurn) % Ways : Number % 2);
		}
	}
}

// ---------------------------------------------------------------------------------------------
// starts
// ---------------------------------------------------------------------------------------------
AActor* ABFGameMode::FindStart(FName Tag, int32 Number, const FString& Part) const
{
	TArray<APlayerStart*> Found;
	for (TActorIterator<APlayerStart> It(GetWorld()); It; ++It)
	{
		if (It->PlayerStartTag == Tag && (Part.IsEmpty() || It->GetName().Contains(Part)))
		{
			Found.Add(*It);
		}
	}
	Found.Sort([](const APlayerStart& A, const APlayerStart& B) { return A.GetName() < B.GetName(); });
	return Found.IsEmpty() ? nullptr : Found[Number % Found.Num()];
}

AActor* ABFGameMode::FindEntryStart(FName Tag, AController* Who) const
{
	const ABFPlayerState* State = StateOf(Who);
	if (!State)
	{
		return nullptr;
	}
	// side by side with the attackers before them who chose the same way in
	int32 Slot = 0;
	for (const AController* Other : Attackers)
	{
		if (Other == Who)
		{
			break;
		}
		const ABFPlayerState* OtherState = StateOf(Other);
		Slot += OtherState && OtherState->GetEntry() == State->GetEntry() ? 1 : 0;
	}
	return FindStart(Tag, Slot, FString::Printf(TEXT("_E%d_"), State->GetEntry()));
}

AActor* ABFGameMode::ChoosePlayerStart_Implementation(AController* Player)
{
	const ABFPlayerState* State = StateOf(Player);
	if (State && State->GetSide() == EBFSide::Attack)
	{
		if (AActor* Start = FindEntryStart(TEXT("Attack"), Player))
		{
			return Start;
		}
		if (AActor* Start = FindStart(TEXT("Attack"), FMath::Max(Attackers.IndexOfByKey(Player), 0)))
		{
			return Start;
		}
	}
	else if (State && State->GetSide() == EBFSide::Defense)
	{
		// each defender in a room of the objective, by turns
		const int32 Number = FMath::Max(Defenders.IndexOfByKey(Player), 0);
		const ABFMatchState* Match = GetGameState<ABFMatchState>();
		const TArray<FName> Rooms = Match ? Match->GetObjectiveRooms() : TArray<FName>();
		if (Rooms.Num() > 0)
		{
			if (AActor* Start = FindStart(TEXT("Defense"), Number / Rooms.Num(), TEXT("_") + Rooms[Number % Rooms.Num()].ToString()))
			{
				return Start;
			}
		}
		if (AActor* Start = FindStart(TEXT("Defense"), Number))
		{
			return Start;
		}
	}
	// a map opened without a mission: the start without a side
	if (AActor* Start = FindStart(NAME_None, 0))
	{
		return Start;
	}
	return Super::ChoosePlayerStart_Implementation(Player);
}

void ABFGameMode::RestartPlayerAtPlayerStart(AController* NewPlayer, AActor* StartSpot)
{
	if (!NewPlayer || !StartSpot)
	{
		Super::RestartPlayerAtPlayerStart(NewPlayer, StartSpot);
		return;
	}
	// a little shorter than the body and lifted: an uneven lawn does not count as a wall
	const FRotator Facing(0.f, StartSpot->GetActorRotation().Yaw, 0.f);
	RestartPlayerAtTransform(NewPlayer, FTransform(Facing, FindRoom(StartSpot->GetActorLocation(), Facing.Yaw, FCollisionShape::MakeCapsule(38.f, 78.f), 14.f, 95.f)));
}

FVector ABFGameMode::FindRoom(const FVector& Origin, float Yaw, const FCollisionShape& Shape, float Lift, float Step, const TArray<FVector>& Taken, float Apart) const
{
	// the start itself if nothing stands there, else beside it in rings (first to the sides, then behind and in front),
	// where the shape fits and the start can see it: five operators share the two starts of a way in
	const FRotator Facing(0.f, Yaw, 0.f);
	FCollisionQueryParams Params(SCENE_QUERY_STAT(BFStartRoom), false);
	for (int32 Ring = 0; Ring <= 3; ++Ring)
	{
		const int32 Steps = Ring == 0 ? 1 : 8;
		for (int32 Turn = 0; Turn < Steps; ++Turn)
		{
			const FVector Offset = Ring == 0 ? FVector::ZeroVector : Facing.RotateVector(FRotator(0.f, 90.f + Turn * 45.f, 0.f).Vector() * (Ring * Step));
			const FVector Candidate = Origin + Offset;
			// what the overlap does not see (drones let the operators walk over them): the places given as taken
			if (Taken.ContainsByPredicate([&Candidate, Apart](const FVector& Other) { return FVector::Dist2D(Other, Candidate) < Apart; }))
			{
				continue;
			}
			if (!GetWorld()->OverlapBlockingTestByChannel(Candidate + FVector(0.f, 0.f, Lift), FQuat::Identity, ECC_Pawn, Shape, Params)
				&& (Ring == 0 || !GetWorld()->LineTraceTestByChannel(Origin, Candidate, ECC_Pawn, Params)))
			{
				return Candidate;
			}
		}
	}
	return Origin;
}

// ---------------------------------------------------------------------------------------------
// rounds
// ---------------------------------------------------------------------------------------------
void ABFGameMode::BeginRound()
{
	ABFMatchState* Match = GetGameState<ABFMatchState>();
	if (!Match)
	{
		return;
	}
	const int32 Round = Match->GetRound() + 1;
	const int32 AttackTeam = Rules.SideInRound(Round, FirstSide) == EBFSide::Attack ? 0 : 1;
	EntryTurn = FMath::RandRange(0, FMath::Max(GetEntries().Num() - 1, 0));
	if (Round > 1)
	{
		ResetWorld();
	}
	if (Hostage)
	{
		Hostage->Destroy();
		Hostage = nullptr;
	}
	bAreaTold = false;
	bAreaOvertime = false;
	Match->BeginRound(Round, AttackTeam);
	Match->SetHostage(nullptr);
	Attackers = AttackTeam == 0 ? Team0 : Team1;
	Defenders = AttackTeam == 0 ? Team1 : Team0;
	for (int32 Number = 0; Number < Attackers.Num(); ++Number)
	{
		Enlist(Attackers[Number], EBFSide::Attack, Number);
	}
	for (int32 Number = 0; Number < Defenders.Num(); ++Number)
	{
		Enlist(Defenders[Number], EBFSide::Defense, Number);
	}
	Match->SetReinforcements(Defenders.Num() * BFMatch::ReinforcementsPerDefender);
	ABFWall::PrepareAll(GetWorld(), !Rules.IsDeathmatch()); // boards on the windows, as the defence has left them
	for (TActorIterator<ABFBomb> It(GetWorld()); It; ++It)
	{
		It->SetArmed(false, 0);
	}
	UE_LOG(LogBreachfall, Display, TEXT("Match: round %d, team %d attacks (score %d-%d)"), Round, AttackTeam, Match->GetScore(0), Match->GetScore(1));
	if (bPicking && Rules.bBans && !bBansDone)
	{
		// before the first round: each team votes the ban of an operator it will face; a team of bots votes by itself
		for (int32 Team = 0; Team < 2; ++Team)
		{
			Match->SetBanVote(Team, NAME_None, false);
			const bool bPlayer = (Team == 0 ? Team0 : Team1).ContainsByPredicate([](const AController* Member) { return Member && Member->IsPlayerController(); });
			BanBotTime[Team] = bPlayer ? -1.f : FMath::FRandRange(3.f, 9.f);
		}
		Match->StartPhase(EBFPhase::Banning, BFMatch::BanSeconds);
		return;
	}
	StartPicking();
}

void ABFGameMode::StartPicking()
{
	ABFMatchState* Match = GetGameState<ABFMatchState>();
	BotChoiceTime.Reset();
	if (!Match || !bPicking)
	{
		FinishPicks();
		return;
	}
	for (const TArray<TObjectPtr<AController>>* Members : { &Team0, &Team1 })
	{
		for (AController* Member : *Members)
		{
			if (Member && !Member->IsPlayerController())
			{
				BotChoiceTime.Add(Member, FMath::FRandRange(1.5f, 6.f));
			}
		}
	}
	Match->StartPhase(EBFPhase::Picking, Rules.PickSeconds);
}

void ABFGameMode::ChooseBan(AController* Who, FName Callsign, bool bLock)
{
	ABFMatchState* Match = GetGameState<ABFMatchState>();
	const ABFPlayerState* State = StateOf(Who);
	if (!Match || !State || Match->GetPhase() != EBFPhase::Banning || Match->IsBanLocked(State->GetTeam()))
	{
		return;
	}
	// only a specialist of the side the team will face first (a recruit is for everybody)
	const int32 Team = State->GetTeam();
	if (!Callsign.IsNone() && !BFOperators::Specialists(Match->GetBanSide(Team)).Contains(Callsign))
	{
		return;
	}
	Match->SetBanVote(Team, Callsign, bLock);
}

void ABFGameMode::FinishBans()
{
	ABFMatchState* Match = GetGameState<ABFMatchState>();
	if (!Match)
	{
		return;
	}
	bBansDone = true;
	TArray<FText> Names;
	for (int32 Team = 0; Team < 2; ++Team)
	{
		const FName Vote = Match->GetBanVote(Team);
		if (!Vote.IsNone() && !Match->IsOperatorBanned(Vote))
		{
			Match->BanOperator(Vote);
			Names.Add(FText::FromName(Vote));
		}
		UE_LOG(LogBreachfall, Display, TEXT("Match: team %d bans %s"), Team, Vote.IsNone() ? TEXT("nobody") : *Vote.ToString());
	}
	// what the round had given them may be banned now
	for (int32 Number = 0; Number < Attackers.Num(); ++Number)
	{
		Enlist(Attackers[Number], EBFSide::Attack, Number);
	}
	for (int32 Number = 0; Number < Defenders.Num(); ++Number)
	{
		Enlist(Defenders[Number], EBFSide::Defense, Number);
	}
	Tell(EBFSide::None, Names.IsEmpty() ? LOCTEXT("NoBans", "NESSUN OPERATORE BANDITO")
		: FText::Format(LOCTEXT("Bans", "BANDITI PER TUTTA LA PARTITA: {0}"), FText::Join(INVTEXT("  ·  "), Names)), EBFNotice::Alert);
	StartPicking();
}

void ABFGameMode::ResetWorld()
{
	UWorld* World = GetWorld();
	for (const TArray<TObjectPtr<AController>>* Members : { &Team0, &Team1 })
	{
		for (AController* Member : *Members)
		{
			if (const ABFPlayerController* Player = Cast<ABFPlayerController>(Member))
			{
				Player->GetObservationTool()->Close();
			}
			if (Member && Member->GetPawn())
			{
				Member->UnPossess();
			}
		}
	}
	// what the round brought: operators, drones, the defuser, the dust in the air
	TArray<AActor*> Doomed;
	for (TActorIterator<AActor> It(World); It; ++It)
	{
		if (It->IsA<ABFCharacter>() || It->IsA<ABFDrone>() || It->IsA<ABFDefuser>() || It->IsA<ABFImpactEffect>())
		{
			Doomed.Add(*It);
		}
	}
	for (AActor* Actor : Doomed)
	{
		Actor->Destroy();
	}
	// every piece of the house made by this game goes back as it was: doors, windows, cameras, lights, walls, bombs
	const UPackage* Ours = ABFGameMode::StaticClass()->GetOutermost();
	int32 Count = 0;
	for (TActorIterator<AActor> It(World); It; ++It)
	{
		AActor* Actor = *It;
		if (IsValid(Actor) && Actor->GetClass()->GetOutermost() == Ours && !Actor->IsA<AController>() && !Actor->IsA<APawn>()
			&& !Actor->IsA<APlayerState>() && !Actor->IsA<AGameStateBase>() && !Actor->IsA<AGameModeBase>() && !Actor->IsA<AHUD>())
		{
			Actor->Reset();
			++Count;
		}
	}
	UE_LOG(LogBreachfall, Display, TEXT("Match: the house is as it was (%d pieces back in place, %d things taken away)"), Count, Doomed.Num());
}

void ABFGameMode::FinishPicks()
{
	ABFMatchState* Match = GetGameState<ABFMatchState>();
	if (!Match)
	{
		return;
	}
	const int32 DefenseTeam = 1 - Match->GetAttackTeam();
	if (Match->GetSite() == INDEX_NONE && Match->GetObjectiveCount() > 0)
	{
		TArray<int32> Open;
		for (int32 Site = 0; Site < Match->GetObjectiveCount(); ++Site)
		{
			if (!Match->IsSiteClosed(DefenseTeam, Site))
			{
				Open.Add(Site);
			}
		}
		// without choices (tools, tests) always the same one, so that the pictures are the same every time
		Match->SetSite(Open.IsEmpty() ? 0 : bPicking ? Open[FMath::RandRange(0, Open.Num() - 1)] : Open.Contains(FirstSite) ? FirstSite : Open[0]);
	}
	const TArray<ABFBomb*> Bombs = Match->GetSiteBombs();
	for (int32 Index = 0; Index < Bombs.Num(); ++Index)
	{
		Bombs[Index]->SetArmed(true, Index);
	}
	if (Rules.Objective == EBFObjective::Hostage)
	{
		SpawnHostage();
	}
	const bool bCarrier = Attackers.ContainsByPredicate([this](const AController* Who) { const ABFPlayerState* State = StateOf(Who); return State && State->CarriesDefuser(); });
	if (Rules.Objective != EBFObjective::Bomb)
	{
		for (AController* Attacker : Attackers)
		{
			if (ABFPlayerState* State = StateOf(Attacker))
			{
				State->SetCarriesDefuser(false); // no bombs, no defuser
			}
		}
	}
	else if (!bCarrier && Attackers.Num() > 0)
	{
		if (ABFPlayerState* First = StateOf(Attackers[0]))
		{
			First->SetCarriesDefuser(true);
		}
	}
	for (const TArray<TObjectPtr<AController>>* Members : { &Attackers, &Defenders })
	{
		for (AController* Member : *Members)
		{
			if (ABFPlayerState* State = StateOf(Member))
			{
				State->SetLocked(true);
			}
		}
	}
	UE_LOG(LogBreachfall, Display, TEXT("Match: %s, objective %s (%d bombs)"), *BFMatch::ObjectiveName(Rules.Objective).ToString(),
		*Match->GetObjectiveName(Match->GetSite()).ToString(), Bombs.Num());
	BeginDronePhase();
}

void ABFGameMode::BeginDronePhase()
{
	ABFMatchState* Match = GetGameState<ABFMatchState>();
	if (!Match)
	{
		return;
	}
	if (Rules.DroneSeconds <= 0.f)
	{
		// no drones: everybody straight into the fight
		for (AController* Defender : Defenders)
		{
			SendIn(Defender);
		}
		BeginAction();
		return;
	}
	Match->StartPhase(EBFPhase::Droning, Rules.DroneSeconds);
	for (AController* Defender : Defenders)
	{
		SendIn(Defender);
	}
	for (int32 Number = 0; Number < Attackers.Num(); ++Number)
	{
		LaunchFirstDrone(Attackers[Number], Number);
	}
	UE_LOG(LogBreachfall, Display, TEXT("Mission: drone phase, %.0f s, %d defender(s) in the house, %d attacker(s) with a drone outside"),
		Rules.DroneSeconds, Defenders.Num(), Attackers.Num());
}

void ABFGameMode::LaunchFirstDrone(AController* Who, int32 Number)
{
	const ABFPlayerState* State = StateOf(Who);
	const AActor* Start = FindEntryStart(TEXT("Drone"), Who);
	Start = Start ? Start : FindStart(TEXT("Drone"), Number);
	if (!State || !Start)
	{
		UE_LOG(LogBreachfall, Warning, TEXT("Mission: no place to launch the drones (a PlayerStart tagged Drone)"));
		return;
	}
	// beside the drones already on the ground there
	TArray<FVector> Taken;
	for (TActorIterator<ABFDrone> It(GetWorld()); It; ++It)
	{
		Taken.Add(It->GetActorLocation());
	}
	const FVector Where = FindRoom(Start->GetActorLocation(), Start->GetActorRotation().Yaw, FCollisionShape::MakeSphere(16.f), 6.f, 45.f, Taken, 40.f);
	ABFDrone* Drone = State->Drones->Launch(Where, Start->GetActorRotation().Yaw, FVector::ZeroVector);
	if (!Drone)
	{
		return;
	}
	if (const ABFPlayerController* Player = Cast<ABFPlayerController>(Who))
	{
		Player->GetObservationTool()->Open(Drone);
	}
	else
	{
		Who->Possess(Drone);
	}
}

void ABFGameMode::BeginAction()
{
	ABFMatchState* Match = GetGameState<ABFMatchState>();
	if (!Match)
	{
		return;
	}
	Match->StartPhase(EBFPhase::Action, Rules.ActionSeconds);
	bSuddenDeath = false;
	Returns.Reset();
	ABFPlayerState* Carrier = nullptr;
	for (AController* Attacker : Attackers)
	{
		if (const ABFPlayerController* Player = Cast<ABFPlayerController>(Attacker))
		{
			Player->GetObservationTool()->Close(); // the drone stays where it is and can be opened again
		}
		else if (Attacker)
		{
			Attacker->UnPossess();
		}
		SendIn(Attacker);
		ABFPlayerState* State = StateOf(Attacker);
		Carrier = State && State->CarriesDefuser() ? State : Carrier;
	}
	if (Carrier)
	{
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		if (ABFDefuser* Defuser = GetWorld()->SpawnActor<ABFDefuser>(ABFDefuser::StaticClass(), FTransform::Identity, Params))
		{
			Defuser->Carry(Carrier);
			Match->SetDefuser(Defuser);
		}
	}
	UE_LOG(LogBreachfall, Display, TEXT("Mission: action, %.0f s, the attackers have arrived (%s carries the defuser)"), Rules.ActionSeconds,
		Carrier ? *Carrier->GetCallsign().ToString() : TEXT("nobody"));
}

void ABFGameMode::SendIn(AController* Who)
{
	if (Who)
	{
		if (Who->GetPawn())
		{
			Who->UnPossess(); // never the drone's body for the operator
		}
		RestartPlayer(Who);
	}
}

void ABFGameMode::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	ABFMatchState* Match = GetGameState<ABFMatchState>();
	if (FirstSide == EBFSide::None || !Match)
	{
		return;
	}
	// the bots' map is drawn whole before anybody moves, still behind the loading of the map: left to the round, every search
	// of a way would stop to look at the ground
	if (bWithBots && Match->GetPhase() != EBFPhase::Ended)
	{
		if (UBFNavGrid* Grid = UBFNavGrid::Get(this))
		{
			const double Begun = FPlatformTime::Seconds();
			if (Grid->Warm(bMapDrawn ? 2.5f : 6000.f) && !bMapDrawn)
			{
				UE_LOG(LogBreachfall, Display, TEXT("The bots' map: %d places, drawn in %.2f s"), Grid->GetPlaceCount(), FPlatformTime::Seconds() - Begun);
			}
			bMapDrawn = true;
		}
	}
	const bool bTimeUp = Match->GetTimeLeft() <= 0.f;
	switch (Match->GetPhase())
	{
	case EBFPhase::Banning:
	{
		const float Elapsed = BFMatch::BanSeconds - Match->GetTimeLeft();
		for (int32 Team = 0; Team < 2; ++Team)
		{
			if (BanBotTime[Team] >= 0.f && Elapsed >= BanBotTime[Team] && !Match->IsBanLocked(Team))
			{
				// bots ban one of the side at random
				const TArray<FName> Choices = BFOperators::Specialists(Match->GetBanSide(Team));
				Match->SetBanVote(Team, Choices.IsEmpty() ? NAME_None : Choices[FMath::RandRange(0, Choices.Num() - 1)], true);
			}
		}
		if (bTimeUp || (Match->IsBanLocked(0) && Match->IsBanLocked(1)))
		{
			FinishBans();
		}
		break;
	}
	case EBFPhase::Picking:
	{
		UpdateBotChoices(DeltaSeconds);
		bool bAllLocked = true;
		for (const TArray<TObjectPtr<AController>>* Members : { &Attackers, &Defenders })
		{
			for (const AController* Member : *Members)
			{
				const ABFPlayerState* State = StateOf(Member);
				bAllLocked &= !State || State->IsLocked();
			}
		}
		if (bTimeUp || bAllLocked)
		{
			FinishPicks();
		}
		break;
	}
	case EBFPhase::Droning:
		UpdateObjective();
		if (bTimeUp)
		{
			BeginAction();
		}
		break;
	case EBFPhase::Action:
		UpdateObjective();
		if (Rules.IsDeathmatch())
		{
			UpdateReturns();
			if (bTimeUp && !bSuddenDeath)
			{
				const int32 Kills0 = Match->GetScore(0);
				const int32 Kills1 = Match->GetScore(1);
				if (Kills0 == Kills1)
				{
					// even at the end of the time: the next kill wins
					bSuddenDeath = true;
					Tell(EBFSide::None, LOCTEXT("SuddenDeath", "PARITÀ: VINCE LA PROSSIMA ELIMINAZIONE"), EBFNotice::Alert);
				}
				else
				{
					EndRound(Match->GetSideOfTeam(Kills0 > Kills1 ? 0 : 1), EBFRoundEnd::KillsReached);
				}
			}
			break;
		}
		if (bTimeUp && Rules.Objective == EBFObjective::Area)
		{
			// attackers in the room when the time is over: the round goes on until the room is theirs or they are out of it
			int32 InAttack = 0;
			int32 InDefense = 0;
			CountInArea(InAttack, InDefense);
			if (InAttack == 0)
			{
				EndRound(EBFSide::Defense, EBFRoundEnd::TimeUp);
			}
			else if (!bAreaOvertime)
			{
				bAreaOvertime = true;
				Tell(EBFSide::None, LOCTEXT("AreaOvertime", "TEMPO SCADUTO CON ATTACCANTI NELLA STANZA: SI CONTINUA"), EBFNotice::Alert);
			}
			break;
		}
		if (bTimeUp)
		{
			// a defuser already going onto a bomb when the time runs out is still in time
			bool bPlanting = false;
			for (TActorIterator<ABFCharacter> It(GetWorld()); It; ++It)
			{
				bPlanting |= It->GetSide() == EBFSide::Attack && !It->IsDown() && Cast<ABFBomb>(It->GetWorkTarget()) != nullptr;
			}
			if (!bPlanting)
			{
				EndRound(EBFSide::Defense, EBFRoundEnd::TimeUp);
			}
		}
		break;
	case EBFPhase::Planted:
		UpdateObjective();
		if (bTimeUp)
		{
			EndRound(EBFSide::Attack, EBFRoundEnd::DefuserDone);
		}
		break;
	case EBFPhase::RoundOver:
		if (bTimeUp)
		{
			BeginRound();
		}
		break;
	default:
		break;
	}
}

void ABFGameMode::SetTimeLeft(float Seconds)
{
	ABFMatchState* Match = GetGameState<ABFMatchState>();
	if (Match && Match->GetPhase() != EBFPhase::Free && Match->GetPhase() != EBFPhase::Ended)
	{
		Match->SetTimeLeft(Seconds);
	}
}

void ABFGameMode::EndRound(EBFSide Winner, EBFRoundEnd Why)
{
	ABFMatchState* Match = GetGameState<ABFMatchState>();
	if (!Match || !IsLive(Match->GetPhase()) || Winner == EBFSide::None)
	{
		return;
	}
	const int32 WinnerTeam = Winner == EBFSide::Attack ? Match->GetAttackTeam() : 1 - Match->GetAttackTeam();
	const int32 Score0 = Match->GetScore(0) + (WinnerTeam == 0 ? 1 : 0);
	const int32 Score1 = Match->GetScore(1) + (WinnerTeam == 1 ? 1 : 0);
	const bool bMatchOver = !Rules.IsEndless() && (Rules.IsDeathmatch() || Rules.HasWon(Score0, Score1) || Rules.HasWon(Score1, Score0)
		|| (Rules.GetMaxRounds() > 0 && Match->GetRound() >= Rules.GetMaxRounds()));
	if (Rules.bAttrition)
	{
		// who won the round leaves that operator behind
		for (const AController* Member : GetSideMembers(Winner))
		{
			if (const ABFPlayerState* State = StateOf(Member))
			{
				Match->SpendOperator(WinnerTeam, State->GetCallsign());
			}
		}
	}
	if (ABFDefuser* Defuser = Match->GetDefuser())
	{
		if (Why == EBFRoundEnd::DefuserDone)
		{
			Defuser->Finish();
		}
		else
		{
			Defuser->Freeze();
		}
	}
	for (TActorIterator<ABFCharacter> It(GetWorld()); It; ++It)
	{
		It->StopWork();
	}
	Match->FinishRound(Winner, Why, bMatchOver);
	FollowPlayer(WinnerTeam == 0);
	UE_LOG(LogBreachfall, Display, TEXT("Match: round %d to the %s (%s), %d-%d%s"), Match->GetRound(), Winner == EBFSide::Attack ? TEXT("attack") : TEXT("defence"),
		*BFMatch::EndName(Why).ToString(), Score0, Score1, bMatchOver ? TEXT(", the match is over") : TEXT(""));
}

void ABFGameMode::FollowPlayer(bool bWon)
{
	const APlayerController* Person = Team0.IsEmpty() ? nullptr : Cast<APlayerController>(Team0[0]);
	const ABFPlayerState* State = StateOf(Person);
	if (!Rules.FollowsPlayer() || !State || !bWithBots)
	{
		return;
	}
	UBFCareer* Career = UBFCareer::Load();
	Career->NoteCasualRound(bWon, State->GetKills() - KillsNoted, State->GetDeaths() - DeathsNoted);
	KillsNoted = State->GetKills();
	DeathsNoted = State->GetDeaths();
	for (const TObjectPtr<AController>& Member : Team1)
	{
		if (ABFBotController* Bot = Cast<ABFBotController>(Member))
		{
			Bot->SetSkill(Career->GetCasualSkill());
		}
	}
	UE_LOG(LogBreachfall, Display, TEXT("Match: the enemies follow the player, now at %.2f"), Career->GetCasualSkill());
}

// ---------------------------------------------------------------------------------------------
// operators out
// ---------------------------------------------------------------------------------------------
void ABFGameMode::NoteOperatorDown(ABFCharacter* Operator, AController* Killer, bool bHead)
{
	UE_LOG(LogBreachfall, Display, TEXT("Mission: %s is out"), Operator ? *Operator->GetCallsign().ToString() : TEXT("nobody"));
	// by name: whoever is looking through a drone has left the operator's body
	ABFPlayerState* Victim = nullptr;
	for (APlayerState* Anyone : GameState ? GameState->PlayerArray : TArray<TObjectPtr<APlayerState>>())
	{
		ABFPlayerState* State = Cast<ABFPlayerState>(Anyone);
		if (State && Operator && State->GetSide() == Operator->GetSide() && State->GetCallsign() == Operator->GetCallsign())
		{
			Victim = State;
		}
	}
	ABFMatchState* Match = GetGameState<ABFMatchState>();
	ABFPlayerState* KillerState = StateOf(Killer);
	if (Victim)
	{
		Victim->SetOut();
		Victim->AddDeath();
		const bool bComrade = KillerState && KillerState != Victim && KillerState->GetTeam() == Victim->GetTeam();
		if (KillerState && KillerState != Victim && !bComrade)
		{
			KillerState->AddKill();
		}
		// whoever hurt them before, of the other team, helped
		TSet<ABFPlayerState*> Helped;
		for (const TWeakObjectPtr<ABFPlayerState>& Hurt : Operator->GetHurtBy())
		{
			ABFPlayerState* Helper = Hurt.Get();
			if (Helper && Helper != KillerState && Helper->GetTeam() != Victim->GetTeam() && !Helped.Contains(Helper))
			{
				Helped.Add(Helper);
				Helper->AddAssist();
			}
		}
		if (bComrade && Rules.bFriendlyFire && !KillerState->HasReverseFire())
		{
			KillerState->SetReverseFire();
			if (ABFPlayerController* Player = Cast<ABFPlayerController>(Killer))
			{
				Player->Client_Notice(LOCTEXT("ReverseFire", "FUOCO AMICO: ORA I DANNI ALLA SQUADRA TORNANO A TE"), EBFNotice::Alert);
			}
		}
		if (Match)
		{
			FBFFeedLine Line;
			Line.Killer = KillerState && KillerState != Victim ? KillerState->GetCallsign() : NAME_None;
			Line.KillerTeam = KillerState ? static_cast<uint8>(KillerState->GetTeam()) : 0;
			Line.Victim = Victim->GetCallsign();
			Line.VictimTeam = static_cast<uint8>(Victim->GetTeam());
			Line.bHead = bHead;
			Line.bComrade = bComrade;
			Line.Time = Match->GetServerWorldTimeSeconds();
			Match->AddFeed(Line);
		}
		// the defuser falls with whoever carried it
		ABFDefuser* Defuser = Match ? Match->GetDefuser() : nullptr;
		if (Victim->CarriesDefuser() && Defuser && Defuser->GetState() == EBFDefuserState::Carried)
		{
			Victim->SetCarriesDefuser(false);
			Defuser->Drop(Operator->GetActorLocation());
			Tell(EBFSide::Attack, LOCTEXT("DefuserDropped", "DISINNESCATORE A TERRA: RACCOGLILO"), EBFNotice::Alert);
		}
		// deathmatch: a kill for the other team, even from a comrade's bullet, and back in the fight in a few seconds
		if (Rules.IsDeathmatch() && Match && Match->GetPhase() == EBFPhase::Action)
		{
			if (AController* Returning = Victim->GetOwningController())
			{
				const double At = Match->GetServerWorldTimeSeconds() + Rules.RespawnSeconds;
				Returns.Add(Returning, At);
				Victim->SetReturn(At);
			}
			CountKill(1 - Victim->GetTeam());
			return;
		}
	}
	CheckTheEnd();
}

void ABFGameMode::CountKill(int32 Team)
{
	ABFMatchState* Match = GetGameState<ABFMatchState>();
	if (!Match || Match->GetPhase() != EBFPhase::Action)
	{
		return;
	}
	Match->AddKillPoint(Team);
	if (bSuddenDeath || (Rules.KillsToWin > 0 && Match->GetScore(Team) >= Rules.KillsToWin))
	{
		EndRound(Match->GetSideOfTeam(Team), EBFRoundEnd::KillsReached);
	}
}

void ABFGameMode::UpdateReturns()
{
	const ABFMatchState* Match = GetGameState<ABFMatchState>();
	const double Now = Match ? Match->GetServerWorldTimeSeconds() : 0.0;
	TArray<AController*> Back;
	for (auto It = Returns.CreateIterator(); It; ++It)
	{
		AController* Who = It.Key().Get();
		if (!Who || Now >= It.Value())
		{
			if (Who)
			{
				Back.Add(Who);
			}
			It.RemoveCurrent();
		}
	}
	for (AController* Who : Back)
	{
		if (ABFPlayerState* State = StateOf(Who))
		{
			State->SetIn();
		}
		if (const ABFPlayerController* Player = Cast<ABFPlayerController>(Who))
		{
			Player->GetObservationTool()->Close();
		}
		// the old body goes away, the house would only fill up with them
		APawn* Old = Who->GetPawn();
		SendIn(Who);
		if (Old && Old != Who->GetPawn())
		{
			Old->Destroy();
		}
	}
}

void ABFGameMode::NoteHowItWent(const ABFCharacter* Operator, const AController* By) const
{
	// for the balance of a map: who had seen whom, from where and how far
	const ABFCharacter* Shooter = By ? Cast<ABFCharacter>(By->GetPawn()) : nullptr;
	if (!Shooter || Shooter == Operator)
	{
		return;
	}
	const ABFBotController* Mind = Cast<ABFBotController>(Operator->GetController());
	const FVector To = (Shooter->GetActorLocation() - Operator->GetActorLocation()).GetSafeNormal2D();
	const float Off = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(static_cast<float>(FVector::DotProduct(To, Operator->GetActorForwardVector())), -1.f, 1.f)));
	UE_LOG(LogBreachfall, Display, TEXT("FALL side=%s by=%s room=%s from=%s far=%.0f off=%.0f seen=%s moving=%.0f shooter_moving=%.0f left=%.0f at=%s mind=%s"), Operator->GetSide() == EBFSide::Attack ? TEXT("A") : TEXT("D"),
		*Shooter->GetCallsign().ToString(), *ABFMatchState::RoomAt(Operator->GetActorLocation()).ToString(), *ABFMatchState::RoomAt(Shooter->GetActorLocation()).ToString(),
		FVector::Dist(Shooter->GetActorLocation(), Operator->GetActorLocation()), Off, !Mind ? TEXT("?") : Mind->GetEnemy() == Shooter ? TEXT("yes") : Mind->GetEnemy() ? TEXT("other") : TEXT("no"),
		Operator->GetVelocity().Size2D(), Shooter->GetVelocity().Size2D(), GetGameState<ABFMatchState>() ? GetGameState<ABFMatchState>()->GetTimeLeft() : 0.f,
		*Operator->GetActorLocation().ToCompactString(), Mind ? *Mind->Describe() : TEXT("-"));
}

void ABFGameMode::NoteOperatorDowned(ABFCharacter* Operator, AController* By)
{
	if (!Operator)
	{
		return;
	}
	NoteHowItWent(Operator, By);
	UE_LOG(LogBreachfall, Display, TEXT("Mission: %s is on the floor"), *Operator->GetCallsign().ToString());
	const FText Text = FText::Format(LOCTEXT("MateDown", "{0} È A TERRA: RIALZALO"), FText::FromName(Operator->GetCallsign()));
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		ABFPlayerController* Player = Cast<ABFPlayerController>(It->Get());
		const ABFPlayerState* State = StateOf(Player);
		// the one on the floor is told by the display itself
		if (Player && State && State->GetSide() == Operator->GetSide() && State->GetCallsign() != Operator->GetCallsign())
		{
			Player->Client_Notice(Text, EBFNotice::Alert);
		}
	}
	CheckTheEnd();
}

void ABFGameMode::NoteOperatorRevived(ABFCharacter* Operator, ABFCharacter* By)
{
	if (!Operator)
	{
		return;
	}
	UE_LOG(LogBreachfall, Display, TEXT("Mission: %s is back on their feet"), *Operator->GetCallsign().ToString());
	Tell(Operator->GetSide(), By && By != Operator
		? FText::Format(LOCTEXT("MateUpBy", "{0} HA RIALZATO {1}"), FText::FromName(By->GetCallsign()), FText::FromName(Operator->GetCallsign()))
		: FText::Format(LOCTEXT("MateUp", "{0} È DI NUOVO IN PIEDI"), FText::FromName(Operator->GetCallsign())), EBFNotice::Good);
}

void ABFGameMode::CheckTheEnd()
{
	const ABFMatchState* Match = GetGameState<ABFMatchState>();
	if (FirstSide == EBFSide::None || !Match || !IsLive(Match->GetPhase()) || Rules.IsDeathmatch())
	{
		return;
	}
	// only those on their feet count: whoever is on the floor needs a comrade standing to get up again
	int32 Attack = 0;
	int32 Defense = 0;
	for (TActorIterator<ABFCharacter> It(GetWorld()); It; ++It)
	{
		Attack += !It->IsDown() && It->GetSide() == EBFSide::Attack ? 1 : 0;
		Defense += !It->IsDown() && It->GetSide() == EBFSide::Defense ? 1 : 0;
	}
	EBFSide Beaten = EBFSide::None;
	if (Defense == 0)
	{
		EndRound(EBFSide::Attack, EBFRoundEnd::DefendersOut);
		Beaten = EBFSide::Defense;
	}
	else if (Attack == 0 && Match->GetPhase() == EBFPhase::Action)
	{
		EndRound(EBFSide::Defense, EBFRoundEnd::AttackersOut); // with the defuser on a bomb the defenders must still switch it off
		Beaten = EBFSide::Attack;
	}
	// nobody is left to help those on the floor: they are out with the round
	if (Beaten != EBFSide::None)
	{
		TArray<ABFCharacter*> Floor;
		for (TActorIterator<ABFCharacter> It(GetWorld()); It; ++It)
		{
			if (It->IsDowned() && It->GetSide() == Beaten)
			{
				Floor.Add(*It);
			}
		}
		for (ABFCharacter* Operator : Floor)
		{
			Operator->BleedOut();
		}
	}
}

void ABFGameMode::PlayAgain()
{
	FString Options = TEXT("Side=") + (bRandomSide ? FString(TEXT("Random")) : BFMatch::SideOption(FirstSide));
	Options += TEXT("?") + Rules.ToOptions();
	Options += bPicking ? TEXT("?Pick=1") : TEXT("");
	UGameplayStatics::OpenLevel(this, FName(*UGameplayStatics::GetCurrentLevelName(this)), true, Options);
}

// ---------------------------------------------------------------------------------------------
// choices
// ---------------------------------------------------------------------------------------------
void ABFGameMode::Choose(AController* Who, FName Callsign)
{
	const ABFMatchState* Match = GetGameState<ABFMatchState>();
	ABFPlayerState* State = StateOf(Who);
	if (!Match || Match->GetPhase() != EBFPhase::Picking || !State || State->IsLocked() || !GetOperators(State->GetSide()).Contains(BFOperators::Base(Callsign))
		|| !Match->IsOperatorAvailable(State->GetTeam(), Callsign))
	{
		return;
	}
	if (BFOperators::IsRecruit(Callsign))
	{
		// any number of recruits: the first number nobody of the team has
		if (!BFOperators::IsRecruit(State->GetCallsign()))
		{
			int32 Number = 1;
			while (GetSideMembers(State->GetSide()).ContainsByPredicate([this, Number](const AController* Other)
				{ const ABFPlayerState* OtherState = StateOf(Other); return OtherState && OtherState->GetCallsign() == BFOperators::RecruitCalled(Number); }))
			{
				++Number;
			}
			State->Choose(BFOperators::RecruitCalled(Number));
		}
		return;
	}
	// an operator goes to one member of the team only: a comrade who has not decided yet gives it up
	for (AController* Other : GetSideMembers(State->GetSide()))
	{
		ABFPlayerState* OtherState = StateOf(Other);
		if (OtherState && OtherState != State && OtherState->GetCallsign() == Callsign)
		{
			if (OtherState->IsLocked())
			{
				return;
			}
			OtherState->Choose(State->GetCallsign());
		}
	}
	State->Choose(Callsign);
}

void ABFGameMode::ChooseWeapon(AController* Who, int32 Weapon)
{
	const ABFMatchState* Match = GetGameState<ABFMatchState>();
	ABFPlayerState* State = StateOf(Who);
	if (Match && Match->GetPhase() == EBFPhase::Picking && State && !State->IsLocked())
	{
		State->SetWeapon(Weapon);
	}
}

void ABFGameMode::ChooseSite(AController* Who, int32 Site)
{
	ABFMatchState* Match = GetGameState<ABFMatchState>();
	const ABFPlayerState* State = StateOf(Who);
	if (Match && Match->GetPhase() == EBFPhase::Picking && State && State->GetSide() == EBFSide::Defense
		&& Site >= 0 && Site < Match->GetObjectiveCount() && !Match->IsSiteClosed(State->GetTeam(), Site))
	{
		Match->SetSite(Site);
	}
}

void ABFGameMode::ChooseEntry(AController* Who, int32 Entry)
{
	const ABFMatchState* Match = GetGameState<ABFMatchState>();
	ABFPlayerState* State = StateOf(Who);
	if (Match && Match->GetPhase() == EBFPhase::Picking && State && State->GetSide() == EBFSide::Attack && !State->IsLocked() && GetEntries().IsValidIndex(Entry))
	{
		State->SetEntry(Entry);
	}
}

void ABFGameMode::ChooseDefuserCarrier(AController* Who)
{
	const ABFMatchState* Match = GetGameState<ABFMatchState>();
	ABFPlayerState* State = StateOf(Who);
	if (!Match || Match->GetPhase() != EBFPhase::Picking || !State || State->GetSide() != EBFSide::Attack)
	{
		return;
	}
	for (AController* Other : Attackers)
	{
		if (ABFPlayerState* OtherState = StateOf(Other))
		{
			OtherState->SetCarriesDefuser(OtherState == State);
		}
	}
}

void ABFGameMode::LockIn(AController* Who)
{
	const ABFMatchState* Match = GetGameState<ABFMatchState>();
	if (ABFPlayerState* State = StateOf(Who); State && Match && Match->GetPhase() == EBFPhase::Picking)
	{
		State->SetLocked(true);
	}
}

void ABFGameMode::UpdateBotChoices(float DeltaSeconds)
{
	ABFMatchState* Match = GetGameState<ABFMatchState>();
	if (!Match)
	{
		return;
	}
	const float Elapsed = Rules.PickSeconds - Match->GetTimeLeft();
	const bool bPlayerDefends = Defenders.ContainsByPredicate([](const AController* Who) { return Who && Who->IsPlayerController(); });
	for (const TPair<TWeakObjectPtr<AController>, float>& Bot : BotChoiceTime)
	{
		AController* Who = Bot.Key.Get();
		ABFPlayerState* State = StateOf(Who);
		if (!State || State->IsLocked() || Elapsed < Bot.Value)
		{
			continue;
		}
		// a team of bots chooses its site itself; with a player among the defenders, the player does
		if (State->GetSide() == EBFSide::Defense && !bPlayerDefends && Match->GetSite() == INDEX_NONE)
		{
			TArray<int32> Open;
			for (int32 Site = 0; Site < Match->GetObjectiveCount(); ++Site)
			{
				if (!Match->IsSiteClosed(State->GetTeam(), Site))
				{
					Open.Add(Site);
				}
			}
			if (Open.Num() > 0)
			{
				Match->SetSite(Open[FMath::RandRange(0, Open.Num() - 1)]);
			}
		}
		State->SetLocked(true);
	}
}

// ---------------------------------------------------------------------------------------------
// the objective
// ---------------------------------------------------------------------------------------------
void ABFGameMode::Tell(EBFSide Side, const FText& Text, EBFNotice Tone) const
{
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		ABFPlayerController* Player = Cast<ABFPlayerController>(It->Get());
		const ABFPlayerState* State = StateOf(Player);
		if (Player && (Side == EBFSide::None || (State && State->GetSide() == Side)))
		{
			Player->Client_Notice(Text, Tone);
		}
	}
}

void ABFGameMode::UpdateObjective()
{
	ABFMatchState* Match = GetGameState<ABFMatchState>();
	ObjectiveClock += GetWorld()->GetDeltaSeconds();
	if (!Match || ObjectiveClock < 0.2f)
	{
		return;
	}
	const float Step = ObjectiveClock;
	ObjectiveClock = 0.f;
	UWorld* World = GetWorld();

	// the attackers find the objective when a drone or an operator of theirs sees it: one of its bombs, the hostage, the
	// middle of the room
	if (!Match->IsSiteFound() && Match->GetSite() != INDEX_NONE)
	{
		TArray<AActor*> Eyes;
		for (AController* Attacker : Attackers)
		{
			if (const ABFPlayerState* State = StateOf(Attacker))
			{
				for (ABFDrone* Drone : State->Drones->GetDeployed())
				{
					Eyes.Add(Drone);
				}
			}
		}
		for (TActorIterator<ABFCharacter> It(World); It; ++It)
		{
			if (It->GetSide() == EBFSide::Attack && !It->IsDown())
			{
				Eyes.Add(*It);
			}
		}
		const TArray<FName> Rooms = Match->GetObjectiveRooms();
		for (const FVector& Target : GetObjectiveSights())
		{
			for (const AActor* Eye : Eyes)
			{
				FVector From;
				FRotator Looking;
				Eye->GetActorEyesViewPoint(From, Looking);
				const FVector To = Target - From;
				// inside the room of the area is as good as seeing its middle
				const bool bInside = Rules.Objective == EBFObjective::Area && Rooms.Contains(ABFMatchState::RoomAt(From));
				if (!bInside && (To.Size() > 2200.f || FVector::DotProduct(To.GetSafeNormal(), Looking.Vector()) < 0.5f))
				{
					continue;
				}
				FCollisionQueryParams Params(SCENE_QUERY_STAT(BFFindBomb), false, Eye);
				for (ABFBomb* Bomb : Match->GetSiteBombs())
				{
					Params.AddIgnoredActor(Bomb);
				}
				Params.AddIgnoredActor(Hostage.Get());
				if (bInside || !World->LineTraceTestByChannel(From, Target, ECC_Visibility, Params))
				{
					Match->SetSiteFound();
					Tell(EBFSide::Attack, FText::Format(LOCTEXT("SiteFound", "OBIETTIVO TROVATO: {0}"), Match->GetObjectiveName(Match->GetSite())), EBFNotice::Good);
					Tell(EBFSide::Defense, LOCTEXT("SiteSeen", "GLI ATTACCANTI HANNO TROVATO L'OBIETTIVO"), EBFNotice::Alert);
					break;
				}
			}
			if (Match->IsSiteFound())
			{
				break;
			}
		}
	}

	// the area: ten seconds of attackers alone in the room; with a defender in it too the clock stops, empty it goes back
	if (Rules.Objective == EBFObjective::Area && Match->GetPhase() == EBFPhase::Action && Match->GetSite() != INDEX_NONE)
	{
		int32 InAttack = 0;
		int32 InDefense = 0;
		CountInArea(InAttack, InDefense);
		float Progress = Match->GetAreaProgress();
		if (InAttack > 0 && InDefense == 0)
		{
			Progress += Step / AreaSeconds;
			if (!bAreaTold)
			{
				bAreaTold = true;
				Tell(EBFSide::Defense, LOCTEXT("AreaTaking", "GLI ATTACCANTI STANNO PRENDENDO LA STANZA: ENTRA"), EBFNotice::Alert);
			}
		}
		else if (InAttack == 0)
		{
			Progress -= 0.5f * Step / AreaSeconds;
		}
		Match->SetArea(FMath::Clamp(Progress, 0.f, 1.f), InAttack > 0 && InDefense > 0);
		if (Progress >= 1.f)
		{
			EndRound(EBFSide::Attack, EBFRoundEnd::AreaSecured);
			return;
		}
		if (bAreaOvertime && InAttack == 0)
		{
			EndRound(EBFSide::Defense, EBFRoundEnd::TimeUp);
			return;
		}
	}

	// the hostage out of the house, alive, with an attacker: the round to the attack
	if (Hostage && Hostage->IsAlive() && Hostage->GetEscort() && ABFMatchState::IsOutOfHouse(Hostage->GetActorLocation()) && IsLive(Match->GetPhase()))
	{
		EndRound(EBFSide::Attack, EBFRoundEnd::HostageRescued);
		return;
	}

	// an attacker who walks over the dropped defuser picks it up
	ABFDefuser* Defuser = Match->GetDefuser();
	if (Defuser && Defuser->GetState() == EBFDefuserState::Dropped)
	{
		for (TActorIterator<ABFCharacter> It(World); It; ++It)
		{
			const FVector Gap = It->GetActorLocation() - Defuser->GetActorLocation();
			if (It->GetSide() == EBFSide::Attack && !It->IsDown() && Gap.Size2D() < 110.f && FMath::Abs(Gap.Z) < 140.f)
			{
				if (ABFPlayerState* State = It->GetPlayerState<ABFPlayerState>())
				{
					State->SetCarriesDefuser(true);
					Defuser->Carry(State);
					Tell(EBFSide::Attack, FText::Format(LOCTEXT("DefuserTaken", "{0} HA IL DISINNESCATORE"), FText::FromName(State->GetCallsign())), EBFNotice::Good);
					break;
				}
			}
		}
	}
}

void ABFGameMode::NotePlanted(ABFBomb* Bomb, ABFCharacter* Planter)
{
	ABFMatchState* Match = GetGameState<ABFMatchState>();
	ABFDefuser* Defuser = Match ? Match->GetDefuser() : nullptr;
	if (!Match || !Defuser || !Bomb || Match->GetPhase() != EBFPhase::Action)
	{
		return;
	}
	if (ABFPlayerState* State = Planter ? Planter->GetPlayerState<ABFPlayerState>() : nullptr)
	{
		State->SetCarriesDefuser(false);
	}
	Defuser->Plant(Bomb, Planter);
	Match->SetSiteFound();
	Match->StartPhase(EBFPhase::Planted, BFMatch::FuseSeconds);
	Tell(EBFSide::Attack, LOCTEXT("PlantedAttack", "DISINNESCATORE PIAZZATO: DIFENDILO"), EBFNotice::Good);
	Tell(EBFSide::Defense, FText::Format(LOCTEXT("PlantedDefense", "DISINNESCATORE SULL'ORDIGNO {0}: SPEGNILO"), Bomb->GetLetter()), EBFNotice::Alert);
	UE_LOG(LogBreachfall, Display, TEXT("Match: defuser on bomb %s (%s)"), *Bomb->GetLetter().ToString(), *Bomb->Room.ToString());
}

void ABFGameMode::SpawnHostage()
{
	ABFMatchState* Match = GetGameState<ABFMatchState>();
	const TArray<FName> Rooms = Match ? Match->GetObjectiveRooms() : TArray<FName>();
	if (Rooms.IsEmpty())
	{
		return;
	}
	// where the bomb of that room stands (put away in this round), or the middle of the room
	FVector Where = ABFMatchState::GetRoomMiddle(Rooms[0]);
	float Yaw = 0.f;
	for (TActorIterator<ABFBomb> It(GetWorld()); It; ++It)
	{
		if (It->Room == Rooms[0])
		{
			Where = It->GetActorLocation();
			Yaw = static_cast<float>(It->GetActorRotation().Yaw) + 180.f;
		}
	}
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;
	Hostage = GetWorld()->SpawnActor<ABFHostage>(ABFHostage::StaticClass(), Where + FVector(0.f, 0.f, 92.f), FRotator(0.f, Yaw, 0.f), Params);
	Match->SetHostage(Hostage);
	UE_LOG(LogBreachfall, Display, TEXT("Match: the hostage is in %s"), *Rooms[0].ToString());
}

TArray<FVector> ABFGameMode::GetObjectiveSights() const
{
	const ABFMatchState* Match = GetGameState<ABFMatchState>();
	TArray<FVector> Sights;
	if (!Match)
	{
		return Sights;
	}
	switch (Rules.Objective)
	{
	case EBFObjective::Bomb:
		for (const ABFBomb* Bomb : Match->GetSiteBombs())
		{
			Sights.Add(Bomb->GetSightPoint());
		}
		break;
	case EBFObjective::Hostage:
		if (Hostage)
		{
			Sights.Add(Hostage->GetSightPoint());
		}
		break;
	case EBFObjective::Area:
		for (const FName& Room : Match->GetObjectiveRooms())
		{
			Sights.Add(ABFMatchState::GetRoomMiddle(Room, 110.f));
		}
		break;
	default:
		break;
	}
	return Sights;
}

void ABFGameMode::CountInArea(int32& OutAttackers, int32& OutDefenders) const
{
	OutAttackers = OutDefenders = 0;
	const ABFMatchState* Match = GetGameState<ABFMatchState>();
	const TArray<FName> Rooms = Match ? Match->GetObjectiveRooms() : TArray<FName>();
	for (TActorIterator<ABFCharacter> It(GetWorld()); It; ++It)
	{
		if (It->IsDown() || !Rooms.Contains(ABFMatchState::RoomAt(It->GetActorLocation())))
		{
			continue;
		}
		if (It->GetSide() == EBFSide::Attack)
		{
			++OutAttackers;
		}
		else if (It->GetSide() == EBFSide::Defense)
		{
			++OutDefenders;
		}
	}
}

void ABFGameMode::NoteHostageTaken(ABFHostage* Taken, ABFCharacter* By)
{
	ABFMatchState* Match = GetGameState<ABFMatchState>();
	if (!Match || !By)
	{
		return;
	}
	Match->SetSiteFound();
	Tell(EBFSide::Attack, FText::Format(LOCTEXT("HostageTaken", "{0} HA L'OSTAGGIO: PORTALO FUORI DALLA CASA"), FText::FromName(By->GetCallsign())), EBFNotice::Good);
	Tell(EBFSide::Defense, LOCTEXT("HostageMoving", "HANNO PRESO L'OSTAGGIO: NON FARLO USCIRE"), EBFNotice::Alert);
}

void ABFGameMode::NoteHostageKilled(ABFHostage* Killed, AController* Killer)
{
	ABFMatchState* Match = GetGameState<ABFMatchState>();
	if (!Match || !IsLive(Match->GetPhase()))
	{
		return;
	}
	// whoever killed the hostage loses; nobody known (a blast without an owner): the attack has failed
	const ABFPlayerState* By = StateOf(Killer);
	const EBFSide Winner = By && By->GetSide() != EBFSide::None ? BFMatch::Opponent(By->GetSide()) : EBFSide::Defense;
	UE_LOG(LogBreachfall, Display, TEXT("Match: the hostage was killed by %s"), By ? *By->GetCallsign().ToString() : TEXT("nobody"));
	EndRound(Winner, EBFRoundEnd::HostageKilled);
}

void ABFGameMode::NoteDefuserStopped(ABFCharacter* Who)
{
	const ABFMatchState* Match = GetGameState<ABFMatchState>();
	if (Match && Match->GetPhase() == EBFPhase::Planted)
	{
		EndRound(EBFSide::Defense, EBFRoundEnd::DefuserStopped);
	}
}

bool ABFGameMode::TakeReinforcement()
{
	ABFMatchState* Match = GetGameState<ABFMatchState>();
	if (Match && Match->GetPhase() == EBFPhase::Free)
	{
		return true; // free training: as many as one likes
	}
	if (!Match || Match->GetReinforcements() <= 0)
	{
		return false;
	}
	Match->SetReinforcements(Match->GetReinforcements() - 1);
	return true;
}

#undef LOCTEXT_NAMESPACE
