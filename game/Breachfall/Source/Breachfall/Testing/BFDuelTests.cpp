// How strong the bots are, in numbers: how long a target in the open lasts in front of one of them, at each level, still
// and strafing, near and far. The table goes in the log of the test; the limits are what makes a duel fair and tense.

#include "Testing/BFTestMission.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "AI/BFBotController.h"
#include "AI/BFNavGrid.h"

namespace BFDuel
{
	struct FResult
	{
		float FirstHit = 0.f; // medians, seconds from the moment the target is in sight
		float Down = 0.f;
		float Survived = 0.f; // share of the targets still up after ten seconds
	};

	inline float Median(TArray<float> Values)
	{
		Values.Sort();
		return Values.IsEmpty() ? 0.f : Values[Values.Num() / 2];
	}

	/** A bot with a ZEFIRO in front of somebody who does not shoot back. */
	inline FResult Play(float Skill, float Distance, float Strafe, int32 Times)
	{
		constexpr float Longest = 10.f;
		TArray<float> Hits;
		TArray<float> Downs;
		int32 Up = 0;
		for (int32 Time = 0; Time < Times; ++Time)
		{
			FMath::RandInit(100 + Time * 7);
			BFMissionTest::FScopedMission Mission(true, nullptr, TEXT("Team=1"));
			Mission.Mode->SetTimeLeft(0.05f);
			Mission.Run(0.2f);
			ABFCharacter* Shooter = Mission.Operators(EBFSide::Attack)[0];
			ABFCharacter* Target = Mission.Operators(EBFSide::Defense)[0];
			ABFBotController* Bot = CastChecked<ABFBotController>(Shooter->GetController());
			Target->GetController()->SetActorTickEnabled(false);
			Bot->bPlaysObjective = false;
			Shooter->SetActorLocation(FVector(-0.5f * Distance, 1000.f, 95.f), false, nullptr, ETeleportType::TeleportPhysics);
			Target->SetActorLocation(FVector(0.5f * Distance, 1000.f, 95.f), false, nullptr, ETeleportType::TeleportPhysics);
			Bot->SetSkill(Skill);
			Bot->Possess(Shooter);
			Bot->SetControlRotation(FRotator::ZeroRotator);
			Shooter->Weapon->Give(TEXT("ZEFIRO"), TEXT("SCINTILLA"));
			Shooter->Weapon->Arm();
			Mission.Mode->bFreezeBots = false;
			const float Full = Target->GetHealth();
			float Hit = Longest;
			float Down = Longest;
			float Clock = 0.f;
			while (Clock < Longest && Down >= Longest)
			{
				const float Step = 1.f / 60.f;
				if (Strafe > 0.f)
				{
					// left and right, changing every 0.7 s, like somebody who does not want to be hit
					Target->WalkSpeed = Strafe;
					Target->AddMovementInput(FVector(0.f, FMath::Fmod(Clock, 1.4f) < 0.7f ? 1.f : -1.f, 0.f));
				}
				Mission.Run(Step, [] {}, Step);
				Clock += Step;
				Hit = Hit >= Longest && Target->GetHealth() < Full ? Clock : Hit;
				Down = Target->IsDown() ? Clock : Down;
			}
			Hits.Add(Hit);
			Downs.Add(Down);
			Up += Target->IsDown() ? 0 : 1;
		}
		FResult Result;
		Result.FirstHit = Median(Hits);
		Result.Down = Median(Downs);
		Result.Survived = static_cast<float>(Up) / Times;
		return Result;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBFDuelTableTest, "Breachfall.Bots.DuelTable", BFMissionTest::Flags)
bool FBFDuelTableTest::RunTest(const FString& Parameters)
{
	TMap<int32, float> Still;
	for (const float Skill : { 0.15f, 0.45f, 0.72f, 1.f })
	{
		float Stands = 0.f;
		float Moves = 0.f;
		for (const float Distance : { 500.f, 1000.f, 2000.f })
		{
			for (const float Strafe : { 0.f, 300.f })
			{
				const BFDuel::FResult Got = BFDuel::Play(Skill, Distance, Strafe, 15);
				(Strafe > 0.f ? Moves : Stands) += Got.Down;
				UE_LOG(LogBreachfall, Display, TEXT("DUEL skill %.2f, %2.0f m, %s: first hit %.2f s, down %.2f s, survived %.0f%%"), Skill, Distance / 100.f,
					Strafe > 0.f ? TEXT("strafing") : TEXT("still   "), Got.FirstHit, Got.Down, 100.f * Got.Survived);
				TestTrue(FString::Printf(TEXT("%.2f at %.0f cm: nobody is hit faster than a person could (%.2f s)"), Skill, Distance, Got.FirstHit), Got.FirstHit > 0.35f);
				TestTrue(FString::Printf(TEXT("%.2f at %.0f cm: still a danger (%.0f%% survive)"), Skill, Distance, 100.f * Got.Survived), Distance > 1500.f || Got.Survived < 0.6f);
			}
		}
		// moving is worth it at every level, but not a shield
		TestTrue(FString::Printf(TEXT("%.2f: who moves lasts longer (%.1f against %.1f s)"), Skill, Moves, Stands), Moves > 1.15f * Stands);
		Still.Add(FMath::RoundToInt32(Skill * 100.f), Stands / 3.f);
	}
	TestTrue(TEXT("Each level is harder than the one before"), Still[15] > Still[45] && Still[45] > Still[72] && Still[72] > Still[100]);
	TestTrue(FString::Printf(TEXT("The usual level leaves the time to answer (%.1f s)"), Still[45]), Still[45] > 1.6f && Still[45] < 3.5f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBFWholeRoundsTest, "Breachfall.Bots.WholeRounds", BFMissionTest::Flags)
bool FBFWholeRoundsTest::RunTest(const FString& Parameters)
{
	// five against five in the villa, nobody helps: how long a round lasts, when it gets hot, who wins
	int32 Attack = 0;
	int32 Rounds = 0;
	TArray<float> Lengths;
	TArray<float> Firsts;
	for (int32 Round = 0; Round < 20; ++Round)
	{
		FMath::RandInit(200 + Round);
		BFMissionTest::FScopedMission Mission(false, TEXT("/Game/Maps/L_TestRange"), *FString::Printf(TEXT("Team=5?Skill=0.45?Goal=Bomb?Site=%d"), Round % 4));
		Mission.Mode->SetTimeLeft(20.f); // enough to reinforce a wall or two
		Mission.Run(20.2f);
		float First = -1.f;
		float Clock = 0.f;
		while (Mission.Match->GetPhase() != EBFPhase::RoundOver && Mission.Match->GetPhase() != EBFPhase::Ended && Clock < 260.f)
		{
			Mission.Run(0.5f);
			Clock += 0.5f;
			if (First < 0.f)
			{
				for (TActorIterator<ABFCharacter> It(Mission.World); It; ++It)
				{
					First = It->IsDown() ? Clock : First;
				}
			}
		}
		int32 Out[2] = { 0, 0 };
		for (TActorIterator<ABFCharacter> It(Mission.World); It; ++It)
		{
			Out[It->GetSide() == EBFSide::Attack ? 0 : 1] += It->IsDown() ? 1 : 0;
		}
		const bool bAttack = Mission.Match->GetScore(Mission.Match->GetAttackTeam()) > 0;
		Attack += bAttack ? 1 : 0;
		++Rounds;
		Lengths.Add(Clock);
		Firsts.Add(First);
		UE_LOG(LogBreachfall, Display, TEXT("DUEL round %d, site %d: %s wins in %.0f s, first down at %.0f s, down %d attackers and %d defenders"), Round, Round % 4,
			bAttack ? TEXT("attack") : TEXT("defence"), Clock, First, Out[0], Out[1]);
		for (TActorIterator<ABFCharacter> It(Mission.World); It && Clock > 120.f; ++It)
		{
			const ABFBotController* Mind = Cast<ABFBotController>(It->GetController());
			if (Mind && !It->IsDown())
			{
				TArray<FVector> Way;
				const bool bWay = UBFNavGrid::Get(Mission.World)->FindPath(It->GetActorLocation(), FVector(500.f, 300.f, 20.f), Way);
				UE_LOG(LogBreachfall, Display, TEXT("DUEL   path %d (%d) ends %s; %s"), bWay, Way.Num(), Way.Num() ? *Way.Last().ToCompactString() : TEXT("-"), *UBFNavGrid::Get(Mission.World)->Describe(It->GetActorLocation()));
				UE_LOG(LogBreachfall, Display, TEXT("DUEL   left: %s at %s, speed %.0f, job %s, roping %d, enemy %s"), *It->GetCallsign().ToString(), *It->GetActorLocation().ToCompactString(),
					It->GetVelocity().Size(), *GetNameSafe(Mind->GetJob()), Mind->IsRoping(), *GetNameSafe(Mind->GetEnemy()));
			}
		}
		TestTrue(FString::Printf(TEXT("Round %d comes to an end (%.0f s)"), Round, Clock), Clock < 255.f);
	}
	const float Length = BFDuel::Median(Lengths);
	const float First = BFDuel::Median(Firsts);
	UE_LOG(LogBreachfall, Display, TEXT("DUEL rounds: attack wins %d of %d, usual length %.0f s, first down at %.0f s"), Attack, Rounds, Length, First);
	TestTrue(FString::Printf(TEXT("Both sides can win (%d of %d to the attack)"), Attack, Rounds), Attack >= 6 && Attack <= Rounds - 6);
	TestTrue(FString::Printf(TEXT("Nobody falls before having had the time to come in (%.0f s)"), First), First > 6.f);
	TestTrue(FString::Printf(TEXT("Neither a massacre at once nor a wait (%.0f s)"), Length), Length > 40.f && Length < 190.f);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
