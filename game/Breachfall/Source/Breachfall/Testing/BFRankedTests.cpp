// The ranked match: rounds, sides, overtime, objectives that close, points and ranks.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Testing/BFTestMission.h"

#include "Game/BFCareer.h"
#include "World/BFDefuser.h"

namespace BFRankedTest
{
	const TCHAR* Villa = TEXT("/Game/Maps/L_TestRange");
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBFRankedRulesTest, "Breachfall.Ranked.RoundsSidesAndOvertime", BFMissionTest::Flags)
bool FBFRankedRulesTest::RunTest(const FString& Parameters)
{
	// first to four; at 3-3 the overtime asks for a lead of two, or five rounds
	TestTrue(TEXT("4-0 wins"), BFMatch::HasWonMatch(4, 0));
	TestTrue(TEXT("4-2 wins"), BFMatch::HasWonMatch(4, 2));
	TestFalse(TEXT("3-3 goes on"), BFMatch::HasWonMatch(3, 3));
	TestFalse(TEXT("4-3 goes on"), BFMatch::HasWonMatch(4, 3));
	TestTrue(TEXT("5-3 wins"), BFMatch::HasWonMatch(5, 3));
	TestTrue(TEXT("5-4 wins"), BFMatch::HasWonMatch(5, 4));

	// every way the rounds can go: a match always has its winner, in four rounds at least and nine at most
	int32 Shortest = 100;
	int32 Longest = 0;
	for (int32 Winners = 0; Winners < (1 << BFMatch::MaxRounds); ++Winners)
	{
		int32 Score[2] = { 0, 0 };
		int32 Played = 0;
		while (Played < BFMatch::MaxRounds && !BFMatch::HasWonMatch(Score[0], Score[1]) && !BFMatch::HasWonMatch(Score[1], Score[0]))
		{
			++Score[(Winners >> Played) & 1];
			++Played;
		}
		if (!BFMatch::HasWonMatch(Score[0], Score[1]) && !BFMatch::HasWonMatch(Score[1], Score[0]))
		{
			AddError(FString::Printf(TEXT("No winner after %d rounds (%d-%d)"), Played, Score[0], Score[1]));
			break;
		}
		Shortest = FMath::Min(Shortest, Played);
		Longest = FMath::Max(Longest, Played);
	}
	TestEqual(TEXT("The shortest match"), Shortest, 4);
	TestEqual(TEXT("The longest match"), Longest, BFMatch::MaxRounds);

	// three rounds on a side, three on the other, then in overtime the side changes every round
	const EBFSide Expected[] = { EBFSide::Attack, EBFSide::Attack, EBFSide::Attack, EBFSide::Defense, EBFSide::Defense, EBFSide::Defense,
		EBFSide::Attack, EBFSide::Defense, EBFSide::Attack };
	for (int32 Round = 1; Round <= BFMatch::MaxRounds; ++Round)
	{
		TestEqual(*FString::Printf(TEXT("Side in round %d"), Round), BFMatch::SideInRound(Round, EBFSide::Attack), Expected[Round - 1]);
		TestEqual(*FString::Printf(TEXT("The other team in round %d"), Round), BFMatch::SideInRound(Round, EBFSide::Defense), BFMatch::Opponent(Expected[Round - 1]));
		TestTrue(*FString::Printf(TEXT("Overtime in round %d only after six"), Round), BFMatch::IsOvertime(Round) == (Round > 2 * BFMatch::RoundsPerHalf));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBFRankedPointsTest, "Breachfall.Ranked.PointsAndRanks", BFMissionTest::Flags)
bool FBFRankedPointsTest::RunTest(const FString& Parameters)
{
	// eight ranks of five divisions, 100 points each; the highest has none
	const FBFRank Lowest = UBFCareer::RankOf(0);
	TestEqual(TEXT("0 points: the first rank"), Lowest.Tier, 0);
	TestEqual(TEXT("... its fifth division"), Lowest.Division, 5);
	TestEqual(TEXT("Under zero is still the first rank"), UBFCareer::RankOf(-40).Tier, 0);
	const FBFRank Start = UBFCareer::RankOf(UBFCareer::StartPoints);
	TestEqual(TEXT("The start: VENTO"), Start.Tier, 2);
	TestEqual(TEXT("... V"), Start.Division, 5);
	TestEqual(TEXT("... from 1000"), Start.Floor, 1000);
	TestEqual(TEXT("... to 1100"), Start.Next, 1100);
	TestEqual(TEXT("1499 is VENTO I"), UBFCareer::RankOf(1499).Division, 1);
	TestEqual(TEXT("1500 is RAFFICA V"), UBFCareer::RankOf(1500).Tier, 3);
	const FBFRank Top = UBFCareer::RankOf(3600);
	TestEqual(TEXT("The highest rank"), Top.Tier, UBFCareer::TierCount - 1);
	TestEqual(TEXT("... without divisions"), Top.Division, 0);
	TestEqual(TEXT("Names of the ranks"), UBFCareer::TierName(2).ToString(), FString(TEXT("VENTO")));
	TestEqual(TEXT("A full name"), UBFCareer::RankOf(1250).GetFullName().ToString(), FString(TEXT("VENTO III")));

	UBFCareer* Career = NewObject<UBFCareer>();
	Career->bKeepOnDisk = false; // never over the player's
	Career->Season = 1;
	TestEqual(TEXT("A new career starts at 1000"), Career->Points, 1000);
	TestFalse(TEXT("... not placed yet"), Career->IsPlaced());
	TestEqual(TEXT("Bots of a new player"), Career->GetBotSkill(), 0.45f);

	// five placement matches: everything counts double
	TestEqual(TEXT("A placement win 4-1"), Career->Record(true, false, 4, 1, 6, 2, 1), 2 * (26 + 2 * 3));
	for (int32 Match = 0; Match < 4; ++Match)
	{
		Career->Record(true, false, 4, 2, 5, 3, 0);
	}
	TestTrue(TEXT("Placed after five"), Career->IsPlaced());
	TestEqual(TEXT("Points after five wins"), Career->Points, 1000 + 64 + 4 * 60);
	TestEqual(TEXT("Wins"), Career->Wins, 5);
	TestEqual(TEXT("Kills"), Career->Kills, 26);

	// then about 28 for a win and 24 for a defeat, a little more or less with the margin of rounds
	TestEqual(TEXT("A win 4-2"), Career->PointsFor(true, 4, 2), 30);
	TestEqual(TEXT("A win 5-4"), Career->PointsFor(true, 5, 4), 28);
	TestEqual(TEXT("A defeat 2-4"), Career->PointsFor(false, 2, 4), -26);
	TestEqual(TEXT("A defeat 0-4"), Career->PointsFor(false, 0, 4), -30);

	// the shield: the first defeat that would take the player under their rank leaves them at its bottom; not the next
	Career->Points = 1510;
	TestEqual(TEXT("The shield holds"), Career->Record(false, false, 2, 4, 1, 4, 0), -10);
	TestEqual(TEXT("... at the bottom of RAFFICA"), Career->Points, 1500);
	TestEqual(TEXT("Not twice"), Career->Record(false, false, 2, 4, 1, 4, 0), -26);
	TestEqual(TEXT("... back in VENTO"), Career->GetRank().Tier, 2);
	Career->Record(true, false, 4, 2, 3, 1, 0);
	TestFalse(TEXT("A win gives the shield back"), Career->bShieldUsed);

	// leaving before the end is a defeat, as heavy as losing by three
	Career->Points = 1250;
	const int32 Losses = Career->Losses;
	TestEqual(TEXT("Leaving costs"), Career->Record(true, true, 3, 1, 4, 0, 0), -28);
	TestEqual(TEXT("... and counts as a defeat"), Career->Losses, Losses + 1);
	TestEqual(TEXT("... and as left"), Career->Abandons, 1);

	// the last ten matches, the newest first
	for (int32 Match = 0; Match < 6; ++Match)
	{
		Career->Record(Match % 2 == 0, false, 4, 3, 2, 2, 1);
	}
	TestEqual(TEXT("Ten matches kept"), Career->Recent.Num(), 10);
	TestTrue(TEXT("The newest first"), !Career->Recent[0].bWon && Career->Recent[1].bWon);

	// the bots get better with the rank
	Career->Points = 0;
	TestEqual(TEXT("Bots for the lowest rank"), Career->GetBotSkill(), 0.2f);
	Career->Points = 3750;
	TestEqual(TEXT("Bots for the highest"), Career->GetBotSkill(), 1.f);

	// a new season: half way back to the start and five placement matches again
	Career->Points = 2000;
	Career->MoveToSeason(2);
	TestEqual(TEXT("New season: points"), Career->Points, 1500);
	TestFalse(TEXT("New season: to be placed again"), Career->IsPlaced());
	TestEqual(TEXT("Season"), Career->Season, 2);
	TestEqual(TEXT("Seasons start in December 2026"), UBFCareer::CurrentSeason(FDateTime(2026, 12, 21)), 1);
	TestEqual(TEXT("... one more every three months"), UBFCareer::CurrentSeason(FDateTime(2027, 3, 1)), 2);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBFRankedMatchTest, "Breachfall.Ranked.MatchOfNineRounds", BFMissionTest::Flags)
bool FBFRankedMatchTest::RunTest(const FString& Parameters)
{
	{
		// team 0 defends first ("Side=Defense" of the test mission); the bots stand still: the test says who wins each round
		BFMissionTest::FScopedMission Mission(true, BFRankedTest::Villa, TEXT("Mode=Ranked"));
		ABFGameMode* Mode = Mission.Mode;
		ABFMatchState* Match = Mission.Match;
		if (!TestNotNull(TEXT("Game mode"), Mode) || !TestNotNull(TEXT("Match"), Match))
		{
			return false;
		}
		TestTrue(TEXT("A ranked match"), Match->IsRanked());

		// team 0 takes the first three rounds, team 1 the next three; at 3-3 the overtime goes 0, 1, 0: 5-4
		const int32 Winners[] = { 0, 0, 0, 1, 1, 1, 0, 1, 0 };
		// without choices the defence takes the first objective still open to it; one it has won on is closed
		// until it has won on all four
		const int32 Sites[] = { 0, 1, 2, 0, 1, 2, 3, 3, 0 };
		ABFWall* Wall = nullptr;
		for (TActorIterator<ABFWall> It(Mission.World); It && !Wall; ++It)
		{
			Wall = *It;
		}
		for (int32 Index = 0; Index < UE_ARRAY_COUNT(Winners); ++Index)
		{
			const int32 Round = Index + 1;
			const FString At = FString::Printf(TEXT("Round %d: "), Round);
			if (!TestEqual(*(At + TEXT("the round")), Match->GetRound(), Round))
			{
				break;
			}
			const int32 AttackTeam = BFMatch::SideInRound(Round, EBFSide::Defense) == EBFSide::Attack ? 0 : 1;
			TestEqual(*(At + TEXT("the team that attacks")), Match->GetAttackTeam(), AttackTeam);
			TestTrue(*(At + TEXT("overtime")), Match->IsOvertime() == (Round > 6));
			TestEqual(*(At + TEXT("the phase")), Match->GetPhase(), EBFPhase::Droning);
			TestEqual(*(At + TEXT("the objective")), Match->GetSite(), Sites[Index]);
			TestEqual(*(At + TEXT("reinforcements")), Match->GetReinforcements(), BFMatch::TeamSize * BFMatch::ReinforcementsPerDefender);
			TestEqual(*(At + TEXT("two bombs")), Match->GetSiteBombs().Num(), 2);
			// the drone minute: the defenders in the house, the attackers not there yet
			TestEqual(*(At + TEXT("defenders in the house")), Mission.Operators(EBFSide::Defense).Num(), BFMatch::TeamSize);
			TestEqual(*(At + TEXT("no attackers yet")), Mission.Operators(EBFSide::Attack).Num(), 0);
			// then the action: the attackers arrive, one of them with the defuser
			Mode->SetTimeLeft(0.f);
			Mission.Run(0.2f);
			TestEqual(*(At + TEXT("the action")), Match->GetPhase(), EBFPhase::Action);
			TestEqual(*(At + TEXT("attackers")), Mission.Operators(EBFSide::Attack).Num(), BFMatch::TeamSize);
			const ABFDefuser* Defuser = Match->GetDefuser();
			TestTrue(*(At + TEXT("the defuser on an attacker")), Defuser && Defuser->GetState() == EBFDefuserState::Carried && Defuser->GetCarrier());
			if (Wall)
			{
				TestFalse(*(At + TEXT("the walls are whole again")), Wall->IsDamaged() || Wall->IsReinforced());
				// a charge in every round: the next one must find the wall whole
				ABFWall::BlastAround(Mission.World, Wall->GetComponentsBoundingBox(false).GetCenter(), 45.f, false);
				TestTrue(*(At + TEXT("the charge opened the wall")), Wall->IsDamaged());
			}

			const bool bAttackWins = Winners[Index] == AttackTeam;
			Mode->EndRound(bAttackWins ? EBFSide::Attack : EBFSide::Defense, bAttackWins ? EBFRoundEnd::DefendersOut : EBFRoundEnd::TimeUp);
			const bool bLast = Round == UE_ARRAY_COUNT(Winners);
			TestEqual(*(At + TEXT("after the round")), Match->GetPhase(), bLast ? EBFPhase::Ended : EBFPhase::RoundOver);
			TestEqual(*(At + TEXT("the winner of the match")), Match->GetMatchWinner(), bLast ? 0 : -1);
			if (!bLast)
			{
				// the result stays on screen for a while, then the next round
				Mission.Run(1.f);
				TestEqual(*(At + TEXT("still the result")), Match->GetPhase(), EBFPhase::RoundOver);
				Mode->SetTimeLeft(0.f);
				Mission.Run(0.2f);
			}
		}
		TestEqual(TEXT("Rounds of team 0"), Match->GetScore(0), 5);
		TestEqual(TEXT("Rounds of team 1"), Match->GetScore(1), 4);
		TestEqual(TEXT("Rounds recorded"), Match->GetHistory().Num(), 9);
		TestTrue(TEXT("Round 7 went to the defence"), Match->GetHistory().IsValidIndex(6) && Match->GetHistory()[6].WinnerSide == EBFSide::Defense);
		TestEqual(TEXT("... with time up"), Match->GetHistory().IsValidIndex(6) ? Match->GetHistory()[6].End : EBFRoundEnd::None, EBFRoundEnd::TimeUp);
		// nothing goes on after the end
		Mission.Run(1.f);
		TestEqual(TEXT("The match stays over"), Match->GetPhase(), EBFPhase::Ended);
		TestEqual(TEXT("No tenth round"), Match->GetRound(), 9);
	}
	{
		// a quick match is one round
		BFMissionTest::FScopedMission Mission(true);
		if (TestNotNull(TEXT("Game mode"), Mission.Mode))
		{
			TestFalse(TEXT("Not ranked"), Mission.Match->IsRanked());
			Mission.Mode->EndRound(EBFSide::Attack, EBFRoundEnd::DefendersOut);
			TestEqual(TEXT("One round and it is over"), Mission.Match->GetPhase(), EBFPhase::Ended);
			TestEqual(TEXT("The attack won it"), Mission.Match->GetMatchWinner(), Mission.Match->GetAttackTeam());
		}
	}
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
