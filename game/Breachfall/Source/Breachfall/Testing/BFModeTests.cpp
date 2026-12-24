// The kinds of match: their rules in the address of the map, the secure area, the hostage, the deathmatch, one against
// one, five against five.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Testing/BFTestMission.h"

#include "Game/BFOperators.h"
#include "GameFramework/DamageType.h"
#include "Kismet/GameplayStatics.h"
#include "World/BFHostage.h"

namespace BFModeTest
{
	const TCHAR* Villa = TEXT("/Game/Maps/L_TestRange");

	/** On its feet at a point of the floor. */
	void Put(ACharacter* Who, const FVector& Floor)
	{
		const float Half = Who->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
		Who->SetActorLocation(FVector(Floor.X, Floor.Y, Floor.Z + Half + 2.f), false, nullptr, ETeleportType::TeleportPhysics);
	}

	/** The middle of a room's floor, moved a little. */
	FVector InRoom(FName Room, const FVector& Offset = FVector::ZeroVector)
	{
		const FBox Box = ABFMatchState::GetRoomBox(Room);
		return FVector(Box.GetCenter().X, Box.GetCenter().Y, Box.Min.Z) + Offset;
	}

	/** A room of the villa that is not this one. */
	FName OtherRoom(FName Room)
	{
		for (const FName& Other : ABFMatchState::GetRooms())
		{
			if (Other != Room)
			{
				return Other;
			}
		}
		return NAME_None;
	}

	ABFPlayerState* StateOf(const ACharacter* Who)
	{
		return Who ? Who->GetPlayerState<ABFPlayerState>() : nullptr;
	}

	/** The operator a team plays in this round (one against one: the only one). */
	FName OperatorOf(const ABFMatchState* Match, int32 Team)
	{
		for (APlayerState* Player : Match->PlayerArray)
		{
			const ABFPlayerState* State = Cast<ABFPlayerState>(Player);
			if (State && State->GetTeam() == Team)
			{
				return State->GetCallsign();
			}
		}
		return NAME_None;
	}

	const FBFRoundRecord* LastRound(const ABFMatchState* Match)
	{
		return Match->GetHistory().IsEmpty() ? nullptr : &Match->GetHistory().Last();
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBFRulesAddressTest, "Breachfall.Modes.RulesInTheAddress", BFMissionTest::Flags)
bool FBFRulesAddressTest::RunTest(const FString& Parameters)
{
	// every kind of match comes back the same from its options, with the question mark of a map's address or without it
	const FBFRules All[] = { FBFRules::For(EBFMode::Quick), FBFRules::For(EBFMode::Unranked), FBFRules::For(EBFMode::Ranked), FBFRules::For(EBFMode::Training),
		FBFRules::For(EBFMode::Custom), FBFRules::Arcade(0), FBFRules::Arcade(1), FBFRules::Arcade(2), FBFRules::Arcade(3) };
	for (const FBFRules& Rules : All)
	{
		const FString Options = Rules.ToOptions();
		const FString At = Options + TEXT(": ");
		for (const FString& Address : { Options, TEXT("?") + Options })
		{
			const FBFRules Back = FBFRules::FromOptions(Address);
			TestEqual(*(At + TEXT("the kind")), Back.Mode, Rules.Mode);
			TestEqual(*(At + TEXT("the objective")), Back.Objective, Rules.Objective);
			TestEqual(*(At + TEXT("the teams")), static_cast<int32>(Back.TeamSize), static_cast<int32>(Rules.TeamSize));
			TestEqual(*(At + TEXT("the rounds")), static_cast<int32>(Back.RoundsToWin), static_cast<int32>(Rules.RoundsToWin));
			TestEqual(*(At + TEXT("the sides")), static_cast<int32>(Back.RoundsPerHalf), static_cast<int32>(Rules.RoundsPerHalf));
			TestEqual(*(At + TEXT("the time")), Back.ActionSeconds, Rules.ActionSeconds);
			TestEqual(*(At + TEXT("the drones")), Back.DroneSeconds, Rules.DroneSeconds);
			TestEqual(*(At + TEXT("attrition")), Back.bAttrition, Rules.bAttrition);
			TestEqual(*(At + TEXT("friendly fire")), Back.bFriendlyFire, Rules.bFriendlyFire);
			TestEqual(*(At + TEXT("the kills")), Back.KillsToWin, Rules.KillsToWin);
			TestEqual(*(At + TEXT("heads only")), Back.bHeadshotsOnly, Rules.bHeadshotsOnly);
		}
		TestFalse(*(At + TEXT("described in a line")), Rules.Describe().IsEmpty());
	}

	// a custom match as the menu writes it
	const FBFRules Mine = FBFRules::FromOptions(TEXT("Mode=Custom?Goal=Hostage?Team=3?Win=3?Time=240?FF=1"));
	TestEqual(TEXT("Custom: the hostage"), Mine.Objective, EBFObjective::Hostage);
	TestEqual(TEXT("Custom: three a side"), static_cast<int32>(Mine.TeamSize), 3);
	TestEqual(TEXT("Custom: the first to three"), static_cast<int32>(Mine.RoundsToWin), 3);
	TestEqual(TEXT("Custom: sides change after two rounds"), static_cast<int32>(Mine.RoundsPerHalf), 2);
	TestEqual(TEXT("Custom: four minutes"), Mine.ActionSeconds, 240.f);
	TestTrue(TEXT("Custom: friendly fire"), Mine.bFriendlyFire);
	// a deathmatch chosen by the player: the kills grow with the teams, no drone phase, back after five seconds
	const FBFRules Kills = FBFRules::FromOptions(TEXT("Mode=Custom?Goal=Deathmatch?Team=2"));
	TestEqual(TEXT("Deathmatch: thirty kills for two a side"), Kills.KillsToWin, 30);
	TestEqual(TEXT("Deathmatch: back after five seconds"), Kills.RespawnSeconds, 5.f);
	TestEqual(TEXT("Deathmatch: no drone phase"), Kills.DroneSeconds, 0.f);
	// the arcade
	TestTrue(TEXT("One against one: who wins a round leaves that operator"), FBFRules::Arcade(1).bAttrition && FBFRules::Arcade(1).TeamSize == 1);
	TestTrue(TEXT("Three against three: the first to three"), FBFRules::Arcade(2).TeamSize == 3 && FBFRules::Arcade(2).RoundsToWin == 3);
	TestTrue(TEXT("Team deathmatch: seventy-five kills"), FBFRules::Arcade(0).IsDeathmatch() && FBFRules::Arcade(0).KillsToWin == 75);
	TestTrue(TEXT("Heads only: a deathmatch"), FBFRules::Arcade(3).IsDeathmatch() && FBFRules::Arcade(3).bHeadshotsOnly && !FBFRules::Arcade(0).bHeadshotsOnly);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBFSecureAreaTest, "Breachfall.Modes.SecureArea", BFMissionTest::Flags)
bool FBFSecureAreaTest::RunTest(const FString& Parameters)
{
	using namespace BFModeTest;
	{
		BFMissionTest::FScopedMission Mission(true, Villa, TEXT("Mode=Custom?Goal=Area?Win=1"));
		ABFGameMode* Mode = Mission.Mode;
		ABFMatchState* Match = Mission.Match;
		if (!TestNotNull(TEXT("Game mode"), Mode) || !TestNotNull(TEXT("Match"), Match))
		{
			return false;
		}
		TestEqual(TEXT("The objective"), Match->GetRules().Objective, EBFObjective::Area);
		TestEqual(TEXT("Four rooms to choose from"), Match->GetObjectiveCount(), 4);
		const TArray<FName> Rooms = Match->GetObjectiveRooms();
		if (!TestEqual(TEXT("One room"), Rooms.Num(), 1))
		{
			return false;
		}
		TestEqual(TEXT("No bombs"), Match->GetSiteBombs().Num(), 0);
		for (const ABFCharacter* Defender : Mission.Operators(EBFSide::Defense))
		{
			TestEqual(TEXT("The defenders start in the room"), ABFMatchState::RoomAt(Defender->GetActorLocation()).ToString(), Rooms[0].ToString());
		}

		Mode->SetTimeLeft(0.f);
		Mission.Run(0.2f);
		TestEqual(TEXT("The action"), Match->GetPhase(), EBFPhase::Action);
		TestNull(TEXT("No defuser"), Match->GetDefuser());
		const TArray<ABFCharacter*> Attackers = Mission.Operators(EBFSide::Attack);
		const TArray<ABFCharacter*> Defenders = Mission.Operators(EBFSide::Defense);
		if (!TestEqual(TEXT("Two attackers"), Attackers.Num(), 2) || !TestEqual(TEXT("Two defenders"), Defenders.Num(), 2))
		{
			return false;
		}
		// the defenders in another room, an attacker alone in this one
		const FName Away = OtherRoom(Rooms[0]);
		Put(Defenders[0], InRoom(Away, FVector(-60.f, 0.f, 0.f)));
		Put(Defenders[1], InRoom(Away, FVector(60.f, 0.f, 0.f)));
		Put(Attackers[0], InRoom(Rooms[0]));
		Mission.Run(5.f);
		TestEqual(TEXT("Half the room in five seconds"), Match->GetAreaProgress(), 0.5f, 0.07f);
		TestFalse(TEXT("Not contested"), Match->IsAreaContested());
		TestEqual(TEXT("Still the action"), Match->GetPhase(), EBFPhase::Action);

		// a defender comes in: the clock stops
		Put(Defenders[0], InRoom(Rooms[0], FVector(80.f, 80.f, 0.f)));
		Mission.Run(0.5f);
		const float Held = Match->GetAreaProgress();
		Mission.Run(3.f);
		TestTrue(TEXT("Contested"), Match->IsAreaContested());
		TestEqual(TEXT("The clock stops while both are in"), Match->GetAreaProgress(), Held, 0.001f);

		// the defender goes away again: the room is taken
		Put(Defenders[0], InRoom(Away, FVector(-60.f, 0.f, 0.f)));
		Mission.Run(6.5f);
		const FBFRoundRecord* Last = LastRound(Match);
		TestEqual(TEXT("A round of one: the match is over"), Match->GetPhase(), EBFPhase::Ended);
		TestTrue(TEXT("Won by the attack, the room taken"), Last && Last->WinnerSide == EBFSide::Attack && Last->End == EBFRoundEnd::AreaSecured);
	}
	{
		// the time runs out with an attacker in the room: the round goes on until the attacker is out of it
		BFMissionTest::FScopedMission Mission(true, Villa, TEXT("Mode=Custom?Goal=Area?Win=1"));
		ABFGameMode* Mode = Mission.Mode;
		ABFMatchState* Match = Mission.Match;
		if (!Mode || !Match || Match->GetObjectiveRooms().IsEmpty())
		{
			return false;
		}
		const FName Room = Match->GetObjectiveRooms()[0];
		Mode->SetTimeLeft(0.f);
		Mission.Run(0.2f);
		const TArray<ABFCharacter*> Attackers = Mission.Operators(EBFSide::Attack);
		const TArray<ABFCharacter*> Defenders = Mission.Operators(EBFSide::Defense);
		if (Attackers.Num() < 1 || Defenders.Num() < 1)
		{
			return false;
		}
		Put(Attackers[0], InRoom(Room));
		Put(Defenders[0], InRoom(Room, FVector(80.f, 80.f, 0.f)));
		Mission.Run(1.f);
		Mode->SetTimeLeft(0.f);
		Mission.Run(0.6f);
		TestEqual(TEXT("Time up with an attacker in the room: the round goes on"), Match->GetPhase(), EBFPhase::Action);
		Put(Attackers[0], InRoom(OtherRoom(Room)));
		Mission.Run(0.6f);
		const FBFRoundRecord* Last = LastRound(Match);
		TestEqual(TEXT("The attacker out: the round is over"), Match->GetPhase(), EBFPhase::Ended);
		TestTrue(TEXT("Won by the defence, at time up"), Last && Last->WinnerSide == EBFSide::Defense && Last->End == EBFRoundEnd::TimeUp);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBFHostageTest, "Breachfall.Modes.HostageOutOfTheHouse", BFMissionTest::Flags)
bool FBFHostageTest::RunTest(const FString& Parameters)
{
	using namespace BFModeTest;
	{
		// on the bare floor: room to walk them out in a straight line
		BFMissionTest::FScopedMission Mission(true, nullptr, TEXT("Mode=Custom?Goal=Hostage?Win=1"));
		ABFGameMode* Mode = Mission.Mode;
		ABFMatchState* Match = Mission.Match;
		if (!TestNotNull(TEXT("Game mode"), Mode) || !TestNotNull(TEXT("Match"), Match) || Match->GetObjectiveRooms().IsEmpty())
		{
			return false;
		}
		ABFHostage* Hostage = Match->GetHostage();
		if (!TestNotNull(TEXT("A hostage"), Hostage))
		{
			return false;
		}
		Mission.Run(0.5f);
		TestEqual(TEXT("In the room of the objective"), ABFMatchState::RoomAt(Hostage->GetActorLocation()).ToString(), Match->GetObjectiveRooms()[0].ToString());
		TestTrue(TEXT("Alive"), Hostage->IsAlive());
		TestEqual(TEXT("No bombs"), Match->GetSiteBombs().Num(), 0);
		const TArray<ABFCharacter*> Defenders = Mission.Operators(EBFSide::Defense);
		TestTrue(TEXT("A defender cannot take them"), Defenders.Num() > 0 && !Hostage->CanInteract(Defenders[0]));

		Mode->SetTimeLeft(0.f);
		Mission.Run(0.2f);
		const TArray<ABFCharacter*> Attackers = Mission.Operators(EBFSide::Attack);
		if (!TestEqual(TEXT("Two attackers"), Attackers.Num(), 2))
		{
			return false;
		}
		ABFCharacter* Escort = Attackers[0];
		Put(Escort, Hostage->GetActorLocation() * FVector(1.f, 1.f, 0.f) + FVector(-90.f, 0.f, 0.f));
		TestTrue(TEXT("An attacker can take them"), Hostage->CanInteract(Escort));
		TestTrue(TEXT("The key held"), Escort->StartWork(Hostage));
		Mission.Run(1.f);
		TestNull(TEXT("Not yet after one second"), Hostage->GetEscort());
		Mission.Run(1.2f);
		TestTrue(TEXT("Taken after two seconds"), Hostage->GetEscort() == Escort);
		TestTrue(TEXT("The attack knows where the objective is"), Match->IsSiteFound());
		TestFalse(TEXT("Only one escort"), Hostage->CanInteract(Attackers[1]));

		// the attacker walks away, two metres a second: the hostage comes behind
		const FVector From = Hostage->GetActorLocation();
		auto Walk = [Escort]()
		{
			Escort->SetActorLocation(Escort->GetActorLocation() + FVector(10.f, 0.f, 0.f), false, nullptr, ETeleportType::TeleportPhysics);
		};
		Mission.Run(2.f, Walk);
		TestTrue(TEXT("The hostage follows"), FVector::Dist2D(Hostage->GetActorLocation(), From) > 150.f);
		TestTrue(TEXT("... a step or two behind"), FVector::Dist2D(Hostage->GetActorLocation(), Escort->GetActorLocation()) < 320.f);
		TestEqual(TEXT("Still in the house: the round goes on"), Match->GetPhase(), EBFPhase::Action);
		Mission.Run(7.f, Walk);
		const FBFRoundRecord* Last = LastRound(Match);
		TestTrue(TEXT("Out of the house"), ABFMatchState::IsOutOfHouse(Hostage->GetActorLocation()));
		TestEqual(TEXT("The match is over"), Match->GetPhase(), EBFPhase::Ended);
		TestTrue(TEXT("Won by the attack, the hostage rescued"), Last && Last->WinnerSide == EBFSide::Attack && Last->End == EBFRoundEnd::HostageRescued);
	}
	for (const EBFSide Shooting : { EBFSide::Attack, EBFSide::Defense })
	{
		// whoever kills the hostage loses the round
		const FString At = Shooting == EBFSide::Attack ? TEXT("Shot by the attack: ") : TEXT("Shot by the defence: ");
		BFMissionTest::FScopedMission Mission(true, nullptr, TEXT("Mode=Custom?Goal=Hostage?Win=1"));
		ABFGameMode* Mode = Mission.Mode;
		ABFMatchState* Match = Mission.Match;
		ABFHostage* Hostage = Match ? Match->GetHostage() : nullptr;
		if (!Mode || !TestNotNull(*(At + TEXT("a hostage")), Hostage))
		{
			return false;
		}
		Mode->SetTimeLeft(0.f);
		Mission.Run(0.2f);
		const TArray<ABFCharacter*> Attackers = Mission.Operators(EBFSide::Attack);
		const TArray<ABFCharacter*> Shooters = Mission.Operators(Shooting);
		if (Attackers.Num() < 2 || Shooters.IsEmpty())
		{
			return false;
		}
		if (Shooting == EBFSide::Attack)
		{
			// the escort goes down: the hostage stays where they are, for another attacker to take
			Put(Attackers[0], Hostage->GetActorLocation() * FVector(1.f, 1.f, 0.f) + FVector(-90.f, 0.f, 0.f));
			Attackers[0]->StartWork(Hostage);
			Mission.Run(2.2f);
			TestTrue(*(At + TEXT("taken")), Hostage->GetEscort() == Attackers[0]);
			Attackers[0]->TakeDamage(1000.f, FDamageEvent(), nullptr, nullptr);
			Mission.Run(0.2f);
			TestNull(*(At + TEXT("the escort down lets them go")), Hostage->GetEscort());
			Put(Attackers[1], Hostage->GetActorLocation() * FVector(1.f, 1.f, 0.f) + FVector(0.f, 90.f, 0.f));
			TestTrue(*(At + TEXT("another attacker can take them")), Hostage->CanInteract(Attackers[1]));
		}
		ABFCharacter* Shooter = Shooters.Last();
		UGameplayStatics::ApplyDamage(Hostage, 60.f, Shooter->GetController(), Shooter, UDamageType::StaticClass());
		TestEqual(*(At + TEXT("hurt")), Hostage->GetHealth(), 40.f);
		TestEqual(*(At + TEXT("the round goes on")), Match->GetPhase(), EBFPhase::Action);
		UGameplayStatics::ApplyDamage(Hostage, 60.f, Shooter->GetController(), Shooter, UDamageType::StaticClass());
		TestFalse(*(At + TEXT("dead")), Hostage->IsAlive());
		const FBFRoundRecord* Last = LastRound(Match);
		TestEqual(*(At + TEXT("the match is over")), Match->GetPhase(), EBFPhase::Ended);
		TestTrue(*(At + TEXT("lost by the side that shot")), Last && Last->WinnerSide == BFMatch::Opponent(Shooting) && Last->End == EBFRoundEnd::HostageKilled);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBFDeathmatchTest, "Breachfall.Modes.DeathmatchAndSuddenDeath", BFMissionTest::Flags)
bool FBFDeathmatchTest::RunTest(const FString& Parameters)
{
	using namespace BFModeTest;
	{
		BFMissionTest::FScopedMission Mission(true, nullptr, TEXT("Mode=Custom?Goal=Deathmatch?Team=2"));
		ABFGameMode* Mode = Mission.Mode;
		ABFMatchState* Match = Mission.Match;
		if (!TestNotNull(TEXT("Game mode"), Mode) || !TestNotNull(TEXT("Match"), Match))
		{
			return false;
		}
		TestEqual(TEXT("No drone phase: straight into the action"), Match->GetPhase(), EBFPhase::Action);
		TestEqual(TEXT("Thirty kills to win"), Match->GetRules().KillsToWin, 30);
		const TArray<ABFCharacter*> Attackers = Mission.Operators(EBFSide::Attack);
		const TArray<ABFCharacter*> Defenders = Mission.Operators(EBFSide::Defense);
		if (!TestEqual(TEXT("Two a side"), Attackers.Num() + Defenders.Num(), 4) || Attackers.IsEmpty() || Defenders.IsEmpty())
		{
			return false;
		}
		ABFCharacter* Victim = Defenders[0];
		AController* Player = Victim->GetController();
		const ABFPlayerState* VictimState = StateOf(Victim);
		const int32 Team = VictimState ? VictimState->GetTeam() : 0;
		// what would leave anybody else on the floor puts them out at once
		Victim->TakeDamage(Victim->GetHealth() + 5.f, FDamageEvent(), Attackers[0]->GetController(), Attackers[0]);
		TestTrue(TEXT("Out"), Victim->IsDown());
		TestFalse(TEXT("Never on the floor in a deathmatch"), Victim->IsDowned());
		TestEqual(TEXT("A kill for the other team"), Match->GetScore(1 - Team), 1);
		TestEqual(TEXT("None for theirs"), Match->GetScore(Team), 0);
		TestEqual(TEXT("The match goes on"), Match->GetPhase(), EBFPhase::Action);
		Mission.Run(3.f);
		TestTrue(TEXT("Waiting to come back"), VictimState && VictimState->GetReturnTime() > 0.0);
		Mission.Run(2.5f);
		const ABFCharacter* Back = Player ? Cast<ABFCharacter>(Player->GetPawn()) : nullptr;
		TestTrue(TEXT("Back in the fight after five seconds"), Back && Back != Victim && !Back->IsDown());
		TestEqual(TEXT("The old body is gone"), Mission.Operators(EBFSide::Defense).Num(), 2);
		TestEqual(TEXT("The match still goes on"), Match->GetPhase(), EBFPhase::Action);

		// at the end of the time the team with more kills has won
		Mode->SetTimeLeft(0.f);
		Mission.Run(0.2f);
		const FBFRoundRecord* Last = LastRound(Match);
		TestEqual(TEXT("Time up: the match is over"), Match->GetPhase(), EBFPhase::Ended);
		TestEqual(TEXT("Won by the team of the kill"), Match->GetMatchWinner(), 1 - Team);
		TestTrue(TEXT("... by kills"), Last && Last->End == EBFRoundEnd::KillsReached);
	}
	{
		// even at the end of the time: the next kill wins
		BFMissionTest::FScopedMission Mission(true, nullptr, TEXT("Mode=Custom?Goal=Deathmatch?Team=2"));
		ABFGameMode* Mode = Mission.Mode;
		ABFMatchState* Match = Mission.Match;
		if (!Mode || !Match)
		{
			return false;
		}
		const TArray<ABFCharacter*> Attackers = Mission.Operators(EBFSide::Attack);
		const TArray<ABFCharacter*> Defenders = Mission.Operators(EBFSide::Defense);
		if (Attackers.IsEmpty() || Defenders.IsEmpty())
		{
			return false;
		}
		Mode->SetTimeLeft(0.f);
		Mission.Run(0.5f);
		TestEqual(TEXT("Even: the match goes on"), Match->GetPhase(), EBFPhase::Action);
		const ABFPlayerState* KillerState = StateOf(Defenders[0]);
		Attackers[0]->TakeDamage(500.f, FDamageEvent(), Defenders[0]->GetController(), Defenders[0]);
		Mission.Run(0.2f);
		TestEqual(TEXT("The next kill ends it"), Match->GetPhase(), EBFPhase::Ended);
		TestEqual(TEXT("Won by the team of that kill"), Match->GetMatchWinner(), KillerState ? KillerState->GetTeam() : -2);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBFHeadsOnlyTest, "Breachfall.Modes.HeadsOnly", BFMissionTest::Flags)
bool FBFHeadsOnlyTest::RunTest(const FString& Parameters)
{
	BFMissionTest::FScopedMission Mission(true, nullptr, TEXT("Mode=Arcade?Kind=3?Team=2"));
	ABFMatchState* Match = Mission.Match;
	if (!TestNotNull(TEXT("Match"), Match))
	{
		return false;
	}
	TestTrue(TEXT("Heads only"), Match->GetRules().bHeadshotsOnly);
	const TArray<ABFCharacter*> Attackers = Mission.Operators(EBFSide::Attack);
	const TArray<ABFCharacter*> Defenders = Mission.Operators(EBFSide::Defense);
	if (Attackers.IsEmpty() || Defenders.IsEmpty())
	{
		return false;
	}
	ABFCharacter* Shooter = Attackers[0];
	ABFCharacter* Target = Defenders[0];
	const float Full = Target->GetHealth();
	auto Shoot = [Shooter, Target](FName Bone, float Amount)
	{
		FHitResult Hit;
		Hit.ImpactPoint = Target->GetActorLocation();
		Hit.BoneName = Bone;
		UGameplayStatics::ApplyPointDamage(Target, Amount, FVector(1.f, 0.f, 0.f), Hit, Shooter->GetController(), Shooter, UDamageType::StaticClass());
	};
	Shoot(NAME_None, 40.f);
	Shoot(NAME_None, 40.f);
	Shoot(NAME_None, 40.f);
	TestEqual(TEXT("Three bullets in the body: nothing"), Target->GetHealth(), Full);
	Shoot(TEXT("head"), GetDefault<UBFWeaponComponent>()->HeadDamage);
	TestTrue(TEXT("One in the head: out"), Target->IsOut());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBFOneAgainstOneTest, "Breachfall.Modes.OneAgainstOneLeavesTheWinnerBehind", BFMissionTest::Flags)
bool FBFOneAgainstOneTest::RunTest(const FString& Parameters)
{
	using namespace BFModeTest;
	// team 0 defends first ("Side=Defense" of the test mission); sides change every round
	BFMissionTest::FScopedMission Mission(true, Villa, TEXT("Mode=Arcade?Kind=1?Team=1"));
	ABFGameMode* Mode = Mission.Mode;
	ABFMatchState* Match = Mission.Match;
	if (!TestNotNull(TEXT("Game mode"), Mode) || !TestNotNull(TEXT("Match"), Match))
	{
		return false;
	}
	TestTrue(TEXT("Attrition"), Match->GetRules().bAttrition);
	TestEqual(TEXT("One a side"), Mission.Operators(EBFSide::Defense).Num(), 1);
	TestEqual(TEXT("Round 1: team 0 defends"), Match->GetSideOfTeam(0), EBFSide::Defense);
	const FName First = OperatorOf(Match, 0);
	TestEqual(TEXT("Round 1: the first defender of the list"), First.ToString(), BFOperators::Specialists(EBFSide::Defense)[0].ToString());
	Mode->SetTimeLeft(0.f);
	Mission.Run(0.2f);
	TestEqual(TEXT("Round 1: one attacker"), Mission.Operators(EBFSide::Attack).Num(), 1);
	Mode->EndRound(EBFSide::Defense, EBFRoundEnd::TimeUp);
	TestTrue(TEXT("Team 0 won with it: spent"), Match->IsOperatorSpent(0, First));
	TestFalse(TEXT("... for that team only"), Match->IsOperatorSpent(1, First));
	TestFalse(TEXT("... and team 0 cannot choose it"), Match->IsOperatorAvailable(0, First));

	// round 2: team 0 attacks, and loses
	Mode->SetTimeLeft(0.f);
	Mission.Run(0.2f);
	TestEqual(TEXT("Round 2"), Match->GetRound(), 2);
	TestEqual(TEXT("Round 2: team 0 attacks"), Match->GetSideOfTeam(0), EBFSide::Attack);
	const FName Second = OperatorOf(Match, 1);
	TestEqual(TEXT("Round 2: team 1 defends with the first of the list, never spent for it"), Second.ToString(), BFOperators::Specialists(EBFSide::Defense)[0].ToString());
	Mode->EndRound(EBFSide::Defense, EBFRoundEnd::TimeUp);
	TestTrue(TEXT("Team 1 won with it: spent for team 1"), Match->IsOperatorSpent(1, Second));

	// round 3: team 0 defends again, with another operator
	Mode->SetTimeLeft(0.f);
	Mission.Run(0.2f);
	TestEqual(TEXT("Round 3"), Match->GetRound(), 3);
	TestEqual(TEXT("Round 3: team 0 defends"), Match->GetSideOfTeam(0), EBFSide::Defense);
	const FName Third = OperatorOf(Match, 0);
	TestFalse(TEXT("Round 3: an operator"), Third.IsNone());
	TestTrue(TEXT("Round 3: not the one that won round 1"), Third != First);
	TestEqual(TEXT("Score 1 - 1"), Match->GetScore(0) + Match->GetScore(1), 2);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBFFiveAgainstFiveTest, "Breachfall.Modes.FiveAgainstFive", BFMissionTest::Flags)
bool FBFFiveAgainstFiveTest::RunTest(const FString& Parameters)
{
	BFMissionTest::FScopedMission Mission(true, BFModeTest::Villa, TEXT("Mode=Custom?Goal=Bomb?Team=5?Win=1"));
	ABFGameMode* Mode = Mission.Mode;
	ABFMatchState* Match = Mission.Match;
	if (!TestNotNull(TEXT("Game mode"), Mode) || !TestNotNull(TEXT("Match"), Match))
	{
		return false;
	}
	// two people never in the same place, and never the same operator twice in a team
	auto Apart = [this](const FString& What, const TArray<FVector>& Places, float Least)
	{
		for (int32 A = 0; A < Places.Num(); ++A)
		{
			for (int32 B = A + 1; B < Places.Num(); ++B)
			{
				const float Distance = FVector::Dist2D(Places[A], Places[B]);
				TestTrue(FString::Printf(TEXT("%s %d and %d apart (%.0f cm)"), *What, A, B, Distance), Distance >= Least);
			}
		}
	};
	auto Places = [](const TArray<ABFCharacter*>& Operators)
	{
		TArray<FVector> Found;
		for (const ABFCharacter* Operator : Operators)
		{
			Found.Add(Operator->GetActorLocation());
		}
		return Found;
	};
	auto Names = [this](const FString& What, const TArray<ABFCharacter*>& Operators, EBFSide Side)
	{
		TSet<FName> Seen;
		int32 Recruits = 0;
		for (const ABFCharacter* Operator : Operators)
		{
			const FName Callsign = Operator->GetCallsign();
			TestFalse(*(What + TEXT(": once each, ") + Callsign.ToString()), Seen.Contains(Callsign));
			Seen.Add(Callsign);
			Recruits += BFOperators::IsRecruit(Callsign) ? 1 : 0;
		}
		TestEqual(*(What + TEXT(": recruits after the specialists")), Recruits, FMath::Max(0, Operators.Num() - BFOperators::Specialists(Side).Num()));
	};

	const TArray<ABFCharacter*> Defenders = Mission.Operators(EBFSide::Defense);
	TestEqual(TEXT("Five defenders"), Defenders.Num(), 5);
	Apart(TEXT("Defenders"), Places(Defenders), 60.f);
	Names(TEXT("Defenders"), Defenders, EBFSide::Defense);
	const TArray<ABFDrone*> Drones = Mission.Drones();
	TestEqual(TEXT("Five drones in the drone phase"), Drones.Num(), 5);
	TArray<FVector> DronePlaces;
	for (const ABFDrone* Drone : Drones)
	{
		DronePlaces.Add(Drone->GetActorLocation());
	}
	Apart(TEXT("Drones"), DronePlaces, 25.f);

	Mode->SetTimeLeft(0.f);
	Mission.Run(0.2f);
	const TArray<ABFCharacter*> Attackers = Mission.Operators(EBFSide::Attack);
	TestEqual(TEXT("Five attackers"), Attackers.Num(), 5);
	Apart(TEXT("Attackers"), Places(Attackers), 60.f);
	Names(TEXT("Attackers"), Attackers, EBFSide::Attack);
	for (const ABFCharacter* Attacker : Attackers)
	{
		TestTrue(TEXT("The attackers arrive outside"), ABFMatchState::IsOutOfHouse(Attacker->GetActorLocation()));
	}
	TestEqual(TEXT("Ten reinforcements for five defenders"), Match->GetReinforcements(), 5 * BFMatch::ReinforcementsPerDefender);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBFBansTest, "Breachfall.Modes.BansBeforeTheFirstRound", BFMissionTest::Flags)
bool FBFBansTest::RunTest(const FString& Parameters)
{
	using namespace BFModeTest;
	auto MemberOf = [](const ABFMatchState* Match, int32 Team) -> AController*
	{
		for (APlayerState* Player : Match->PlayerArray)
		{
			const ABFPlayerState* State = Cast<ABFPlayerState>(Player);
			if (State && State->GetTeam() == Team)
			{
				return Cast<AController>(State->GetOwner());
			}
		}
		return nullptr;
	};
	{
		// a ranked match with the choices: the bans come first
		BFMissionTest::FScopedMission Mission(true, Villa, TEXT("Mode=Ranked?Pick=1"));
		ABFGameMode* Mode = Mission.Mode;
		ABFMatchState* Match = Mission.Match;
		if (!TestNotNull(TEXT("Game mode"), Mode) || !TestNotNull(TEXT("Match"), Match))
		{
			return false;
		}
		TestEqual(TEXT("The bans first"), Match->GetPhase(), EBFPhase::Banning);
		TestEqual(TEXT("Round 1"), Match->GetRound(), 1);
		// team 0 defends first: it bans one of the attackers it will face; team 1 one of the defenders
		TestEqual(TEXT("Team 0 bans from the attack"), Match->GetBanSide(0), EBFSide::Attack);
		TestEqual(TEXT("Team 1 bans from the defence"), Match->GetBanSide(1), EBFSide::Defense);
		AController* Member0 = MemberOf(Match, 0);
		AController* Member1 = MemberOf(Match, 1);
		if (!TestNotNull(TEXT("Team 0"), Member0) || !TestNotNull(TEXT("Team 1"), Member1))
		{
			return false;
		}
		const FName Attacker = BFOperators::Specialists(EBFSide::Attack)[0];
		const FName Defender = BFOperators::Specialists(EBFSide::Defense).Last();
		Mode->ChooseBan(Member0, Defender, false);
		TestTrue(TEXT("Team 0 cannot ban a defender"), Match->GetBanVote(0).IsNone());
		Mode->ChooseBan(Member0, BFOperators::Recruit(), false);
		TestTrue(TEXT("Nor the recruit"), Match->GetBanVote(0).IsNone());
		Mode->ChooseBan(Member0, Attacker, false);
		TestEqual(TEXT("Team 0 votes an attacker"), Match->GetBanVote(0).ToString(), Attacker.ToString());
		TestFalse(TEXT("Not confirmed yet"), Match->IsBanLocked(0));
		Mode->ChooseBan(Member0, Attacker, true);
		Mode->ChooseBan(Member0, NAME_None, false);
		TestEqual(TEXT("Once confirmed the vote stays"), Match->GetBanVote(0).ToString(), Attacker.ToString());
		Mode->ChooseBan(Member1, Defender, true);
		Mission.Run(0.2f);
		TestEqual(TEXT("Both confirmed: the choices of the round"), Match->GetPhase(), EBFPhase::Picking);
		TestTrue(TEXT("Banned: the attacker"), Match->IsOperatorBanned(Attacker));
		TestTrue(TEXT("Banned: the defender"), Match->IsOperatorBanned(Defender));
		TestEqual(TEXT("Two bans"), Match->GetBanned().Num(), 2);
		TestFalse(TEXT("Nobody plays the attacker"), Match->IsOperatorAvailable(0, Attacker) || Match->IsOperatorAvailable(1, Attacker));
		for (APlayerState* Player : Match->PlayerArray)
		{
			if (const ABFPlayerState* State = Cast<ABFPlayerState>(Player))
			{
				TestFalse(FString::Printf(TEXT("Nobody was given a banned operator (%s)"), *State->GetCallsign().ToString()), Match->IsOperatorBanned(State->GetCallsign()));
			}
		}
		// team 1 attacks in the first round: the banned attacker is refused
		Mode->Choose(Member1, Attacker);
		const ABFPlayerState* State1 = Cast<ABFPlayerState>(Member1->PlayerState);
		TestTrue(TEXT("A banned operator cannot be chosen"), State1 && State1->GetCallsign() != Attacker);

		// the second round goes straight to the choices
		Mode->SetTimeLeft(0.f);
		Mission.Run(0.2f);
		TestEqual(TEXT("The drones"), Match->GetPhase(), EBFPhase::Droning);
		Mode->EndRound(EBFSide::Defense, EBFRoundEnd::TimeUp);
		Mode->SetTimeLeft(0.f);
		Mission.Run(0.2f);
		TestEqual(TEXT("Round 2"), Match->GetRound(), 2);
		TestEqual(TEXT("Round 2: no bans again"), Match->GetPhase(), EBFPhase::Picking);
		TestEqual(TEXT("The bans hold for the match"), Match->GetBanned().Num(), 2);
	}
	{
		// teams of bots vote by themselves, within the time
		BFMissionTest::FScopedMission Mission(true, Villa, TEXT("Mode=Unranked?Pick=1"));
		if (!Mission.Mode || !Mission.Match)
		{
			return false;
		}
		TestEqual(TEXT("Unranked: the bans first too"), Mission.Match->GetPhase(), EBFPhase::Banning);
		// they vote at a moment of their own: look as soon as they have, the choices do not last long either
		for (float Waited = 0.f; Waited < 10.f && Mission.Match->GetPhase() == EBFPhase::Banning; Waited += 0.1f)
		{
			Mission.Run(0.1f);
		}
		TestEqual(TEXT("The bots have voted: the choices"), Mission.Match->GetPhase(), EBFPhase::Picking);
		const TArray<FName>& Banned = Mission.Match->GetBanned();
		TestEqual(TEXT("A ban each"), Banned.Num(), 2);
		TestTrue(TEXT("An attacker and a defender"), Banned.Num() == 2 && BFOperators::Specialists(EBFSide::Attack).Contains(Banned[0]) != BFOperators::Specialists(EBFSide::Attack).Contains(Banned[1]));
	}
	{
		// a quick match has none
		BFMissionTest::FScopedMission Mission(true, Villa, TEXT("Mode=Quick?Pick=1"));
		TestTrue(TEXT("Quick: straight to the choices"), Mission.Match && Mission.Match->GetPhase() == EBFPhase::Picking);
	}
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
