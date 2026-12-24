#include "Testing/BFTestMission.h"
#include "Breachfall.h"
#include "Engine/World.h"
#include "Game/BFOperators.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace BFHealthTest
{
	/** Into the action: the attackers are on the map, the clock of the round runs. */
	inline void ToAction(const BFMissionTest::FScopedMission& Mission)
	{
		Mission.Mode->SetTimeLeft(0.05f);
		Mission.Run(0.6f);
	}

	inline ABFCharacter* Called(const BFMissionTest::FScopedMission& Mission, FName Callsign)
	{
		for (TActorIterator<ABFCharacter> It(Mission.World); It; ++It)
		{
			if (It->GetCallsign() == Callsign)
			{
				return *It;
			}
		}
		return nullptr;
	}

	/** A bullet in the chest from a metre and a half, from the first side with nothing in between (walls, comrades). */
	inline bool ShootAt(UBFWeaponComponent* Rifle, const ABFCharacter* Target)
	{
		const FVector Chest = Target->GetActorLocation() + FVector(0.f, 0.f, 25.f);
		FCollisionQueryParams Params(SCENE_QUERY_STAT(BFTestAim), true, Rifle->GetOwner());
		for (const FVector& Way : { FVector::ForwardVector, -FVector::ForwardVector, FVector::RightVector, -FVector::RightVector })
		{
			const FVector From = Chest - Way * 150.f;
			FHitResult Hit;
			if (Target->GetWorld()->LineTraceSingleByChannel(Hit, From, Chest, BFCollision::Projectile, Params) && Hit.GetActor() == Target)
			{
				return Rifle->Shoot(From, Way);
			}
		}
		return false;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBFBuildTest, "Breachfall.Health.BuildsHaveTheirHealthAndSpeed", BFMissionTest::Flags)
bool FBFBuildTest::RunTest(const FString& Parameters)
{
	TestEqual(TEXT("Light"), BFOperators::HealthOf(1), 100.f);
	TestEqual(TEXT("Medium"), BFOperators::HealthOf(2), 110.f);
	TestEqual(TEXT("Heavy"), BFOperators::HealthOf(3), 125.f);
	TestEqual(TEXT("Three attackers to choose from"), BFOperators::Specialists(EBFSide::Attack).Num(), 3);
	TestTrue(TEXT("And the recruit"), BFOperators::OfSide(EBFSide::Attack).Contains(BFOperators::Recruit()));
	TestTrue(TEXT("Maestrale attacks"), BFOperators::OfSide(EBFSide::Attack).Contains(FName(TEXT("MAESTRALE"))));
	for (const FBFOperatorInfo& One : BFOperators::All())
	{
		TestEqual(FString::Printf(TEXT("%s: armour and speed add up to four"), *One.Callsign.ToString()), One.Armor + One.Speed, 4);
	}

	BFMissionTest::FScopedMission Mission;
	BFHealthTest::ToAction(Mission);
	ABFCharacter* Heavy = BFHealthTest::Called(Mission, TEXT("SCIROCCO"));
	ABFCharacter* Medium = BFHealthTest::Called(Mission, TEXT("BORA"));
	ABFCharacter* Defender = BFHealthTest::Called(Mission, TEXT("GRECALE"));
	if (!TestNotNull(TEXT("Scirocco"), Heavy) || !TestNotNull(TEXT("Bora"), Medium) || !TestNotNull(TEXT("Grecale"), Defender))
	{
		return false;
	}
	TestEqual(TEXT("A heavy one starts with 125"), Heavy->GetHealth(), 125.f);
	TestEqual(TEXT("A medium one with 110"), Medium->GetHealth(), 110.f);
	TestEqual(TEXT("On the other side too"), Defender->GetHealth(), 125.f);
	TestEqual(TEXT("The heavy one walks at three quarters"), Heavy->GetDesiredSpeed(), Heavy->WalkSpeed * 0.75f, 0.01f);
	TestEqual(TEXT("The medium one at nine tenths"), Medium->GetDesiredSpeed(), Medium->WalkSpeed * 0.9f, 0.01f);

	// an armour plate: twenty more, and the most goes up with it
	Medium->WearArmorPlate();
	TestTrue(TEXT("Plate on"), Medium->HasArmorPlate());
	TestEqual(TEXT("Twenty more health"), Medium->GetHealth(), 130.f);
	TestEqual(TEXT("And the most"), Medium->GetMaxHealth(), 130.f);
	Medium->WearArmorPlate();
	TestEqual(TEXT("Only one plate"), Medium->GetHealth(), 130.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBFFloorTest, "Breachfall.Health.BodyShotsPutOnTheFloor", BFMissionTest::Flags)
bool FBFFloorTest::RunTest(const FString& Parameters)
{
	BFMissionTest::FScopedMission Mission;
	BFHealthTest::ToAction(Mission);
	ABFCharacter* Shooter = BFHealthTest::Called(Mission, TEXT("BORA"));
	ABFCharacter* Target = BFHealthTest::Called(Mission, TEXT("GRECALE"));
	if (!TestNotNull(TEXT("Bora"), Shooter) || !TestNotNull(TEXT("Grecale"), Target))
	{
		return false;
	}
	UBFWeaponComponent* Rifle = Shooter->Weapon;
	// the player's rifle, not the softer one of the bots: 125 health, 36 a bullet, three leave him on his feet, the fourth on the floor
	BFMissionTest::PlayerRifle(Rifle);
	for (int32 Shot = 0; Shot < 3; ++Shot)
	{
		BFHealthTest::ShootAt(Rifle, Target);
	}
	TestFalse(TEXT("Three bullets: still up"), Target->IsDown());
	TestTrue(TEXT("The fourth hits"), BFHealthTest::ShootAt(Rifle, Target));
	TestTrue(TEXT("On the floor"), Target->IsDowned());
	TestFalse(TEXT("Not out"), Target->IsOut());
	TestEqual(TEXT("With the blood of the floor"), Target->GetBlood(), ABFCharacter::DownedBlood);
	const ABFPlayerState* State = Target->GetPlayerState<ABFPlayerState>();
	TestTrue(TEXT("Still in the round"), State && !State->IsOut());
	TestEqual(TEXT("The round goes on"), Mission.Match->GetPhase(), EBFPhase::Action);
	TestFalse(TEXT("The rifle is away"), Target->Weapon->IsArmed());
	TestEqual(TEXT("It crawls"), Target->GetDesiredSpeed(), ABFCharacter::CrawlSpeed);

	// on the floor one more bullet is enough
	Mission.Run(0.3f);
	TestTrue(TEXT("The last bullet hits"), BFHealthTest::ShootAt(Rifle, Target));
	TestTrue(TEXT("Out"), Target->IsOut());
	TestTrue(TEXT("Out of the round"), State && State->IsOut());
	const ABFPlayerState* Killer = Shooter->GetPlayerState<ABFPlayerState>();
	TestEqual(TEXT("The kill is the shooter's"), Killer ? Killer->GetKills() : -1, 1);
	TestEqual(TEXT("The other defender still holds"), Mission.Match->GetPhase(), EBFPhase::Action);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBFAtOnceTest, "Breachfall.Health.HeadshotsAndBlastsAreTheEnd", BFMissionTest::Flags)
bool FBFAtOnceTest::RunTest(const FString& Parameters)
{
	BFMissionTest::FScopedMission Mission;
	BFHealthTest::ToAction(Mission);
	ABFCharacter* Plated = BFHealthTest::Called(Mission, TEXT("GRECALE"));
	ABFCharacter* Other = BFHealthTest::Called(Mission, TEXT("LIBECCIO"));
	ABFCharacter* Blasted = BFHealthTest::Called(Mission, TEXT("SCIROCCO"));
	ABFCharacter* Shooter = BFHealthTest::Called(Mission, TEXT("BORA"));
	if (!TestNotNull(TEXT("Grecale"), Plated) || !TestNotNull(TEXT("Libeccio"), Other) || !TestNotNull(TEXT("Scirocco"), Blasted) || !TestNotNull(TEXT("Bora"), Shooter))
	{
		return false;
	}
	// a blast that takes all the health: out at once (small enough to miss the comrade two metres away)
	TestEqual(TEXT("A blast on the attacker"), ABFCharacter::BlastAround(Mission.World, Blasted->GetActorLocation(), 120.f, 400.f, nullptr, nullptr), 1);
	TestTrue(TEXT("Out without the floor"), Blasted->IsOut());

	// with a plate the same blast leaves them on the floor
	Plated->WearArmorPlate();
	ABFCharacter::BlastAround(Mission.World, Plated->GetActorLocation(), 120.f, 400.f, nullptr, nullptr);
	TestTrue(TEXT("The plate holds them on the floor"), Plated->IsDowned());
	// a plate also lets the blood go half as fast
	TestEqual(TEXT("Sixty seconds of blood with the plate"), Plated->GetBleedSecondsLeft(), 2.f * ABFCharacter::BleedSeconds, 0.1f);

	// a bullet in the head of the last defender standing: the round is over, and so is the one on the floor
	Shooter->Weapon->HeadDamage = GetDefault<UBFWeaponComponent>()->HeadDamage;
	TestTrue(TEXT("The head"), Shooter->Weapon->Shoot(Other->GetActorLocation() + FVector(-600.f, 0.f, 170.f - 92.f), FVector::ForwardVector));
	TestTrue(TEXT("A headshot is out at once"), Other->IsOut());
	TestTrue(TEXT("Nobody is left to help the one on the floor"), Plated->IsOut());
	TestEqual(TEXT("The mission is over"), Mission.Match->GetPhase(), EBFPhase::Ended);
	TestEqual(TEXT("The attack has won"), Mission.Match->GetResult(), EBFResult::AttackWins);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBFBleedTest, "Breachfall.Health.BleedingWoundAndRevive", BFMissionTest::Flags)
bool FBFBleedTest::RunTest(const FString& Parameters)
{
	BFMissionTest::FScopedMission Mission;
	BFHealthTest::ToAction(Mission);
	ABFCharacter* Down = BFHealthTest::Called(Mission, TEXT("GRECALE"));
	ABFCharacter* Helper = BFHealthTest::Called(Mission, TEXT("LIBECCIO"));
	ABFCharacter* Enemy = BFHealthTest::Called(Mission, TEXT("BORA"));
	if (!TestNotNull(TEXT("Grecale"), Down) || !TestNotNull(TEXT("Libeccio"), Helper) || !TestNotNull(TEXT("Bora"), Enemy))
	{
		return false;
	}
	Down->KnockDown(nullptr);
	TestTrue(TEXT("On the floor"), Down->IsDowned());
	TestEqual(TEXT("Thirty seconds of blood"), Down->GetBleedSecondsLeft(), ABFCharacter::BleedSeconds, 0.1f);
	Mission.Run(3.f);
	TestEqual(TEXT("Three seconds gone"), Down->GetBlood(), ABFCharacter::DownedBlood * (1.f - 3.f / ABFCharacter::BleedSeconds), 0.15f);

	// the hand on the wound: half as fast, and no crawling
	Down->PressWound(true);
	TestEqual(TEXT("Twice the time"), Down->GetBleedSecondsLeft(), 2.f * (ABFCharacter::BleedSeconds - 3.f), 0.3f);
	TestEqual(TEXT("It does not crawl"), Down->GetDesiredSpeed(), 0.f);
	const float Before = Down->GetBlood();
	Mission.Run(3.f);
	TestEqual(TEXT("Half the blood in the same time"), Before - Down->GetBlood(), 0.5f * 3.f * ABFCharacter::DownedBlood / ABFCharacter::BleedSeconds, 0.1f);
	Down->PressWound(false);
	TestEqual(TEXT("It crawls again"), Down->GetDesiredSpeed(), ABFCharacter::CrawlSpeed);

	// only a comrade on their feet helps
	TestFalse(TEXT("Not an enemy"), Down->CanInteract(Enemy));
	TestTrue(TEXT("A comrade can"), Down->CanInteract(Helper));
	TestTrue(TEXT("The prompt names them"), Down->GetInteractPrompt(Helper).ToString().Contains(TEXT("GRECALE")));
	if (!TestTrue(TEXT("The comrade starts"), Helper->StartWork(Down)))
	{
		return false;
	}
	const float Held = Down->GetBlood();
	Mission.Run(2.f);
	TestTrue(TEXT("Being helped"), Down->IsBeingRevived());
	TestEqual(TEXT("The blood stops while a comrade helps"), Down->GetBlood(), Held, 0.01f);
	TestTrue(TEXT("Still on the floor before five seconds"), Down->IsDowned());
	Mission.Run(3.3f);
	TestFalse(TEXT("Up again"), Down->IsDown());
	TestEqual(TEXT("With a little health"), Down->GetHealth(), ABFCharacter::ReviveHealth);
	TestTrue(TEXT("The rifle in the hands"), Down->Weapon->IsArmed());
	TestFalse(TEXT("The comrade's hands are free"), Helper->IsWorking());

	// left alone on the floor, the blood runs out
	Down->KnockDown(nullptr);
	Mission.Run(ABFCharacter::BleedSeconds + 0.5f);
	TestTrue(TEXT("Out when the blood is over"), Down->IsOut());
	TestEqual(TEXT("The round goes on"), Mission.Match->GetPhase(), EBFPhase::Action);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBFNoneStandingTest, "Breachfall.Health.NobodyStandingEndsTheRound", BFMissionTest::Flags)
bool FBFNoneStandingTest::RunTest(const FString& Parameters)
{
	BFMissionTest::FScopedMission Mission;
	BFHealthTest::ToAction(Mission);
	const TArray<ABFCharacter*> Attackers = Mission.Operators(EBFSide::Attack);
	if (!TestEqual(TEXT("Attackers"), Attackers.Num(), 2))
	{
		return false;
	}
	Attackers[0]->KnockDown(nullptr);
	TestEqual(TEXT("One on the floor, one standing: on"), Mission.Match->GetPhase(), EBFPhase::Action);
	Attackers[1]->KnockDown(nullptr);
	TestTrue(TEXT("Both out"), Attackers[0]->IsOut() && Attackers[1]->IsOut());
	TestEqual(TEXT("Over"), Mission.Match->GetPhase(), EBFPhase::Ended);
	TestEqual(TEXT("The defence has won"), Mission.Match->GetResult(), EBFResult::DefenseWins);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBFBotHelpTest, "Breachfall.Health.BotsHelpTheirMates", BFMissionTest::Flags)
bool FBFBotHelpTest::RunTest(const FString& Parameters)
{
	// the bots think; a high wall between the sides, so that nobody shoots and the defenders only have each other
	BFMissionTest::FScopedMission Mission(false);
	Mission.Box(FVector(0.f, 0.f, 250.f), FVector(60.f, 4000.f, 500.f));
	BFHealthTest::ToAction(Mission);
	ABFCharacter* Down = BFHealthTest::Called(Mission, TEXT("GRECALE"));
	const ABFCharacter* Mate = BFHealthTest::Called(Mission, TEXT("LIBECCIO"));
	if (!TestNotNull(TEXT("Grecale"), Down) || !TestNotNull(TEXT("Libeccio"), Mate))
	{
		return false;
	}
	Down->KnockDown(nullptr);
	TestTrue(TEXT("On the floor"), Down->IsDowned());
	bool bPressed = false;
	bool bHelped = false;
	Mission.Run(15.f, [&] { bPressed |= Down->IsPressingWound(); bHelped |= Down->IsBeingRevived(); });
	TestTrue(TEXT("The bot on the floor pressed on the wound"), bPressed);
	TestTrue(TEXT("The comrade came to help"), bHelped);
	TestFalse(TEXT("Back on the feet"), Down->IsDown());
	TestFalse(TEXT("The helper is still up"), Mate->IsDown());
	TestEqual(TEXT("The round goes on"), Mission.Match->GetPhase(), EBFPhase::Action);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
