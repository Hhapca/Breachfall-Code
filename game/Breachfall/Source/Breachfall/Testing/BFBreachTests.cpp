// Tests of what can be broken, boarded up and climbed: bullets through things, floors, hatches, barricades, reinforcements
// that rise, the rope. Run with tools/test.ps1.

#include "Testing/BFTestMission.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "AI/BFBotController.h"
#include "AI/BFNavGrid.h"
#include "Camera/CameraComponent.h"
#include "Components/InstancedStaticMeshComponent.h"

namespace BFBreachTest
{
	ABFWall* Panel(UWorld* World, EBFPanel Kind, const FVector& Where, const FRotator& Turn, float Width, float Height, float Thickness, bool bWindow = false)
	{
		const FTransform Place(Turn, Where);
		ABFWall* Wall = World->SpawnActorDeferred<ABFWall>(ABFWall::StaticClass(), Place);
		Wall->Kind = Kind;
		Wall->Width = Width;
		Wall->Height = Height;
		Wall->Thickness = Thickness;
		Wall->bWindow = bWindow;
		Wall->FinishSpawning(Place);
		return Wall;
	}

	/** A body on its own feet at a place, looking somewhere. */
	void Put(ABFCharacter* Operator, const FVector& Where, const FRotator& View)
	{
		Operator->SetActorLocation(Where, false, nullptr, ETeleportType::TeleportPhysics);
		Operator->GetController()->SetControlRotation(View);
		Operator->FaceRotation(View);
		Operator->GetCharacterMovement()->Velocity = FVector::ZeroVector;
	}

	void ToAction(BFMissionTest::FScopedMission& Mission)
	{
		Mission.Mode->SetTimeLeft(0.05f);
		Mission.Run(0.3f);
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBFPenetrationTest, "Breachfall.Breach.BulletsThroughThings", BFMissionTest::Flags)
bool FBFPenetrationTest::RunTest(const FString& Parameters)
{
	using namespace BFBreachTest;
	BFMissionTest::FScopedMission Mission;
	ToAction(Mission);
	const TArray<ABFCharacter*> Attackers = Mission.Operators(EBFSide::Attack);
	const TArray<ABFCharacter*> Defenders = Mission.Operators(EBFSide::Defense);
	if (!TestTrue(TEXT("Both sides"), Attackers.Num() > 0 && Defenders.Num() > 0))
	{
		return false;
	}
	ABFCharacter* Shooter = Attackers[0];
	ABFCharacter* Target = Defenders[0];
	BFMissionTest::PlayerRifle(Shooter->Weapon);
	Put(Shooter, FVector(0.f, 2000.f, 95.f), FRotator::ZeroRotator);
	Put(Target, FVector(900.f, 2000.f, 95.f), FRotator(0.f, 180.f, 0.f));
	Mission.Run(0.1f);
	const FVector Eye = Shooter->GetActorLocation() + FVector(40.f, 0.f, 20.f);
	const FVector Way = (Target->GetActorLocation() + FVector(0.f, 0.f, 20.f) - Eye).GetSafeNormal();
	const auto Hurt = [&]
	{
		const float Before = Target->GetHealth();
		Shooter->Weapon->Shoot(Eye, Way);
		return Before - Target->GetHealth();
	};
	const float Free = Hurt();
	TestTrue(FString::Printf(TEXT("In the open it hurts (%.1f)"), Free), Free > 20.f);
	// a door, 4.5 cm thick; then a second one behind it; then a third
	Mission.Box(FVector(300.f, 2000.f, 110.f), FVector(4.5f, 100.f, 220.f));
	Mission.Run(0.05f);
	const float One = Hurt();
	TestEqual(TEXT("Through one thing, three tenths less"), One / Free, 0.7f, 0.03f);
	Target->WearArmorPlate();
	Mission.Box(FVector(420.f, 2000.f, 110.f), FVector(40.f, 100.f, 220.f));
	Mission.Run(0.05f);
	const float Two = Hurt();
	TestEqual(TEXT("Through two, half"), Two / Free, 0.49f, 0.03f);
	AStaticMeshActor* Third = Mission.Box(FVector(560.f, 2000.f, 110.f), FVector(4.5f, 100.f, 220.f));
	Mission.Run(0.05f);
	TestEqual(TEXT("Not through three"), Hurt(), 0.f);
	Third->SetActorLocation(FVector(560.f, 2600.f, 110.f));
	Mission.Run(0.05f);
	TestEqual(TEXT("Stone, earth and brick stop it"), UBFWeaponComponent::GetPassable(TEXT("Brick")) + UBFWeaponComponent::GetPassable(TEXT("Concrete")) + UBFWeaponComponent::GetPassable(TEXT("Grass")), 0.f);
	TestTrue(TEXT("Wood lets more through than metal"), UBFWeaponComponent::GetPassable(TEXT("Wood")) > UBFWeaponComponent::GetPassable(TEXT("Metal")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBFSoftFloorTest, "Breachfall.Breach.FloorsAndHatches", BFMissionTest::Flags)
bool FBFSoftFloorTest::RunTest(const FString& Parameters)
{
	using namespace BFBreachTest;
	BFMissionTest::FScopedMission Mission;
	Mission.Run(0.2f);
	const TArray<ABFCharacter*> Defenders = Mission.Operators(EBFSide::Defense);
	const TArray<ABFCharacter*> Attackers0 = Mission.Operators(EBFSide::Attack);
	if (!TestTrue(TEXT("Defenders"), Defenders.Num() > 0))
	{
		return false;
	}
	ABFCharacter* Below = Defenders[0];
	const FRotator Up(90.f, 0.f, 0.f);
	// two panels 3 m up: boards on joists, and a hatch
	ABFWall* Floor = Panel(Mission.World, EBFPanel::Floor, FVector(100.f, 2000.f, 300.f), Up, 200.f, 200.f, 26.f);
	ABFWall* Hatch = Panel(Mission.World, EBFPanel::Hatch, FVector(60.f, 2600.f, 300.f), Up, 120.f, 120.f, 26.f);
	ABFWall* Closed = Panel(Mission.World, EBFPanel::Hatch, FVector(60.f, 3200.f, 300.f), Up, 120.f, 120.f, 26.f);
	Mission.Run(0.1f);
	TestTrue(TEXT("The front of a floor is up"), Floor->GetActorForwardVector().Z > 0.99);

	// reinforced from below only
	Put(Below, FVector(60.f, 3200.f, 95.f), FRotator(60.f, 0.f, 0.f));
	Mission.Run(0.1f);
	TestTrue(TEXT("A defender under a hatch can reinforce it"), Closed->CanInteract(Below));
	TestFalse(TEXT("A floor on joists takes no steel"), Floor->CanInteract(Below));
	const int32 Pool = Mission.Match->GetReinforcements();
	Closed->Interact(Below);
	Closed->BuildNow();
	TestTrue(TEXT("Steel under the hatch"), Closed->IsReinforced() && Closed->GetSteelSide() < 0);
	TestEqual(TEXT("From the same stock as the walls"), Mission.Match->GetReinforcements(), Pool - 1);

	// somebody on each of them
	Put(Below, FVector(0.f, 2000.f, 410.f), FRotator(-89.f, 0.f, 0.f));
	Mission.Run(0.4f);
	TestTrue(FString::Printf(TEXT("One stands on it (%.0f)"), Below->GetActorLocation().Z), Below->GetActorLocation().Z > 390.0);
	ABFWall::BlastAround(Mission.World, FVector(0.f, 2000.f, 316.f), 45.f, false);
	Floor->BuildNow();
	Mission.Run(0.5f);
	TestTrue(TEXT("The charge opens the boards"), Floor->GetLayerArea(ABFWall::FrontSkin) < 200.f * 200.f - 3000.f);
	TestTrue(FString::Printf(TEXT("But nobody falls between the joists (%.0f)"), Below->GetActorLocation().Z), Below->GetActorLocation().Z > 360.0);
	bool bThrough = false;
	for (float X = -30.f; X <= 30.f; X += 6.f)
	{
		FHitResult Hit;
		FCollisionQueryParams Params(SCENE_QUERY_STAT(BFTest), true, Below);
		bThrough |= !Mission.World->LineTraceSingleByChannel(Hit, FVector(X, 2012.f, 350.f), FVector(X, 2012.f, 200.f), ECC_Visibility, Params);
	}
	TestTrue(TEXT("One sees through it into the room"), bThrough);

	Put(Below, FVector(0.f, 2600.f, 410.f), FRotator(-89.f, 0.f, 0.f));
	Mission.Run(0.4f);
	TestTrue(TEXT("One stands on a hatch"), Below->GetActorLocation().Z > 390.0);
	int32 Blows = 0;
	while (!Hatch->IsGone() && Blows < 10)
	{
		++Blows;
		Hatch->Punch(FVector(5.f * Blows, 2590.f, 313.f), FVector(0.f, 0.f, -1.f));
	}
	TestEqual(TEXT("Three blows open it"), Blows, 3);
	Mission.Run(1.2f);
	TestTrue(FString::Printf(TEXT("And whoever is on it is in the room below (%.0f)"), Below->GetActorLocation().Z), Below->GetActorLocation().Z < 100.0);

	for (int32 Blow = 0; Blow < 6; ++Blow)
	{
		Closed->Punch(FVector(5.f * Blow, 3190.f, 313.f), FVector(0.f, 0.f, -1.f));
	}
	ABFWall::BlastAround(Mission.World, FVector(0.f, 3200.f, 316.f), 45.f, false);
	TestFalse(TEXT("With steel under it, blows and a normal charge are not enough"), Closed->IsGone());
	ABFWall::BlastAround(Mission.World, FVector(0.f, 3200.f, 316.f), 45.f, true);
	TestTrue(TEXT("A hard breach is"), Closed->IsGone());
	Hatch->Reset();
	Closed->Reset();
	Hatch->BuildNow();
	TestTrue(TEXT("A new round closes them"), !Hatch->IsGone() && !Closed->IsGone() && !Closed->IsReinforced() && Hatch->GetLayerArea(ABFWall::FrontSkin) > 14000.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBFBarricadeTest, "Breachfall.Breach.Barricades", BFMissionTest::Flags)
bool FBFBarricadeTest::RunTest(const FString& Parameters)
{
	using namespace BFBreachTest;
	BFMissionTest::FScopedMission Mission;
	Mission.Run(0.2f);
	const TArray<ABFCharacter*> Defenders = Mission.Operators(EBFSide::Defense);
	if (!TestTrue(TEXT("Defenders"), Defenders.Num() > 0))
	{
		return false;
	}
	ABFCharacter* Defender = Defenders[0];
	Put(Defender, FVector(-100.f, 500.f, 95.f), FRotator::ZeroRotator);
	ABFWall* Boards = Panel(Mission.World, EBFPanel::Barricade, FVector(0.f, 500.f, 0.f), FRotator::ZeroRotator, 100.f, 210.f, 3.4f);
	Mission.Run(0.1f);
	const auto Sees = [&](const FVector& From, const FVector& To)
	{
		FHitResult Hit;
		FCollisionQueryParams Params(SCENE_QUERY_STAT(BFTest), true, Defender);
		return !Mission.World->LineTraceSingleByChannel(Hit, From, To, ECC_Visibility, Params);
	};
	const FVector Near(-60.f, 510.f, 131.f), Far(60.f, 510.f, 131.f);
	TestTrue(TEXT("Nothing there before it is put up"), Boards->IsGone() && Sees(Near, Far));
	TestTrue(TEXT("The key is held"), Defender->StartWork(Boards));
	Mission.Run(0.5f * BFMatch::BarricadeSeconds);
	TestTrue(TEXT("Half way: not yet"), Boards->IsGone() && Defender->IsWorking());
	Mission.Run(0.5f * BFMatch::BarricadeSeconds + 0.3f);
	TestTrue(TEXT("Put up"), !Boards->IsGone() && !Defender->IsWorking());
	TestFalse(TEXT("Nobody sees through it"), Sees(Near, Far));
	TestTrue(TEXT("For the bots a door with boards is still a way"), UBFNavGrid::Get(Mission.World)->IsFree(FVector(0.f, 500.f, 0.f)));

	// planks of 22.5 cm from the gap of the drones to the lintel: a clamp at each end of each, three brackets for each upright
	const int32 Planks = FMath::RoundToInt32((210.f - 24.f) / (22.5f + 0.6f));
	TestEqual(TEXT("Each plank is clamped at both ends"), Boards->Trims->GetInstanceCount(), 2 * Planks);
	TestEqual(TEXT("The two uprights are fixed to the frame"), Boards->TrimsBack->GetInstanceCount(), 6);
	TestTrue(FString::Printf(TEXT("The planks close the door down to the gap (%.0f cm2)"), Boards->GetLayerArea(ABFWall::FrontSkin)), Boards->GetLayerArea(ABFWall::FrontSkin) > 100.f * (210.f - 24.f) * 0.94f);
	TestTrue(TEXT("Under the boards of a door a drone passes"), Sees(FVector(-60.f, 500.f, 11.f), FVector(60.f, 500.f, 11.f)));

	// a bullet: a hole to look through, and the boards stay
	FHitResult Hit;
	FVector Exit;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(BFTest), true, Defender);
	if (TestTrue(TEXT("A bullet meets them"), Mission.World->LineTraceSingleByChannel(Hit, Near, Far, BFCollision::Projectile, Params)))
	{
		TestTrue(TEXT("And goes through"), Boards->Shot(Hit, FVector::ForwardVector, Exit));
	}
	Boards->BuildNow();
	Mission.Run(0.1f);
	TestTrue(TEXT("One sees through the hole"), Sees(Near, Far));
	TestFalse(TEXT("But not beside it"), Sees(Near + FVector(0.f, 25.f, 0.f), Far + FVector(0.f, 25.f, 0.f)));
	TestFalse(TEXT("They stand"), Boards->IsGone());
	int32 Blows = 0;
	const float Whole = Boards->GetLayerArea(ABFWall::FrontSkin);
	while (!Boards->IsGone() && Blows < 10)
	{
		++Blows;
		Boards->Punch(FVector(-1.7f, 480.f + 10.f * Blows, 120.f), FVector::ForwardVector);
		if (Blows == 1)
		{
			Boards->BuildNow();
			const float Left = Boards->GetLayerArea(ABFWall::FrontSkin);
			TestTrue(FString::Printf(TEXT("A blow snaps a few boards (%.0f of %.0f cm2 are left)"), Left, Whole), Left < Whole - 500.f && Left > Whole * 0.6f);
			TestTrue(TEXT("One sees through where they were"), Sees(FVector(-60.f, 490.f, 120.f), FVector(60.f, 490.f, 120.f)));
		}
	}
	TestEqual(TEXT("Three blows bring them down"), Blows, 3);
	TestTrue(TEXT("They can be put up again"), Boards->CanInteract(Defender));

	Boards->PutUp();
	Mission.Run(0.1f);
	TestTrue(TEXT("The defence takes its own away"), Defender->StartWork(Boards));
	Mission.Run(BFMatch::UnbarricadeSeconds + 0.3f);
	TestTrue(TEXT("Gone, quickly"), Boards->IsGone());

	// the attackers only break them
	ToAction(Mission);
	const TArray<ABFCharacter*> Attackers = Mission.Operators(EBFSide::Attack);
	Boards->PutUp();
	TestTrue(TEXT("An attacker cannot use them"), Attackers.Num() > 0 && !Boards->CanInteract(Attackers[0]));
	ABFWall::BlastAround(Mission.World, FVector(-6.f, 500.f, 110.f), 45.f, false);
	TestTrue(TEXT("A charge takes them away"), Boards->IsGone());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBFSteelRiseTest, "Breachfall.Breach.SteelRises", BFMissionTest::Flags)
bool FBFSteelRiseTest::RunTest(const FString& Parameters)
{
	using namespace BFBreachTest;
	BFMissionTest::FScopedMission Mission;
	Mission.Run(0.2f);
	const TArray<ABFCharacter*> Defenders = Mission.Operators(EBFSide::Defense);
	if (!TestTrue(TEXT("Defenders"), Defenders.Num() > 1))
	{
		return false;
	}
	ABFWall* Wall = Panel(Mission.World, EBFPanel::Wall, FVector(0.f, 2000.f, 0.f), FRotator::ZeroRotator, 120.f, 290.f, 12.f);
	Put(Defenders[0], FVector(100.f, 2000.f, 95.f), FRotator(0.f, 180.f, 0.f));
	Put(Defenders[1], FVector(-100.f, 2000.f, 95.f), FRotator::ZeroRotator);
	Mission.Run(0.1f);
	const int32 Pool = Mission.Match->GetReinforcements();
	Defenders[0]->StartWork(Wall);
	Mission.Run(0.2f * BFMatch::ReinforceSeconds);
	// how high the steel has come: the feet of the plates, in the frame of the wall
	const auto Highest = [Wall]()
	{
		double Top = 0.0;
		for (int32 Index = 0; Index < Wall->Rising->GetInstanceCount(); ++Index)
		{
			FTransform Plate;
			Wall->Rising->GetInstanceTransform(Index, Plate);
			Top = FMath::Max(Top, Plate.GetLocation().Z);
		}
		return Top;
	};
	TestTrue(TEXT("It has begun, on the side of who does it"), Wall->IsRising() && Wall->Rising->GetInstanceCount() > 0);
	const double Before = Highest();
	TestFalse(TEXT("Nobody else on the same wall"), Wall->CanInteract(Defenders[1]));
	Mission.Run(0.5f * BFMatch::ReinforceSeconds);
	TestEqual(TEXT("Three plates"), Wall->Rising->GetInstanceCount(), 3);
	TestTrue(FString::Printf(TEXT("They have gone up (%.0f, then %.0f cm)"), Before, Highest()), Before < 60.0 && Highest() > 100.0);
	Defenders[0]->StopWork();
	Mission.Run(0.1f);
	TestTrue(TEXT("Let go: it folds up again and costs nothing"), !Wall->IsReinforced() && Wall->Rising->GetInstanceCount() == 0 && Mission.Match->GetReinforcements() == Pool);
	Defenders[0]->StartWork(Wall);
	Mission.Run(BFMatch::ReinforceSeconds + 0.3f);
	TestEqual(TEXT("At the end they stand: three plates, two bars, two props"), Wall->Ribs->GetInstanceCount() * 100 + Wall->Bars->GetInstanceCount() * 10 + Wall->Props->GetInstanceCount(), 322);
	TestTrue(TEXT("Held to the end: steel"), Wall->IsReinforced() && Wall->Rising->GetInstanceCount() == 0 && Mission.Match->GetReinforcements() == Pool - 1);
	return true;
}

namespace BFBreachTest
{
	/** A small house without rooms: a wall with a window 90 to 230 cm up, a floor behind it, a flat roof at 330. */
	ABFRopeWall* House(const BFMissionTest::FScopedMission& Mission)
	{
		const float Y = 2000.f;
		Mission.Box(FVector(10.f, Y, 52.f), FVector(20.f, 1000.f, 104.f));
		Mission.Box(FVector(10.f, Y, 282.f), FVector(20.f, 1000.f, 74.f));
		Mission.Box(FVector(10.f, Y - 285.f, 165.f), FVector(20.f, 430.f, 330.f));
		Mission.Box(FVector(10.f, Y + 285.f, 165.f), FVector(20.f, 430.f, 330.f));
		Mission.Box(FVector(250.f, Y, 325.f), FVector(500.f, 1000.f, 10.f));
		ABFRopeWall* Wall = Mission.World->SpawnActor<ABFRopeWall>(FVector(0.f, Y, 0.f), FRotator(0.f, 180.f, 0.f));
		Wall->Height = 330.f;
		return Wall;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBFRopeTest, "Breachfall.Breach.Rope", BFMissionTest::Flags)
bool FBFRopeTest::RunTest(const FString& Parameters)
{
	using namespace BFBreachTest;
	BFMissionTest::FScopedMission Mission;
	ABFRopeWall* Wall = House(Mission);
	ToAction(Mission);
	const TArray<ABFCharacter*> Attackers = Mission.Operators(EBFSide::Attack);
	const TArray<ABFCharacter*> Defenders = Mission.Operators(EBFSide::Defense);
	if (!TestTrue(TEXT("Both sides"), Attackers.Num() > 0 && Defenders.Num() > 0))
	{
		return false;
	}
	ABFCharacter* Climber = Attackers[0];
	Put(Defenders[0], FVector(-90.f, 1700.f, 95.f), FRotator::ZeroRotator);
	Put(Climber, FVector(-90.f, 2000.f, 95.f), FRotator::ZeroRotator);
	ABFWall* Boards = Panel(Mission.World, EBFPanel::Barricade, FVector(18.f, 2000.f, 106.f), FRotator::ZeroRotator, 138.f, 136.f, 3.4f, true);
	Boards->PutUp();
	Mission.Run(0.2f);
	TestFalse(TEXT("The defence has no rope"), Wall->CanInteract(Defenders[0]));
	if (!TestTrue(TEXT("An attacker at the foot of the wall can hook it"), Wall->CanInteract(Climber)))
	{
		return false;
	}
	Wall->Interact(Climber);
	Mission.Run(0.8f);
	TestTrue(TEXT("On the rope"), Climber->IsOnRope() && Climber->GetBFMovement()->IsOnRope());
	const FVector Hung = Climber->GetActorLocation();
	Mission.Run(0.5f);
	TestTrue(TEXT("It hangs still"), FVector::Dist(Hung, Climber->GetActorLocation()) < 2.0);
	TestTrue(TEXT("The weapon is free"), Climber->IsWeaponUp());

	Climber->SetUpsideDown(true);
	Mission.Run(1.2f);
	TestTrue(TEXT("Head down the eyes are under the belt"), Climber->FirstPersonCamera->GetComponentLocation().Z < Climber->GetActorLocation().Z - 40.0);
	FVector Point;
	bool bHead = false;
	const FVector Skull = Climber->GetActorLocation() - FVector(0.f, 0.f, 78.f);
	TestTrue(TEXT("And so is the head for a bullet"), Climber->ResolveBullet(Skull - FVector(0.f, 300.f, 0.f), FVector::RightVector, Point, bHead) && bHead);
	Climber->SetUpsideDown(false);

	Mission.Run(3.f, [&] { Climber->AddMovementInput(FVector::UpVector); });
	TestTrue(FString::Printf(TEXT("Up to the edge of the roof (%.0f)"), Climber->GetActorLocation().Z), Climber->GetActorLocation().Z > 275.0 && Climber->GetActorLocation().Z < 290.0);
	FBFVault Way;
	TestTrue(TEXT("The roof is the way"), Climber->GetBFMovement()->FindVault(Way) && Way.bRoof);
	Climber->TryVault();
	Mission.Run(1.3f);
	TestTrue(FString::Printf(TEXT("On the roof (%.0f)"), Climber->GetActorLocation().Z), !Climber->IsOnRope() && Climber->GetActorLocation().Z > 415.0);
	Climber->GetController()->SetControlRotation(FRotator(0.f, 180.f, 0.f));
	TestTrue(TEXT("From its edge one goes down again"), Wall->CanInteract(Climber));
	Wall->Interact(Climber);
	Mission.Run(0.8f);
	TestTrue(TEXT("Hanging under the edge"), Climber->IsOnRope() && Climber->GetActorLocation().Z < 290.0 && Climber->GetActorLocation().X < -50.0);

	// down to the window and in through the boards
	Mission.Run(4.f, [&]
	{
		if (Climber->GetActorLocation().Z > 178.0)
		{
			Climber->AddMovementInput(-FVector::UpVector);
		}
	});
	Way = FBFVault();
	TestTrue(TEXT("The window is the way, boards and all"), Climber->GetBFMovement()->FindVault(Way) && Way.bWindow && Way.Panes.Num() == 1);
	TestTrue(TEXT("In"), Climber->TryVault());
	Mission.Run(1.2f);
	TestTrue(TEXT("The boards are gone"), Boards->IsGone());
	TestTrue(FString::Printf(TEXT("Inside, on the floor (%s)"), *Climber->GetActorLocation().ToCompactString()),
		!Climber->IsOnRope() && Climber->GetActorLocation().X > 50.0 && Climber->GetActorLocation().Z < 100.0 && Climber->GetCharacterMovement()->IsMovingOnGround());

	// down to the ground, and let go in the air
	Put(Climber, FVector(-90.f, 1800.f, 95.f), FRotator::ZeroRotator);
	Mission.Run(0.2f);
	Wall->Interact(Climber);
	Mission.Run(0.8f);
	Mission.Run(1.2f, [&] { Climber->AddMovementInput(-FVector::UpVector); });
	TestTrue(TEXT("The feet touch the ground: off the rope"), !Climber->IsOnRope() && Climber->GetCharacterMovement()->IsMovingOnGround());
	Wall->Interact(Climber);
	Mission.Run(2.5f, [&] { Climber->AddMovementInput(FVector::UpVector); });
	Climber->KnockDown(Defenders[0]->GetController());
	Mission.Run(1.5f);
	TestTrue(TEXT("Hit, they fall"), !Climber->IsOnRope() && Climber->GetActorLocation().Z < 110.0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBFBotWaysTest, "Breachfall.Breach.BotsOnTheRealMap", BFMissionTest::Flags)
bool FBFBotWaysTest::RunTest(const FString& Parameters)
{
	using namespace BFBreachTest;
	// the villa: a bot in through a window, another through a hatch, one through the boards of the front door
	for (const TCHAR* Kind : { TEXT("window"), TEXT("hatch"), TEXT("door"), TEXT("door"), TEXT("door"), TEXT("door") })
	{
		BFMissionTest::FScopedMission Mission(false, TEXT("/Game/Maps/L_TestRange"));
		Mission.Run(0.2f);
		for (ABFCharacter* Defender : Mission.Operators(EBFSide::Defense))
		{
			Defender->BleedOut(); // out of the way
			break;
		}
		ToAction(Mission);
		const TArray<ABFCharacter*> Attackers = Mission.Operators(EBFSide::Attack);
		for (ABFCharacter* Defender : Mission.Operators(EBFSide::Defense))
		{
			Defender->SetActorLocation(FVector(3000.f, 2500.f, 95.f), false, nullptr, ETeleportType::TeleportPhysics);
			Defender->GetController()->SetActorTickEnabled(false); // it stays there, out of the fight
		}
		int32 Up = 0;
		ABFWall* Goal = nullptr;
		for (TActorIterator<ABFWall> It(Mission.World); It; ++It)
		{
			Up += It->IsBarricade() && !It->IsGone() ? 1 : 0;
			const bool bThis = FCString::Strcmp(Kind, TEXT("hatch")) == 0 ? It->Kind == EBFPanel::Hatch && It->RoomBack == TEXT("SOGGIORNO") && !It->IsReinforced()
				: FCString::Strcmp(Kind, TEXT("window")) == 0 ? It->IsBarricade() && It->bWindow && It->RoomFront == TEXT("SOGGIORNO")
				: It->IsBarricade() && !It->bWindow && It->RoomBack.IsNone() && It->RoomFront == TEXT("SOGGIORNO");
			Goal = !Goal && bThis ? *It : Goal;
		}
		if (!TestTrue(FString::Printf(TEXT("The ways in from outside start with their boards (%d)"), Up), Up >= 8) || !TestNotNull(Kind, Goal) || !TestTrue(TEXT("Attackers"), Attackers.Num() > 0))
		{
			return false;
		}
		ABFCharacter* Bot = Attackers[0];
		ABFBotController* Mind = Cast<ABFBotController>(Bot->GetController());
		if (FCString::Strcmp(Kind, TEXT("door")) == 0)
		{
			Mind->RopeChance = 0.f;
			Mind->TakeRopeWay(nullptr);
		}
		else
		{
			Mind->TakeRopeWay(Goal);
		}
		bool bIn = false;
		float Taken = 0.f;
		while (!bIn && Taken < 60.f)
		{
			Mission.Run(0.5f);
			Taken += 0.5f;
			const FVector At = Bot->GetActorLocation();
			bIn = At.X > 22.0 && At.X < 978.0 && FMath::Abs(At.Y) < 578.0 && At.Z < 200.0;
		}
		TestTrue(FString::Printf(TEXT("In by the %s in %.0f s (at %s, boards or hatch gone: %d)"), Kind, Taken, *Bot->GetActorLocation().ToCompactString(), Goal->IsGone()), bIn && Goal->IsGone());
		UE_LOG(LogBreachfall, Display, TEXT("VAULT a bot goes in by the %s in %.1f s"), Kind, Taken);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBFSameSpotTest, "Breachfall.Breach.BlowsOnTheSameSpot", BFMissionTest::Flags)
bool FBFSameSpotTest::RunTest(const FString& Parameters)
{
	using namespace BFBreachTest;
	// three blows bring the boards down also when they all land on the same spot, where there is already a hole
	for (const float Pitch : { -30.f, -20.f, -10.f, 0.f })
	{
		for (const float Yaw : { -8.f, 0.f, 8.f })
		{
			BFMissionTest::FScopedMission Mission(true, TEXT("/Game/Maps/L_TestRange"));
			ToAction(Mission);
			ABFCharacter* Kicker = Mission.Operators(EBFSide::Attack)[0];
			Put(Kicker, FVector(-30.f, -350.f, 110.f), FRotator(Pitch, Yaw, 0.f));
			Mission.Run(0.3f);
			FHitResult Hit;
			FCollisionQueryParams Params(SCENE_QUERY_STAT(BFTest), false, Kicker);
			const FVector Eye = Kicker->GetPawnViewLocation();
			Mission.World->SweepSingleByChannel(Hit, Eye, Eye + FRotator(Pitch, Yaw, 0.f).Vector() * 110.f, FQuat::Identity, ECC_Visibility, FCollisionShape::MakeSphere(9.f), Params);
			ABFWall* Boards = Cast<ABFWall>(Hit.GetActor());
			if (!TestTrue(TEXT("Boards in front"), Boards && Boards->IsBarricade()))
			{
				return false;
			}
			for (int32 Blow = 0; Blow < 3; ++Blow)
			{
				Kicker->GetController()->SetControlRotation(FRotator(Pitch, Yaw, 0.f));
				Kicker->TryMelee();
				Mission.Run(1.2f);
			}
			TestTrue(FString::Printf(TEXT("Down after three blows, looking %.0f, %.0f (strength left %.0f)"), Pitch, Yaw, Boards->GetStrength()), Boards->IsGone());
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBFVillaMaterialsTest, "Breachfall.Breach.MaterialsOfTheVilla", BFMissionTest::Flags)
bool FBFVillaMaterialsTest::RunTest(const FString& Parameters)
{
	using namespace BFBreachTest;
	BFMissionTest::FScopedMission Mission(true, TEXT("/Game/Maps/L_TestRange"));
	ToAction(Mission);
	ABFCharacter* Shooter = Mission.Operators(EBFSide::Attack)[0];
	ABFCharacter* Target = Mission.Operators(EBFSide::Defense)[0];
	BFMissionTest::PlayerRifle(Shooter->Weapon);
	const auto Hurt = [&](const FVector& From, const FVector& To)
	{
		Put(Shooter, From, (To - From).Rotation());
		Put(Target, To, FRotator(0.f, 180.f, 0.f));
		Mission.Run(0.1f);
		const float Before = Target->GetHealth();
		const FVector Eye = Shooter->GetActorLocation() + FVector(0.f, 0.f, 25.f);
		Shooter->Weapon->Shoot(Eye, Target->GetActorLocation() + FVector(0.f, 0.f, 25.f) - Eye);
		return Before - Target->GetHealth();
	};
	const float Front = Hurt(FVector(-160.f, -350.f, 97.f), FVector(160.f, -350.f, 110.f));
	TestTrue(FString::Printf(TEXT("Through the boards and the closed front door (%.1f)"), Front), Front > 8.f && Front < 25.f);
	Target->WearArmorPlate();
	TestEqual(TEXT("Not through the bricks"), Hurt(FVector(-160.f, -200.f, 97.f), FVector(160.f, -200.f, 110.f)), 0.f);
	const float Inside = Hurt(FVector(420.f, -300.f, 110.f), FVector(800.f, -300.f, 110.f));
	TestTrue(FString::Printf(TEXT("Through the plasterboard between two rooms (%.1f)"), Inside), Inside > 15.f);
	// from the roof into the room under the soft boards, between two joists
	Put(Target, FVector(800.f, -125.f, 110.f), FRotator::ZeroRotator);
	Mission.Run(0.1f);
	int32 Down = 0;
	int32 Stone = 0;
	for (float Y = -190.f; Y <= -60.f; Y += 13.f)
	{
		FHitResult Hit;
		FVector Exit;
		FCollisionQueryParams Params(SCENE_QUERY_STAT(BFTest), true);
		if (Mission.World->LineTraceSingleByChannel(Hit, FVector(760.f, Y, 420.f), FVector(760.f, Y, 200.f), BFCollision::Projectile, Params))
		{
			ABFWall* Roof = Cast<ABFWall>(Hit.GetActor());
			Down += Roof && Roof->Kind == EBFPanel::Floor && Roof->Shot(Hit, -FVector::UpVector, Exit) ? 1 : 0;
		}
		if (Mission.World->LineTraceSingleByChannel(Hit, FVector(200.f, Y, 420.f), FVector(200.f, Y, 200.f), BFCollision::Projectile, Params))
		{
			Stone += Hit.GetActor() && !Hit.GetActor()->IsA<ABFWall>() ? 1 : 0;
		}
	}
	TestTrue(FString::Printf(TEXT("Bullets go down through the soft roof (%d of 11)"), Down), Down >= 7);
	TestEqual(TEXT("The rest of the roof is concrete"), Stone, 11);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
