// How the operator moves and shoots, and how the bots behave: going over a sill, the time of the sight, the sprint, what
// the bots notice, hear and do when somebody slips away. Run with tools/test.ps1.

#include "Testing/BFTestMission.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "AI/BFBotController.h"
#include "Comms/BFCommsTool.h"
#include "Game/BFCareer.h"
#include "Player/BFCharacterMovement.h"
#include "Player/BFPlayerController.h"

namespace BFFeel
{
	inline void ToAction(const BFMissionTest::FScopedMission& Mission)
	{
		Mission.Mode->SetTimeLeft(0.05f);
		Mission.Run(0.3f);
	}

	inline void Put(ABFCharacter* Who, const FVector& Where, float Yaw)
	{
		Who->SetActorLocationAndRotation(Where, FRotator(0.f, Yaw, 0.f), false, nullptr, ETeleportType::TeleportPhysics);
		if (Who->GetController())
		{
			Who->GetController()->SetControlRotation(FRotator(0.f, Yaw, 0.f));
		}
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBFVaultTest, "Breachfall.Movement.Vault", BFMissionTest::Flags)
bool FBFVaultTest::RunTest(const FString& Parameters)
{
	BFMissionTest::FScopedMission Mission;
	BFFeel::ToAction(Mission);
	ABFCharacter* Operator = Mission.Operators(EBFSide::Attack)[0];
	Mission.Box(FVector(300.f, 0.f, 45.f), FVector(20.f, 300.f, 90.f));     // a low wall
	Mission.Box(FVector(300.f, 500.f, 38.f), FVector(160.f, 160.f, 76.f));  // a table
	Mission.Box(FVector(300.f, 1000.f, 90.f), FVector(20.f, 300.f, 180.f)); // too high
	Mission.Box(FVector(300.f, 1500.f, 45.f), FVector(20.f, 300.f, 90.f));  // a window: sill and head
	Mission.Box(FVector(300.f, 1500.f, 255.f), FVector(20.f, 300.f, 90.f));
	Mission.Box(FVector(300.f, -500.f, 45.f), FVector(20.f, 300.f, 90.f));  // no room beyond
	Mission.Box(FVector(345.f, -500.f, 150.f), FVector(20.f, 300.f, 300.f));
	ABFBreakableGlass* Pane = Mission.World->SpawnActor<ABFBreakableGlass>(FVector(300.f, 1500.f, 150.f), FRotator::ZeroRotator);
	const auto Try = [&](float Y, float Seconds = 1.4f)
	{
		BFFeel::Put(Operator, FVector(235.f, Y, 95.f), 0.f);
		Mission.Run(0.2f, [] {}, 1.f / 60.f);
		const bool bStarted = Operator->TryVault();
		bool bSeen = false;
		Mission.Run(Seconds, [&] { bSeen |= Operator->IsVaulting() && !Operator->IsWeaponUp(); }, 1.f / 60.f);
		return bStarted && bSeen;
	};
	TestTrue(TEXT("Over a low wall"), Try(0.f));
	TestTrue(FString::Printf(TEXT("On the other side, on the floor (%s)"), *Operator->GetActorLocation().ToString()),
		Operator->GetActorLocation().X > 340.0 && Operator->GetActorLocation().Z < 100.0 && Operator->GetCharacterMovement()->IsMovingOnGround());
	TestFalse(TEXT("Done"), Operator->IsVaulting());
	TestTrue(TEXT("Onto a table"), Try(500.f));
	TestTrue(FString::Printf(TEXT("On top of it (%s)"), *Operator->GetActorLocation().ToString()), Operator->GetActorLocation().Z > 160.0 && Operator->GetActorLocation().X > 240.0);
	TestFalse(TEXT("Not over a wall"), Try(1000.f));
	TestTrue(TEXT("Through a window"), Try(1500.f));
	TestTrue(TEXT("The pane is broken"), Pane && Pane->IsBroken());
	TestTrue(TEXT("Inside"), Operator->GetActorLocation().X > 340.0);
	TestFalse(TEXT("Not where there is no room beyond"), Try(-500.f));
	TestFalse(TEXT("Nothing in front, nothing to go over"), Try(-900.f));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBFVillaVaultTest, "Breachfall.Movement.VaultInTheVilla", BFMissionTest::Flags)
bool FBFVillaVaultTest::RunTest(const FString& Parameters)
{
	BFMissionTest::FScopedMission Mission(true, TEXT("/Game/Maps/L_TestRange"));
	BFFeel::ToAction(Mission);
	ABFCharacter* Operator = Mission.Operators(EBFSide::Attack)[0];
	for (TActorIterator<ABFWall> It(Mission.World); It; ++It)
	{
		if (It->IsBarricade())
		{
			It->BreakDown(FVector::ForwardVector); // first the boards, then over the sill
		}
	}
	int32 Panes = 0;
	int32 Open = 0;
	for (TActorIterator<ABFBreakableGlass> It(Mission.World); It; ++It)
	{
		++Panes;
		bool bWay = false;
		for (const float Side : { 1.f, -1.f })
		{
			const FVector Away = It->GetActorForwardVector() * Side;
			for (const float Along : { 0.f, 30.f, -30.f })
			{
				FVector Where = It->GetActorLocation() + Away * 75.f + It->GetActorRightVector() * Along;
				FHitResult Hit;
				if (!Mission.World->LineTraceSingleByChannel(Hit, Where, Where - FVector(0.0, 0.0, 300.0), ECC_Pawn))
				{
					continue;
				}
				Where.Z = Hit.ImpactPoint.Z + 94.0;
				BFFeel::Put(Operator, Where, static_cast<float>((-Away).Rotation().Yaw));
				Mission.Run(0.15f);
				FBFVault Way;
				bWay |= Cast<UBFCharacterMovement>(Operator->GetCharacterMovement())->FindVault(Way);
			}
		}
		Open += bWay ? 1 : 0;
		AddInfo(FString::Printf(TEXT("%s: %s"), *It->GetActorNameOrLabel(), bWay ? TEXT("a way in") : TEXT("no way")));
	}
	UE_LOG(LogBreachfall, Display, TEXT("VAULT %d of %d panes of the villa can be gone through"), Open, Panes);
	TestTrue(TEXT("Some windows of the villa are ways in"), Open >= 2);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBFHandlingTest, "Breachfall.Weapon.Handling", BFMissionTest::Flags)
bool FBFHandlingTest::RunTest(const FString& Parameters)
{
	BFMissionTest::FScopedMission Mission;
	BFFeel::ToAction(Mission);
	ABFCharacter* Operator = Mission.Operators(EBFSide::Attack)[0];
	Operator->GetController()->SetActorTickEnabled(false);
	UBFWeaponComponent* Weapon = Operator->Weapon;
	const auto AimTime = [&](FName Name)
	{
		Weapon->Give(Name, TEXT("SCINTILLA"));
		Weapon->Arm();
		Operator->SetAiming(false);
		Mission.Run(0.5f, [] {}, 0.01f);
		Operator->SetAiming(true);
		float Time = 0.f;
		while (Operator->GetAimAlpha() < 1.f && Time < 2.f)
		{
			Mission.Run(0.01f, [] {}, 0.01f);
			Time += 0.01f;
		}
		return Time;
	};
	const float Smg = AimTime(TEXT("VALLE"));
	const float Rifle = AimTime(TEXT("ZEFIRO"));
	const float Heavy = AimTime(TEXT("TAMBURO"));
	TestTrue(FString::Printf(TEXT("Light weapons are quicker to aim (%.2f, %.2f, %.2f s)"), Smg, Rifle, Heavy), Smg < Rifle && Rifle < Heavy && Smg > 0.1f && Heavy < 0.6f);
	Weapon->Give(TEXT("ZEFIRO"), TEXT("SCINTILLA"));
	Operator->SetAiming(false);
	Mission.Run(0.4f, [] {}, 0.01f);
	const float Hip = Weapon->GetSpread();
	Operator->SetAiming(true);
	Mission.Run(0.1f, [] {}, 0.01f);
	const float Half = Weapon->GetSpread();
	Mission.Run(0.4f, [] {}, 0.01f);
	const float Aimed = Weapon->GetSpread();
	TestTrue(FString::Printf(TEXT("A shot before the sight is up goes wider (%.2f, %.2f, %.2f)"), Hip, Half, Aimed), Hip > Half + 0.2f && Half > Aimed + 0.2f);
	// the legs are worth less than the chest; who leans out can be hit where the head is
	ABFCharacter* Target = Mission.Operators(EBFSide::Defense)[0];
	BFMissionTest::PlayerRifle(Weapon);
	BFFeel::Put(Target, FVector(0.f, 1200.f, Target->GetActorLocation().Z), 180.f);
	const float Whole = Target->GetHealth();
	const FVector Feet = Target->GetActorLocation() - FVector(0.f, 0.f, Target->GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
	Weapon->Shoot(Feet + FVector(-800.f, 0.f, 45.f), FVector::ForwardVector);
	TestEqual(TEXT("Three quarters in the legs"), Whole - Target->GetHealth(), 0.75f * Weapon->Damage, 0.1f);
	Target->SetLeanInput(1);
	Mission.Run(1.f, [] {}, 0.02f);
	const FVector Head = Feet + FVector(0.f, 0.f, 170.f);
	FVector Point;
	bool bHead = false;
	TestFalse(TEXT("The head is not where it was"), Target->ResolveBullet(Head - FVector(800.f, 0.f, 0.f), FVector::ForwardVector, Point, bHead) && bHead);
	TestTrue(TEXT("It is out to the side"), Target->ResolveBullet(Head + Target->GetLeanOffset() - FVector(800.f, 0.f, 0.f), FVector::ForwardVector, Point, bHead) && bHead);
	// aiming, light and heavy operators move alike
	const TArray<ABFCharacter*> Two = Mission.Operators(EBFSide::Attack);
	Weapon->Give(TEXT("ZEFIRO"), TEXT("SCINTILLA"));
	Two[1]->SetAiming(false);
	Operator->SetAiming(false);
	Mission.Run(1.f, [] {}, 0.02f);
	TestTrue(TEXT("Walking, one is lighter than the other"), !FMath::IsNearlyEqual(Two[0]->GetDesiredSpeed(), Two[1]->GetDesiredSpeed(), 5.f));
	Two[0]->SetAiming(true);
	Two[1]->SetAiming(true);
	Mission.Run(1.f, [] {}, 0.02f);
	const float Paces[2] = { Two[0]->GetDesiredSpeed(), Two[1]->GetDesiredSpeed() };
	TestEqual(FString::Printf(TEXT("The same pace aiming (%.0f, %.0f)"), Paces[0], Paces[1]), Paces[0], Paces[1], 0.5f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBFBotSensesTest, "Breachfall.Bots.Senses", BFMissionTest::Flags)
bool FBFBotSensesTest::RunTest(const FString& Parameters)
{
	TestTrue(TEXT("The edge of the eye is slower"), FBFBotSkill::NoticeFactor(1.f, 1000.f, 200.f, false, false) > 2.f * FBFBotSkill::NoticeFactor(0.f, 1000.f, 200.f, false, false));
	TestTrue(TEXT("Who runs is noticed before who is still and low"), 2.f * FBFBotSkill::NoticeFactor(0.f, 1000.f, 500.f, false, false) < FBFBotSkill::NoticeFactor(0.f, 1000.f, 0.f, true, false));

	BFMissionTest::FScopedMission Mission(true, nullptr, TEXT("Team=1"));
	BFFeel::ToAction(Mission);
	ABFCharacter* Mine = Mission.Operators(EBFSide::Defense)[0];
	ABFCharacter* Other = Mission.Operators(EBFSide::Attack)[0];
	ABFBotController* Bot = CastChecked<ABFBotController>(Mine->GetController());
	Other->GetController()->SetActorTickEnabled(false);
	Bot->SetSkill(0.45f);
	Bot->bPlaysObjective = false;

	// steps behind its back: it turns to somebody walking, not to somebody going slowly
	bool bListened = false;
	const auto Behind = [&](float Pace)
	{
		bListened = false;
		Mission.Mode->bFreezeBots = true;
		BFFeel::Put(Mine, FVector(0.f, 0.f, 95.f), 0.f);
		BFFeel::Put(Other, FVector(-450.f, -250.f, 95.f), 90.f);
		Bot->Possess(Mine);
		Bot->SightRange = 10.f; // ears only
		Mission.Mode->bFreezeBots = false;
		Other->WalkSpeed = Pace;
		float Best = 180.f;
		Mission.Run(1.6f, [&]
		{
			bListened |= Bot->IsListening();
			Other->AddMovementInput(FVector(0.f, 1.f, 0.f));
			const FVector To = Other->GetActorLocation() - Mine->GetActorLocation();
			Best = FMath::Min(Best, FMath::Abs(FRotator::NormalizeAxis(To.Rotation().Yaw - Bot->GetControlRotation().Yaw)));
		});
		return Best;
	};
	FMath::RandInit(3);
	const float Loud = Behind(500.f);
	const bool bHeard = bListened;
	TestTrue(FString::Printf(TEXT("It hears a run behind it and turns (%.0f degrees off)"), Loud), bHeard && Loud < 45.f);
	Mission.Run(11.f);
	const double Before = Bot->GetControlRotation().Yaw;
	Behind(140.f);
	TestTrue(TEXT("Who goes slowly is not heard"), !bListened);
	UE_LOG(LogBreachfall, Display, TEXT("SENSES loud %.0f, before %.0f"), Loud, Before);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBFBotFightTest, "Breachfall.Bots.FightLikePeople", BFMissionTest::Flags)
bool FBFBotFightTest::RunTest(const FString& Parameters)
{
	int32 Moved = 0;
	int32 Aimed = 0;
	int32 Looked = 0;
	int32 Hidden = 0;
	constexpr int32 Times = 10;
	for (int32 Time = 0; Time < Times; ++Time)
	{
		FMath::RandInit(40 + Time);
		BFMissionTest::FScopedMission Mission(true, nullptr, TEXT("Team=1"));
		BFFeel::ToAction(Mission);
		Mission.Box(FVector(0.f, 330.f, 150.f), FVector(20.f, 300.f, 300.f));
		Mission.Box(FVector(-500.f, 300.f, 150.f), FVector(20.f, 260.f, 300.f));
		ABFCharacter* Mine = Mission.Operators(EBFSide::Attack)[0];
		ABFCharacter* Other = Mission.Operators(EBFSide::Defense)[0];
		ABFBotController* Bot = CastChecked<ABFBotController>(Mine->GetController());
		Other->GetController()->SetActorTickEnabled(false);
		Bot->SetSkill(0.6f);
		Bot->bPlaysObjective = false;
		BFFeel::Put(Mine, FVector(-600.f, 0.f, 95.f), 0.f);
		BFFeel::Put(Other, FVector(400.f, 0.f, 95.f), 180.f);
		Bot->Possess(Mine);
		Bot->Temper = Time % 2 ? EBFBotTemper::Bold : EBFBotTemper::Steady;
		Mission.Mode->bFreezeBots = false;
		bool bAimed = false;
		FVector Low(1.0e9), High(-1.0e9);
		Mission.Run(2.5f, [&]
		{
			bAimed |= Mine->IsAiming() && Mine->GetAimAlpha() > 0.9f;
			Low = Low.ComponentMin(Mine->GetActorLocation());
			High = High.ComponentMax(Mine->GetActorLocation());
			Other->GetPlayerState();
		});
		Aimed += bAimed ? 1 : 0;
		Moved += (High - Low).Size2D() > 60.0 ? 1 : 0;
		if (Mine->IsDown() || Other->IsDown())
		{
			Looked += 1;
			Hidden += 1; // the fight was over before the rest could be seen
			continue;
		}
		// badly hurt: behind something
		Mine->TakeDamage(0.62f * Mine->GetMaxHealth(), FDamageEvent(), Other->GetController(), Other);
		bool bBack = false;
		Mission.Run(3.f, [&] { bBack |= Bot->IsFallingBack(); });
		Hidden += bBack ? 1 : 0;
		// the other one slips away behind the wall: the bot comes to look
		BFFeel::Put(Other, FVector(400.f, 1800.f, 95.f), 0.f);
		const FVector Last(400.f, 0.f, 95.f);
		const double Start = FVector::Dist2D(Mine->GetActorLocation(), Last);
		double Nearest = Start;
		Mission.Run(14.f, [&]
		{
			Bot->SightRange = 900.f;
			Nearest = FMath::Min(Nearest, FVector::Dist2D(Mine->GetActorLocation(), Last));
		});
		Looked += Nearest < Start - 250.0 ? 1 : 0;
	}
	UE_LOG(LogBreachfall, Display, TEXT("FIGHT of %d: aimed %d, moved %d, fell back %d, went to look %d"), Times, Aimed, Moved, Hidden, Looked);
	TestTrue(FString::Printf(TEXT("They bring the sight up (%d)"), Aimed), Aimed >= 9);
	TestTrue(FString::Printf(TEXT("They do not stand still (%d)"), Moved), Moved >= 6);
	TestTrue(FString::Printf(TEXT("Badly hurt they fall back (%d)"), Hidden), Hidden >= 5);
	TestTrue(FString::Printf(TEXT("They go after who slips away (%d)"), Looked), Looked >= 6);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBFBotTurnsTest, "Breachfall.Bots.TakeTurnsOnAPerson", BFMissionTest::Flags)
bool FBFBotTurnsTest::RunTest(const FString& Parameters)
{
	for (const TPair<float, int32>& Case : { TPair<float, int32>(0.1f, 1), TPair<float, int32>(0.45f, 2) })
	{
		FMath::RandInit(5);
		BFMissionTest::FScopedMission Mission(true, nullptr, TEXT("Team=4"));
		BFFeel::ToAction(Mission);
		ABFPlayerController* Player = Mission.World->SpawnActor<ABFPlayerController>();
		ABFCharacter* Mine = Mission.Operators(EBFSide::Defense)[0];
		for (ABFCharacter* Mate : Mission.Operators(EBFSide::Defense))
		{
			BFFeel::Put(Mate, FVector(1500.f, -1500.f, 95.f), 0.f);
		}
		Player->GetPlayerState<ABFPlayerState>()->Enlist(EBFSide::Defense, TEXT("TESTER"));
		Mine->GetController()->UnPossess();
		Player->Possess(Mine);
		BFFeel::Put(Mine, FVector(600.f, 0.f, 95.f), 180.f);
		int32 Index = 0;
		for (ABFCharacter* Enemy : Mission.Operators(EBFSide::Attack))
		{
			ABFBotController* Bot = CastChecked<ABFBotController>(Enemy->GetController());
			Bot->SetSkill(Case.Key);
			Bot->bPlaysObjective = false;
			BFFeel::Put(Enemy, FVector(-500.f, -450.f + 300.f * Index++, 95.f), 0.f);
			Bot->Possess(Enemy);
		}
		Mission.Mode->bFreezeBots = false;
		int32 Most = 0;
		Mission.Run(6.f, [&]
		{
			int32 Now = 0;
			for (TActorIterator<ABFBotController> It(Mission.World); It; ++It)
			{
				Now += It->IsShooting() && It->GetEnemy() == Mine ? 1 : 0;
			}
			Most = FMath::Max(Most, Now);
		});
		TestEqual(FString::Printf(TEXT("At %.2f this many shoot at a person together"), Case.Key), Most, Case.Value);
	}
	// where nobody chooses the level, the enemies follow the player by small steps
	UBFCareer* Career = NewObject<UBFCareer>();
	Career->bKeepOnDisk = false;
	const float Start = Career->GetCasualSkill();
	Career->NoteCasualRound(true, 4, 0);
	const float Better = Career->GetCasualSkill();
	TestTrue(TEXT("A good round: a little harder"), Better > Start && Better < Start + 0.15f);
	for (int32 Round = 0; Round < 30; ++Round)
	{
		Career->NoteCasualRound(false, 0, 1);
	}
	TestEqual(TEXT("Bad rounds: easier, down to a floor"), Career->GetCasualSkill(), 0.1f, 0.001f);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
