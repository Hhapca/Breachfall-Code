// Mission tests: the drone phase, the two drones of an attacker, their acceleration, the cameras, the rifle.
// They run the real game mode in a throw-away world, with bots on both sides and no models. Run with tools/test.ps1.

#include "Testing/BFTestMission.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Player/BFPlayerController.h"
#include "UI/BFMissionView.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBFDronePhaseTest, "Breachfall.Mission.DronePhaseLastsOneMinute", BFMissionTest::Flags)
bool FBFDronePhaseTest::RunTest(const FString& Parameters)
{
	BFMissionTest::FScopedMission Mission;
	if (!TestNotNull(TEXT("Game mode"), Mission.Mode) || !TestNotNull(TEXT("Match state"), Mission.Match))
	{
		return false;
	}
	TestEqual(TEXT("The mission starts with the drones"), Mission.Match->GetPhase(), EBFPhase::Droning);
	TestEqual(TEXT("The drone phase is exactly one minute"), Mission.Match->GetTimeLeft(), 60.f, 0.001f);
	TestEqual(TEXT("The defenders are in the house"), Mission.Operators(EBFSide::Defense).Num(), 2);
	TestEqual(TEXT("No attacker is there yet"), Mission.Operators(EBFSide::Attack).Num(), 0);
	TestEqual(TEXT("Only one drone of each attacker"), Mission.Drones().Num(), 2);

	Mission.Run(59.8f, [] {}, 0.1f);
	TestEqual(TEXT("After 59.8 seconds the phase is still the drones'"), Mission.Match->GetPhase(), EBFPhase::Droning);
	TestEqual(TEXT("After 59.8 seconds still no attacker"), Mission.Operators(EBFSide::Attack).Num(), 0);

	Mission.Run(0.4f, [] {}, 0.1f);
	TestEqual(TEXT("After a minute the action begins"), Mission.Match->GetPhase(), EBFPhase::Action);
	TestEqual(TEXT("The attackers have arrived"), Mission.Operators(EBFSide::Attack).Num(), 2);
	TestEqual(TEXT("Their first drones stay where they were left"), Mission.Drones().Num(), 2);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBFTwoDronesTest, "Breachfall.Mission.AttackersHaveTwoDrones", BFMissionTest::Flags)
bool FBFTwoDronesTest::RunTest(const FString& Parameters)
{
	BFMissionTest::FScopedMission Mission;
	int32 Attackers = 0;
	for (TActorIterator<ABFPlayerState> It(Mission.World); It; ++It)
	{
		const UBFDroneKit* Kit = It->Drones;
		if (It->GetSide() == EBFSide::Attack)
		{
			++Attackers;
			TestEqual(TEXT("An attacker has exactly two drones"), Kit->GetUnits().Num(), 2);
			TestEqual(TEXT("One was launched at the start"), Kit->Count(EBFDroneState::Deployed), 1);
			TestEqual(TEXT("One stays with the operator"), Kit->Count(EBFDroneState::Carried), 1);
		}
		else
		{
			TestEqual(TEXT("A defender has none"), Kit->GetUnits().Num(), 0);
		}
	}
	TestEqual(TEXT("Two attackers"), Attackers, 2);

	// throwing the second one, there is not a third
	for (TActorIterator<ABFPlayerState> It(Mission.World); It; ++It)
	{
		if (It->GetSide() == EBFSide::Attack)
		{
			TestNotNull(TEXT("The second drone can be thrown"), It->Drones->Launch(FVector(-800.f, 0.f, 15.f), 0.f, FVector::ZeroVector));
			TestNull(TEXT("A third one does not exist"), It->Drones->Launch(FVector(-800.f, 50.f, 15.f), 0.f, FVector::ZeroVector));

			// a destroyed drone is lost: it cannot be thrown again
			ABFDrone* Lost = It->Drones->GetDeployed()[0];
			Lost->TakeDamage(1.f, FDamageEvent(), nullptr, nullptr);
			TestTrue(TEXT("One bullet destroys it"), Lost->IsWrecked());
			TestEqual(TEXT("One destroyed"), It->Drones->Count(EBFDroneState::Destroyed), 1);
			TestFalse(TEXT("A destroyed drone cannot be picked up"), It->Drones->PickUp(Lost));
			TestNull(TEXT("And it does not come back"), It->Drones->Launch(FVector(-800.f, 50.f, 15.f), 0.f, FVector::ZeroVector));
			break;
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBFDroneBoostTest, "Breachfall.Gadgets.DroneBoostThreeSecondsInThirty", BFMissionTest::Flags)
bool FBFDroneBoostTest::RunTest(const FString& Parameters)
{
	// the rule alone
	FBFDroneBoost Boost;
	double Now = 100.0;
	float Pushed = 0.f;
	constexpr float Step = 0.02f;
	for (; Now < 100.0 + 29.9; Now += Step)
	{
		Pushed += Boost.Advance(Now, Step, true) ? Step : 0.f;
	}
	TestEqual(TEXT("With the key always held, three seconds in the first thirty"), Pushed, 3.f, 0.03f);
	TestEqual(TEXT("Nothing left before the thirty seconds are over"), Boost.GetReserve(Now), 0.f, 0.001f);
	TestTrue(TEXT("Back after thirty seconds"), Boost.Advance(130.1, Step, true));

	FBFDroneBoost Pieces;
	Pieces.Advance(0.0, 1.f, true);
	Pieces.Advance(10.0, 1.f, true);
	TestEqual(TEXT("The three seconds can be used in pieces"), Pieces.GetReserve(10.0), 1.f, 0.001f);
	TestEqual(TEXT("The thirty seconds run from the first push"), Pieces.GetRecharge(10.0), 20.f, 0.001f);

	// the same on a drone that drives
	BFMissionTest::FScopedMission Mission;
	TArray<ABFDrone*> Drones = Mission.Drones();
	if (!TestTrue(TEXT("A drone"), Drones.Num() > 0))
	{
		return false;
	}
	ABFDrone* Drone = Drones[0];
	Mission.Run(0.5f);
	const auto Drive = [Drone] { Drone->AddMovementInput(FVector::ForwardVector); };
	Mission.Run(1.5f, Drive);
	TestEqual(TEXT("Cruise speed"), static_cast<float>(Drone->GetVelocity().Size2D()), Drone->CruiseSpeed, 5.f);
	Drone->SetBoostHeld(true);
	const double Pressed = Mission.World->GetTimeSeconds();
	Mission.Run(2.f, Drive);
	TestTrue(TEXT("It accelerates"), Drone->IsBoosting());
	TestTrue(TEXT("Much faster than before"), Drone->GetVelocity().Size2D() > Drone->CruiseSpeed * 1.7f);
	Mission.Run(1.2f, Drive);
	TestFalse(TEXT("After three seconds it stops, even with the key held"), Drone->IsBoosting());
	Mission.Run(1.5f, [Drone] { Drone->AddMovementInput(-FVector::ForwardVector); });
	TestTrue(TEXT("Back to the normal speed"), Drone->GetVelocity().Size2D() < Drone->CruiseSpeed + 5.f);

	// picked up and thrown again: the timer is the same
	UBFDroneKit* Kit = Drone->GetKit();
	const int32 Unit = Drone->GetUnit();
	TestTrue(TEXT("The operator picks it up"), Kit->PickUp(Drone));
	TestEqual(TEXT("It is in their hands again"), Kit->Count(EBFDroneState::Carried), 2);
	TestEqual(TEXT("Picking it up gives nothing back"), Kit->GetBoost(Unit).GetReserve(Mission.World->GetTimeSeconds()), 0.f, 0.001f);
	ABFDrone* Again = Kit->Launch(FVector(-900.f, 0.f, 15.f), 0.f, FVector::ZeroVector);
	if (TestNotNull(TEXT("Thrown again"), Again))
	{
		TestEqual(TEXT("The same drone"), Again->GetUnit(), Unit);
		Again->SetBoostHeld(true);
		Mission.Run(1.f, [Again] { Again->AddMovementInput(FVector::ForwardVector); });
		TestFalse(TEXT("It cannot accelerate before the thirty seconds"), Again->IsBoosting());
		Mission.Run(static_cast<float>(Pressed + 30.4 - Mission.World->GetTimeSeconds()));
		Mission.Run(0.4f, [Again] { Again->AddMovementInput(-FVector::ForwardVector); });
		TestTrue(TEXT("Thirty seconds after the first push it can"), Again->IsBoosting());
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBFDroneJumpTest, "Breachfall.Gadgets.DroneJumps", BFMissionTest::Flags)
bool FBFDroneJumpTest::RunTest(const FString& Parameters)
{
	BFMissionTest::FScopedMission Mission;
	TArray<ABFDrone*> Drones = Mission.Drones();
	if (!TestTrue(TEXT("A drone"), Drones.Num() > 0))
	{
		return false;
	}
	ABFDrone* Drone = Drones[0];
	Mission.Run(0.5f);
	const double Floor = Drone->GetActorLocation().Z;
	TestTrue(TEXT("It stands on its wheels"), Drone->GetCharacterMovement()->IsMovingOnGround());
	double Top = Floor;
	Drone->Hop();
	Mission.Run(1.2f, [Drone, &Top] { Top = FMath::Max(Top, Drone->GetActorLocation().Z); }, 0.02f);
	TestTrue(TEXT("It jumps onto the seat of a sofa (45 cm)"), Top - Floor > 45.0);
	TestTrue(TEXT("Not over a window sill (90 cm)"), Top - Floor < 80.0);
	TestTrue(TEXT("And it is on the floor again"), Drone->GetCharacterMovement()->IsMovingOnGround());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBFCameraTest, "Breachfall.Gadgets.CameraLightAndBullets", BFMissionTest::Flags)
bool FBFCameraTest::RunTest(const FString& Parameters)
{
	BFMissionTest::FScopedMission Mission;
	// on a wall, looking back towards the attackers
	ABFSecurityCamera* Camera = Mission.World->SpawnActor<ABFSecurityCamera>(FVector(500.f, 0.f, 250.f), FRotator(0.f, 180.f, 0.f));
	if (!TestNotNull(TEXT("Camera"), Camera))
	{
		return false;
	}
	Mission.Run(0.2f);
	TestFalse(TEXT("Nobody is watching: the light is off"), Camera->IsLightOn());
	Camera->AddWatcher(1);
	TestTrue(TEXT("Somebody is watching: the red light is on"), Camera->IsLightOn());
	Camera->AddWatcher(1);
	Camera->AddWatcher(-1);
	TestTrue(TEXT("One of two leaves: still on"), Camera->IsLightOn());
	Camera->AddWatcher(-1);
	TestFalse(TEXT("The last one leaves: off"), Camera->IsLightOn());
	Camera->AddWatcher(1);

	// an attacker shoots at it
	Mission.Mode->SetTimeLeft(0.05f);
	Mission.Run(0.3f);
	TArray<ABFCharacter*> Attackers = Mission.Operators(EBFSide::Attack);
	if (!TestTrue(TEXT("An attacker"), Attackers.Num() > 0))
	{
		return false;
	}
	UBFWeaponComponent* Rifle = Attackers[0]->Weapon;
	const FVector Eye = Attackers[0]->GetActorLocation() + FVector(0.f, 0.f, 70.f);
	const FVector Middle = Camera->Shell->GetComponentLocation();
	TestFalse(TEXT("Thirty centimetres beside it, nothing happens"), Rifle->Shoot(Eye, Middle + FVector(0.f, 30.f, 0.f) - Eye));
	TestFalse(TEXT("It still works"), Camera->IsBroken());
	TestTrue(TEXT("The bullet hits it"), Rifle->Shoot(Eye, Middle - Eye));
	TestTrue(TEXT("One bullet destroys it"), Camera->IsBroken());
	TestFalse(TEXT("And its light goes out"), Camera->IsLightOn());
	TestFalse(TEXT("No signal any more"), Camera->IsDeviceWorking());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBFVisionTest, "Breachfall.Gadgets.IdentifyOnlyEnemiesInSight", BFMissionTest::Flags)
bool FBFVisionTest::RunTest(const FString& Parameters)
{
	BFMissionTest::FScopedMission Mission;
	Mission.Run(0.2f);
	const TArray<ABFCharacter*> Defenders = Mission.Operators(EBFSide::Defense);
	const TArray<ABFDrone*> Drones = Mission.Drones();
	if (!TestEqual(TEXT("Defenders"), Defenders.Num(), 2) || !TestTrue(TEXT("A drone"), Drones.Num() > 0))
	{
		return false;
	}
	ABFCharacter* Target = Defenders[0];
	const FVector Eye = Drones[0]->GetEyeTransform().GetLocation();
	const FTransform Towards((Target->GetActorLocation() - Eye).Rotation(), Eye);
	const FTransform Away((Eye - Target->GetActorLocation()).Rotation(), Eye);
	TestEqual(TEXT("A drone sees the defender it looks at"), BFVision::FindEnemy(Mission.World, Towards, EBFSide::Attack, 5.f, 3500.f, Drones[0]), static_cast<AActor*>(Target));
	TestNull(TEXT("Not when it looks the other way"), BFVision::FindEnemy(Mission.World, Away, EBFSide::Attack, 5.f, 3500.f, Drones[0]));
	TestNull(TEXT("The defenders do not identify their own"), BFVision::FindEnemy(Mission.World, Towards, EBFSide::Defense, 5.f, 3500.f, Drones[0], true, false));

	AStaticMeshActor* Wall = Mission.Box((Eye + Target->GetActorLocation()) * 0.5f, FVector(20.f, 600.f, 600.f));
	Mission.Run(0.1f); // a new wall stops the eye from the next step of the physics on
	TestNull(TEXT("Not through a wall"), BFVision::FindEnemy(Mission.World, Towards, EBFSide::Attack, 5.f, 3500.f, Drones[0]));
	Wall->Destroy();

	// the position is known to one side only, for five seconds
	Mission.Match->Mark(Target, EBFSide::Attack);
	TestEqual(TEXT("The attackers see the mark"), Mission.Match->GetMarks(EBFSide::Attack).Num(), 1);
	TestEqual(TEXT("The defenders do not"), Mission.Match->GetMarks(EBFSide::Defense).Num(), 0);
	Mission.Run(ABFMatchState::MarkSeconds + 0.3f);
	TestEqual(TEXT("Then it fades"), Mission.Match->GetMarks(EBFSide::Attack).Num(), 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBFRifleTest, "Breachfall.Weapons.MagazineAndReload", BFMissionTest::Flags)
bool FBFRifleTest::RunTest(const FString& Parameters)
{
	BFMissionTest::FScopedMission Mission(false);
	Mission.Run(0.2f);
	const TArray<ABFCharacter*> Defenders = Mission.Operators(EBFSide::Defense);
	if (!TestTrue(TEXT("A defender"), Defenders.Num() > 0))
	{
		return false;
	}
	Mission.Mode->bFreezeBots = true;
	UBFWeaponComponent* Rifle = Defenders[0]->Weapon;
	TestTrue(TEXT("Armed"), Rifle->IsArmed());
	BFMissionTest::PlayerRifle(Rifle);
	TestEqual(TEXT("A full magazine"), Rifle->GetMagazine(), 30);
	TestEqual(TEXT("Four more magazines"), Rifle->GetReserve(), 120);

	// frozen bots let the trigger go at every step: the test pulls it again before the rifle looks at it
	const auto Fire = [Rifle] { Rifle->SetTrigger(true); Rifle->TickComponent(0.f, LEVELTICK_All, nullptr); };
	const double From = Mission.World->GetTimeSeconds();
	while (Rifle->GetMagazine() > 0 && Mission.World->GetTimeSeconds() < From + 10.0)
	{
		Mission.Run(0.02f, Fire, 0.02f);
	}
	const double Seconds = Mission.World->GetTimeSeconds() - From;
	TestEqual(TEXT("Empty"), Rifle->GetMagazine(), 0);
	TestTrue(TEXT("Thirty rounds in about 2.6 seconds (690 a minute)"), FMath::IsWithin(Seconds, 2.3, 3.2));

	Rifle->SetTrigger(false);
	Rifle->Reload();
	TestTrue(TEXT("Reloading"), Rifle->IsReloading());
	Mission.Run(Rifle->ReloadSeconds + 0.1f);
	TestEqual(TEXT("Full again"), Rifle->GetMagazine(), 30);
	TestEqual(TEXT("Thirty rounds less in reserve"), Rifle->GetReserve(), 90);
	Rifle->Reload();
	TestFalse(TEXT("A full magazine is not changed"), Rifle->IsReloading());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBFBulletTest, "Breachfall.Weapons.BulletsHurtEnemies", BFMissionTest::Flags)
bool FBFBulletTest::RunTest(const FString& Parameters)
{
	BFMissionTest::FScopedMission Mission;
	Mission.Mode->SetTimeLeft(0.05f);
	Mission.Run(0.6f);
	const TArray<ABFCharacter*> Attackers = Mission.Operators(EBFSide::Attack);
	const TArray<ABFCharacter*> Defenders = Mission.Operators(EBFSide::Defense);
	if (!TestEqual(TEXT("Attackers"), Attackers.Num(), 2) || !TestEqual(TEXT("Defenders"), Defenders.Num(), 2))
	{
		return false;
	}
	UBFWeaponComponent* Rifle = Attackers[0]->Weapon;
	Rifle->Give(TEXT("ZEFIRO"), TEXT("SCINTILLA")); // six metres: too far for the pellets some bots carry
	ABFCharacter* Target = Defenders[0];
	const FVector Chest = Target->GetActorLocation() + FVector(0.f, 0.f, 25.f);
	const FVector Eye = Chest + FVector(-600.f, 0.f, 0.f);

	TestFalse(TEXT("Past the shoulder, inside the capsule, nothing is hurt"), Rifle->Shoot(Eye + FVector(0.f, 29.f, 0.f), FVector::ForwardVector));
	TestEqual(TEXT("Still untouched"), Target->GetHealth(), Target->GetMaxHealth());
	TestTrue(TEXT("The chest"), Rifle->Shoot(Eye, FVector::ForwardVector));
	TestEqual(TEXT("It hurts"), Target->GetHealth(), Target->GetMaxHealth() - Rifle->Damage, 0.01f);

	// a comrade in the line of fire
	ABFCharacter* Comrade = Attackers[1];
	const FVector Back = Comrade->GetActorLocation() + FVector(-300.f, 0.f, 25.f);
	Rifle->Shoot(Back, FVector::ForwardVector);
	TestEqual(TEXT("A comrade is not hurt"), Comrade->GetHealth(), Comrade->GetMaxHealth());

	Rifle->HeadDamage = GetDefault<UBFWeaponComponent>()->HeadDamage;
	const FVector Head = Target->GetActorLocation() + FVector(-600.f, 0.f, 170.f - 92.f);
	TestTrue(TEXT("The head"), Rifle->Shoot(Head, FVector::ForwardVector));
	TestTrue(TEXT("One to the head is enough"), Target->IsDown());
	TestEqual(TEXT("The mission goes on with one defender"), Mission.Match->GetPhase(), EBFPhase::Action);

	ABFCharacter* Last = Defenders[1];
	Rifle->Shoot(Last->GetActorLocation() + FVector(-600.f, 0.f, 170.f - 92.f), FVector::ForwardVector);
	TestTrue(TEXT("The last one"), Last->IsDown());
	TestEqual(TEXT("The mission is over"), Mission.Match->GetPhase(), EBFPhase::Ended);
	TestEqual(TEXT("The attackers have won"), Mission.Match->GetResult(), EBFResult::AttackWins);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBFArrivalTest, "Breachfall.Mission.PlayersArriveOnTheirSide", BFMissionTest::Flags)
bool FBFArrivalTest::RunTest(const FString& Parameters)
{
	BFMissionTest::FScopedMission Mission; // a mission of defenders
	Mission.Start(NAME_None, FVector(0.f, 0.f, 95.f));
	ABFPlayerController* Player = Mission.World->SpawnActor<ABFPlayerController>();
	for (TActorIterator<APlayerStart> It(Mission.World); Player && It; ++It)
	{
		if (It->PlayerStartTag.IsNone())
		{
			Player->StartSpot = *It; // as the engine does when somebody logs in, before they have a side
		}
	}
	Mission.Mode->HandleStartingNewPlayer(Player);
	const APawn* Operator = Player ? Player->GetPawn() : nullptr;
	if (TestNotNull(TEXT("The player has an operator"), Operator))
	{
		TestTrue(TEXT("Among the defenders, not at the start without a side"), Operator->GetActorLocation().X > 800.0);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBFMissionViewTest, "Breachfall.UI.MissionView", BFMissionTest::Flags)
bool FBFMissionViewTest::RunTest(const FString& Parameters)
{
	TestEqual(TEXT("A minute"), FBFMissionView::Clock(60.f).ToString(), FString(TEXT("1:00")));
	TestEqual(TEXT("A second is shown until it is over"), FBFMissionView::Clock(59.2f).ToString(), FString(TEXT("1:00")));
	TestEqual(TEXT("The last one"), FBFMissionView::Clock(0.3f).ToString(), FString(TEXT("0:01")));
	TestEqual(TEXT("Never below zero"), FBFMissionView::Clock(-2.f).ToString(), FString(TEXT("0:00")));

	// a third player in each side, next to the four bots
	BFMissionTest::FScopedMission Mission;
	auto Join = [&Mission](EBFSide Side, FName Callsign)
	{
		ABFPlayerController* Player = Mission.World->SpawnActor<ABFPlayerController>();
		ABFPlayerState* State = Player ? Player->GetPlayerState<ABFPlayerState>() : nullptr;
		if (State)
		{
			State->Enlist(Side, Callsign);
		}
		return State ? Player : nullptr;
	};
	ABFPlayerController* Defender = Join(EBFSide::Defense, TEXT("MAESTRALE"));
	ABFPlayerController* Attacker = Join(EBFSide::Attack, TEXT("MAESTRALE"));
	if (!TestNotNull(TEXT("A defender's display"), Defender) || !TestNotNull(TEXT("An attacker's display"), Attacker))
	{
		return false;
	}
	ABFSecurityCamera* Cameras[2];
	for (int32 Index = 0; Index < 2; ++Index)
	{
		Cameras[Index] = Mission.World->SpawnActor<ABFSecurityCamera>(FVector(500.f, 400.f * Index, 250.f), FRotator::ZeroRotator);
		Cameras[Index]->Order = 1 - Index; // the second one first
	}
	FBFMissionView View;
	FBFMissionView Theirs;
	auto Look = [&] { View.Read(Defender, 0.05f); Theirs.Read(Attacker, 0.05f); };
	Mission.Run(0.2f, Look);

	TestTrue(TEXT("There is a mission"), View.bMission);
	TestTrue(TEXT("The clock of the drone phase"), View.Phase == EBFPhase::Droning && FMath::IsWithin(View.TimeLeft, 59.f, 60.f));
	if (!TestEqual(TEXT("Three in the team"), View.Team.Num(), 3) || !TestEqual(TEXT("Three enemies"), View.Enemies.Num(), 3))
	{
		return false;
	}
	TestTrue(TEXT("The player comes first"), View.Team[0].bPlayer && View.Team[0].Callsign == TEXT("MAESTRALE"));
	TestFalse(TEXT("Nobody knows the enemies yet"), View.Enemies.ContainsByPredicate([](const FBFTeamCell& One) { return One.bKnown; }));
	TestTrue(TEXT("Two cameras, in order"), View.CamerasTotal == 2 && View.CamerasWorking == 2 && View.Devices.Num() == 2);
	Cameras[0]->DeviceName = INVTEXT("A");
	Cameras[0]->TakeDamage(10.f, FDamageEvent(), nullptr, nullptr);
	Look();
	TestTrue(TEXT("A broken one is struck out"), View.CamerasWorking == 1 && View.Devices.Num() == 2 && !View.Devices[1].bWorking && View.Devices[1].Name.ToString() == TEXT("A"));
	TestTrue(TEXT("An attacker has two drones and no cameras"), Theirs.Drones.Num() == 2 && Theirs.CamerasTotal == 0);

	// identified once: known until the end, even when the mark has faded
	const TArray<ABFCharacter*> Defenders = Mission.Operators(EBFSide::Defense);
	ABFCharacter* Seen = Defenders.Num() > 0 ? Defenders[0] : nullptr;
	if (!TestNotNull(TEXT("A defender in the house"), Seen))
	{
		return false;
	}
	Mission.Match->Mark(Seen, EBFSide::Attack);
	Look();
	TestEqual(TEXT("The attackers see the mark"), Theirs.Marks.Num(), 1);
	TestEqual(TEXT("The defenders do not"), View.Marks.Num(), 0);
	Mission.Run(ABFMatchState::MarkSeconds + 0.3f, Look);
	TestEqual(TEXT("The mark has faded"), Theirs.Marks.Num(), 0);
	auto CellOf = [](const TArray<FBFTeamCell>& Cells, FName Callsign) { return Cells.FindByPredicate([Callsign](const FBFTeamCell& One) { return One.Callsign == Callsign; }); };
	const FBFTeamCell* Cell = CellOf(Theirs.Enemies, Seen->GetCallsign());
	TestTrue(TEXT("The name stays known"), Cell && Cell->bKnown && !Cell->bOut);

	// out of the game: everybody knows
	Mission.Mode->SetTimeLeft(0.05f);
	Mission.Run(0.3f, Look);
	TestEqual(TEXT("The action"), View.Phase, EBFPhase::Action);
	Seen->TakeDamage(500.f, FDamageEvent(), nullptr, nullptr);
	Look();
	Cell = CellOf(Theirs.Enemies, Seen->GetCallsign());
	TestTrue(TEXT("Crossed out for the enemies"), Cell && Cell->bOut);
	Cell = CellOf(View.Team, Seen->GetCallsign());
	TestTrue(TEXT("And for the team"), Cell && Cell->bOut);

	// the end, told to each side
	Mission.Mode->SetTimeLeft(0.05f);
	Mission.Run(0.3f, Look);
	TestEqual(TEXT("Time is up"), View.Phase, EBFPhase::Ended);
	TestTrue(TEXT("The defenders have won, the attackers have not"), View.HasWon() && !Theirs.HasWon());
	TestEqual(TEXT("Both read the same reason"), View.GetEndText().ToString(), Theirs.GetEndText().ToString());
	TestNotEqual(TEXT("And a different title"), View.GetEndTitle().ToString(), Theirs.GetEndTitle().ToString());
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
