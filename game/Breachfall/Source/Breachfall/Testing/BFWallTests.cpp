// Tests of the walls that can be broken and reinforced. Run with tools/test.ps1.

#include "Testing/BFTestMission.h"
#include "Components/InstancedStaticMeshComponent.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace BFWallTest
{
	/** A section of wall halfway between two points, standing on the floor, its front towards To. */
	ABFWall* Between(UWorld* World, const FVector& From, const FVector& To)
	{
		const FVector Middle = (From + To) * 0.5f;
		const FRotator Facing(0.f, (To - From).GetSafeNormal2D().Rotation().Yaw, 0.f);
		return World->SpawnActor<ABFWall>(FVector(Middle.X, Middle.Y, 0.f), Facing);
	}

	/** Whether a line between two points meets the wall. */
	bool Blocks(UWorld* World, const ABFWall* Wall, const FVector& From, const FVector& To)
	{
		FHitResult Hit;
		FCollisionQueryParams Params(SCENE_QUERY_STAT(BFWallTest), true);
		for (TActorIterator<ABFCharacter> It(World); It; ++It)
		{
			Params.AddIgnoredActor(*It); // the line starts in the eyes of one and ends in the chest of another
		}
		return World->LineTraceSingleByChannel(Hit, From, To, BFCollision::Projectile, Params) && Hit.GetActor() == Wall;
	}

	/** The lengths of wood on one face, as boxes in the frame of the wall. */
	TArray<FBox> Lengths(const UInstancedStaticMeshComponent* Wood)
	{
		TArray<FBox> Boxes;
		for (int32 Index = 0; Index < Wood->GetInstanceCount(); ++Index)
		{
			FTransform Length;
			Wood->GetInstanceTransform(Index, Length);
			Boxes.Add(Wood->GetStaticMesh()->GetBoundingBox().TransformBy(Length));
		}
		return Boxes;
	}

	/** Each length lies on its own face and inside the panel, and along its middle there is always wall behind it. Out: 1 front, -1 back. */
	void Follow(FAutomationTestBase& Test, const ABFWall* Wall, const TArray<FBox>& Wood, double Out, const TCHAR* When)
	{
		for (const FBox& Box : Wood)
		{
			const FVector Middle = Box.GetCenter();
			const FString Which = FString::Printf(TEXT("%s: the length at %s, %s cm"), When, *Middle.ToCompactString(), *Box.GetSize().ToCompactString());
			Test.TestTrue(Which + TEXT(", is between floor and ceiling"), Box.Min.Z > -0.1 && Box.Max.Z < Wall->Height + 0.1);
			Test.TestTrue(Which + TEXT(", does not go past the ends of the wall"), Box.Min.Y > -0.5 * Wall->Width - 0.1 && Box.Max.Y < 0.5 * Wall->Width + 0.1);
			const double Foot = Out > 0.0 ? Box.Min.X : -Box.Max.X;
			Test.TestEqual(Which + TEXT(", touches its face"), Foot, 0.5 * Wall->Thickness, 0.2);
			const bool bUpright = FMath::IsNearlyEqual(Box.GetSize().X, 2.2, 0.1); // a slat, also when little is left of it
			const double Half = 0.5 * FMath::Max(Box.GetSize().Y, Box.GetSize().Z);
			int32 Floating = 0;
			for (double Along = -Half; Along <= Half; Along += 1.0)
			{
				const FVector2f At(static_cast<float>(Middle.Y + 0.5 * Wall->Width + (bUpright ? 0.0 : Along)), static_cast<float>(Middle.Z + (bUpright ? Along : 0.0)));
				Floating += Wall->IsOpenAt(Wall->FromWall(At, 0.f)) ? 1 : 0;
			}
			Test.TestEqual(Which + TEXT(", never crosses an opening (cm of it in the air)"), Floating, 0);
		}
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBFWallBulletsTest, "Breachfall.World.WallBulletsBlowsAndCharges", BFMissionTest::Flags)
bool FBFWallBulletsTest::RunTest(const FString& Parameters)
{
	BFMissionTest::FScopedMission Mission;
	Mission.Mode->SetTimeLeft(0.05f);
	Mission.Run(0.3f); // the action: the attackers are in
	const TArray<ABFCharacter*> Attackers = Mission.Operators(EBFSide::Attack);
	const TArray<ABFCharacter*> Defenders = Mission.Operators(EBFSide::Defense);
	if (!TestTrue(TEXT("Both sides"), Attackers.Num() > 0 && Defenders.Num() > 0))
	{
		return false;
	}
	ABFCharacter* Shooter = Attackers[0];
	ABFCharacter* Target = Defenders[0];
	const FVector Eye = Shooter->GetActorLocation() + FVector(0.f, 0.f, 60.f);
	const FVector Aim = Target->GetActorLocation() + FVector(0.f, 0.f, 20.f);
	ABFWall* Wall = BFWallTest::Between(Mission.World, Eye, Aim);
	if (!TestNotNull(TEXT("Wall"), Wall))
	{
		return false;
	}
	Mission.Run(0.1f);
	const float Whole = Wall->Width * Wall->Height;
	TestEqual(TEXT("A new wall is whole"), Wall->GetLayerArea(ABFWall::FrontSkin), Whole, 1.f);
	TestTrue(TEXT("It stops the eye"), BFWallTest::Blocks(Mission.World, Wall, Eye, Aim));
	TestFalse(TEXT("It is not damaged"), Wall->IsDamaged());

	// a bullet: a hole in, a hole out, and on into the defender with less force
	const float Health = Target->GetHealth();
	TestTrue(TEXT("The bullet goes through the plasterboard and hits the defender"), Shooter->Weapon->Shoot(Eye, Aim - Eye));
	TestEqual(TEXT("Two holes: where it went in and where it came out"), Wall->GetHoleCount(), 2);
	TestTrue(FString::Printf(TEXT("The defender is hurt (%.1f)"), Target->GetHealth()), Target->GetHealth() < Health);
	TestTrue(TEXT("Less than without the wall"), Health - Target->GetHealth() < Shooter->Weapon->Damage - 0.5f);
	Wall->BuildNow();
	Mission.Run(0.1f);
	TestTrue(TEXT("Both skins have lost a little"), Wall->GetLayerArea(ABFWall::FrontSkin) < Whole && Wall->GetLayerArea(ABFWall::BackSkin) < Whole);
	TestFalse(TEXT("The line of the bullet is open now"), BFWallTest::Blocks(Mission.World, Wall, Eye, Aim));
	TestTrue(TEXT("A little beside it, still wall"), BFWallTest::Blocks(Mission.World, Wall, Eye + FVector(0.f, 0.f, 30.f), Aim + FVector(0.f, 0.f, 30.f)));

	// a blow with the rifle: a hole as large as a fist in both skins
	const FVector Low = Wall->FromWall(FVector2f(Wall->Width * 0.3f, 100.f), -Wall->Thickness * 0.5f);
	Wall->Punch(Low, Wall->GetActorForwardVector());
	TestEqual(TEXT("A blow opens both skins"), Wall->GetHoleCount(), 4);
	Wall->BuildNow();
	Mission.Run(0.1f);
	const FVector Through = Wall->GetActorForwardVector() * 60.f;
	TestFalse(TEXT("The eye passes the hole of a blow"), BFWallTest::Blocks(Mission.World, Wall, Low - Through, Low + Through));

	// a charge: an opening a person can pass through, down to the floor
	const FVector Centre = Wall->FromWall(FVector2f(Wall->Width * 0.5f, 120.f), -Wall->Thickness * 0.5f - 4.f);
	TestEqual(TEXT("The charge reaches this wall"), ABFWall::BlastAround(Mission.World, Centre, 45.f, false), 1);
	Wall->BuildNow();
	Mission.Run(0.1f);
	TestTrue(TEXT("Open in the middle"), Wall->IsOpenAt(Wall->FromWall(FVector2f(Wall->Width * 0.5f, 120.f), 0.f)));
	TestTrue(TEXT("Open at knee height"), Wall->IsOpenAt(Wall->FromWall(FVector2f(Wall->Width * 0.5f, 40.f), 0.f)));
	TestTrue(TEXT("Open at head height"), Wall->IsOpenAt(Wall->FromWall(FVector2f(Wall->Width * 0.5f, 180.f), 0.f)));
	for (const float Height : { 40.f, 120.f, 180.f })
	{
		const FVector At = Wall->FromWall(FVector2f(Wall->Width * 0.5f, Height), 0.f);
		TestFalse(FString::Printf(TEXT("Nothing stops a line through the opening at %.0f cm"), Height), BFWallTest::Blocks(Mission.World, Wall, At - Through, At + Through));
	}
	TestTrue(FString::Printf(TEXT("A large part of the wall is gone (%.0f of %.0f cm2)"), Wall->GetLayerArea(ABFWall::FrontSkin), Whole),
		Wall->GetLayerArea(ABFWall::FrontSkin) < Whole - 90.f * 150.f);
	TestTrue(TEXT("A broken wall cannot be reinforced"), Wall->IsDamaged() && !Wall->CanInteract(Target));

	// a new round: whole again
	Wall->Reset();
	Wall->BuildNow();
	TestEqual(TEXT("The new round mends it"), Wall->GetHoleCount(), 0);
	TestEqual(TEXT("All the board is back"), Wall->GetLayerArea(ABFWall::BackSkin), Whole, 1.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBFWallTrimsTest, "Breachfall.World.WallTrims", BFMissionTest::Flags)
bool FBFWallTrimsTest::RunTest(const FString& Parameters)
{
	BFMissionTest::FScopedMission Mission;
	const FTransform Place(FRotator::ZeroRotator, FVector(0.f, 0.f, 5000.f));
	ABFWall* Wall = Mission.World->SpawnActorDeferred<ABFWall>(ABFWall::StaticClass(), Place);
	if (!TestNotNull(TEXT("Wall"), Wall))
	{
		return false;
	}
	// the moulding of the refuge: it grows out of the wall and up from its foot, not from its middle as the cube does
	UStaticMesh* Moulding = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Rifugio/Modelli/Profilo_Miele.Profilo_Miele"));
	if (!TestNotNull(TEXT("Moulding"), Moulding))
	{
		return false;
	}
	Wall->TrimMesh = Moulding;
	Wall->TrimFront = FVector(7.f, 0.f, 0.f);    // a thin skirting, and slats over it
	Wall->bPanelledFront = true;
	Wall->TrimBack = FVector(16.f, 100.f, 9.f);  // skirting, rail, cornice
	Wall->FinishSpawning(Place);
	Wall->BuildNow();
	const int32 Slats = FMath::RoundToInt32(Wall->Width / 8.5f);
	const TArray<FBox> Front = BFWallTest::Lengths(Wall->Trims);
	const TArray<FBox> Back = BFWallTest::Lengths(Wall->TrimsBack);
	TestEqual(TEXT("On the front the skirting and a slat every 8.5 cm"), Front.Num(), 1 + Slats);
	TestEqual(TEXT("On the back skirting, rail and cornice"), Back.Num(), 3);
	TestTrue(TEXT("They have no body"), Wall->Trims->GetCollisionEnabled() == ECollisionEnabled::NoCollision && Wall->TrimsBack->GetCollisionEnabled() == ECollisionEnabled::NoCollision);
	BFWallTest::Follow(*this, Wall, Front, 1.0, TEXT("Whole, front"));
	BFWallTest::Follow(*this, Wall, Back, -1.0, TEXT("Whole, back"));
	TArray<double> Places;
	for (const FBox& Box : Front)
	{
		if (Box.GetSize().Z < Box.GetSize().Y)
		{
			TestEqual(TEXT("The skirting is as long as the wall"), Box.GetSize().Y, static_cast<double>(Wall->Width), 0.1);
			TestEqual(TEXT("And as tall as asked"), Box.Max.Z, 7.0, 0.1);
			continue;
		}
		TestEqual(TEXT("A slat stands on the skirting"), Box.Min.Z, 7.0, 0.1);
		TestEqual(TEXT("And reaches the ceiling"), Box.Max.Z, static_cast<double>(Wall->Height), 0.1);
		TestEqual(TEXT("It is 5.6 cm wide"), Box.GetSize().Y, 5.6, 0.1);
		TestEqual(TEXT("It stands out 2.2 cm"), Box.GetSize().X, 2.2, 0.1);
		Places.Add(Box.GetCenter().Y);
	}
	Places.Sort();
	for (int32 Index = 1; Index < Places.Num(); ++Index)
	{
		TestEqual(TEXT("At even steps, also across the joint with the next panel"), Places[Index] - Places[Index - 1], static_cast<double>(Wall->Width) / Slats, 0.1);
	}

	// a charge in the middle, down to the floor: the wood goes with the wall it was on, on both faces
	const FVector Centre = Wall->FromWall(FVector2f(Wall->Width * 0.5f, 120.f), -Wall->Thickness * 0.5f - 4.f);
	TestEqual(TEXT("The charge reaches this wall"), ABFWall::BlastAround(Mission.World, Centre, 45.f, false), 1);
	Wall->BuildNow();
	const TArray<FBox> TornFront = BFWallTest::Lengths(Wall->Trims);
	const TArray<FBox> TornBack = BFWallTest::Lengths(Wall->TrimsBack);
	BFWallTest::Follow(*this, Wall, TornFront, 1.0, TEXT("After the charge, front"));
	BFWallTest::Follow(*this, Wall, TornBack, -1.0, TEXT("After the charge, back"));
	const auto Metres = [](const TArray<FBox>& Wood)
	{
		double Sum = 0.0;
		for (const FBox& Box : Wood)
		{
			Sum += FMath::Max(Box.GetSize().Y, Box.GetSize().Z) / 100.0;
		}
		return Sum;
	};
	TestTrue(FString::Printf(TEXT("Wood has gone with the wall (front %.1f m of %.1f, back %.1f of %.1f)"), Metres(TornFront), Metres(Front), Metres(TornBack), Metres(Back)),
		Metres(TornFront) < Metres(Front) - 5.0 && Metres(TornBack) < Metres(Back) - 0.8);
	TestTrue(TEXT("But not all of it"), Metres(TornFront) > 1.0 && Metres(TornBack) > 1.0);
	TestTrue(TEXT("The cornice over the opening is whole"), TornBack.ContainsByPredicate([Wall](const FBox& Box) { return Box.Min.Z > Wall->Height - 12.f && Box.GetSize().Y > Wall->Width - 0.1; }));

	Wall->Reset();
	Wall->BuildNow();
	TestEqual(TEXT("Whole again in the new round"), Wall->Trims->GetInstanceCount() * 100 + Wall->TrimsBack->GetInstanceCount(), (1 + Slats) * 100 + 3);

	// the steel lies on the wall: the wood of that side goes, the other stays
	Wall->Reinforce(Wall->GetActorLocation() + FVector(100.f, 0.f, 0.f));
	Wall->BuildNow();
	TestTrue(TEXT("Reinforced"), Wall->IsReinforced());
	TestEqual(TEXT("No wood under the steel"), Wall->Trims->GetInstanceCount(), 0);
	TestEqual(TEXT("The other side keeps its own"), Wall->TrimsBack->GetInstanceCount(), 3);

	// a wall as most are: on one side only the skirting, on the other the panelling of the next room
	const FTransform Beside(FRotator::ZeroRotator, FVector(0.f, 400.f, 5000.f));
	ABFWall* Plain = Mission.World->SpawnActorDeferred<ABFWall>(ABFWall::StaticClass(), Beside);
	if (TestNotNull(TEXT("Plain wall"), Plain))
	{
		Plain->TrimMesh = Moulding;
		Plain->TrimFront = Plain->TrimBack = FVector(7.f, 0.f, 0.f);
		Plain->bPanelledBack = true;
		Plain->FinishSpawning(Beside);
		Plain->BuildNow();
		TestEqual(TEXT("One length on the plain face"), Plain->Trims->GetInstanceCount(), 1);
		TestEqual(TEXT("The slats on the other"), Plain->TrimsBack->GetInstanceCount(), 1 + Slats);
		BFWallTest::Follow(*this, Plain, BFWallTest::Lengths(Plain->Trims), 1.0, TEXT("Skirting, front"));
		BFWallTest::Follow(*this, Plain, BFWallTest::Lengths(Plain->TrimsBack), -1.0, TEXT("Slats, back"));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBFWallReinforceTest, "Breachfall.World.WallReinforcement", BFMissionTest::Flags)
bool FBFWallReinforceTest::RunTest(const FString& Parameters)
{
	BFMissionTest::FScopedMission Mission;
	Mission.Run(0.2f); // the drones' minute: the defenders prepare
	const TArray<ABFCharacter*> Defenders = Mission.Operators(EBFSide::Defense);
	if (!TestTrue(TEXT("Defenders"), Defenders.Num() > 0))
	{
		return false;
	}
	ABFCharacter* Defender = Defenders[0];
	// a wall in front of the defenders, its front towards them
	ABFWall* Wall = Mission.World->SpawnActor<ABFWall>(FVector(Defender->GetActorLocation().X - 300.f, Defender->GetActorLocation().Y, 0.f), FRotator::ZeroRotator);
	if (!TestNotNull(TEXT("Wall"), Wall))
	{
		return false;
	}
	Mission.Run(0.1f);
	const int32 Pool = Mission.Match->GetReinforcements();
	TestTrue(FString::Printf(TEXT("The defence has reinforcements (%d)"), Pool), Pool > 0);
	TestTrue(TEXT("A defender can reinforce in the drones' minute"), Wall->CanInteract(Defender));
	TestEqual(TEXT("It takes a few seconds"), Wall->GetHoldSeconds(Defender), BFMatch::ReinforceSeconds);
	Wall->Interact(Defender);
	TestTrue(TEXT("Reinforced"), Wall->IsReinforced());
	TestEqual(TEXT("On the side of the defender"), Wall->GetSteelSide(), 1);
	TestEqual(TEXT("One reinforcement less"), Mission.Match->GetReinforcements(), Pool - 1);
	TestFalse(TEXT("Not twice"), Wall->CanInteract(Defender));
	Wall->BuildNow();
	Mission.Run(0.1f);
	TestTrue(TEXT("The steel is there"), Wall->GetLayerArea(ABFWall::SteelPlate) > Wall->Width * Wall->Height * 0.9f);

	const FVector Outside = Wall->FromWall(FVector2f(Wall->Width * 0.5f, 140.f), -200.f);
	const FVector Inside = Wall->FromWall(FVector2f(Wall->Width * 0.5f, 140.f), 200.f);
	// bullets from the other side tear the plasterboard and stop on the steel
	FHitResult Hit;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(BFWallTest), true);
	FVector Exit;
	if (TestTrue(TEXT("A bullet from outside meets the wall"), Mission.World->LineTraceSingleByChannel(Hit, Outside, Inside, BFCollision::Projectile, Params)))
	{
		TestFalse(TEXT("The steel stops it"), Wall->Shot(Hit, (Inside - Outside).GetSafeNormal(), Exit));
	}
	// from the side of the steel, not even a hole
	const int32 Holes = Wall->GetHoleCount();
	if (TestTrue(TEXT("A bullet from inside meets the steel"), Mission.World->LineTraceSingleByChannel(Hit, Inside, Outside, BFCollision::Projectile, Params)))
	{
		TestTrue(TEXT("It is the steel"), Wall->IsSteelAt(Hit.ImpactPoint));
		TestFalse(TEXT("It does not go through"), Wall->Shot(Hit, (Outside - Inside).GetSafeNormal(), Exit));
		TestEqual(TEXT("Nor leave a hole"), Wall->GetHoleCount(), Holes);
	}
	// a normal charge only tears the board on its own side
	const FVector Charge = Wall->FromWall(FVector2f(Wall->Width * 0.5f, 120.f), -Wall->Thickness * 0.5f - 4.f);
	ABFWall::BlastAround(Mission.World, Charge, 45.f, false);
	Wall->BuildNow();
	TestFalse(TEXT("A normal charge does not open a reinforced wall"), Wall->IsOpenAt(Wall->FromWall(FVector2f(Wall->Width * 0.5f, 120.f), 0.f)));
	TestEqual(TEXT("The board on the side of the steel is untouched"), Wall->GetLayerArea(ABFWall::FrontSkin) > Wall->GetLayerArea(ABFWall::BackSkin), true);
	// a hard breach cuts the steel too
	const float Steel = Wall->GetLayerArea(ABFWall::SteelPlate);
	ABFWall::BlastAround(Mission.World, Charge, 45.f, true);
	Wall->BuildNow();
	Mission.Run(0.1f);
	TestTrue(TEXT("A hard breach opens it"), Wall->IsOpenAt(Wall->FromWall(FVector2f(Wall->Width * 0.5f, 120.f), 0.f)));
	TestTrue(TEXT("Through the steel"), Wall->GetLayerArea(ABFWall::SteelPlate) < Steel - 90.f * 150.f);
	TestFalse(TEXT("Nothing stops a line through the opening"), BFWallTest::Blocks(Mission.World, Wall,
		Wall->FromWall(FVector2f(Wall->Width * 0.5f, 120.f), -60.f), Wall->FromWall(FVector2f(Wall->Width * 0.5f, 120.f), 60.f)));

	// the attackers cannot reinforce, nor can anybody once the pool is empty
	Mission.Mode->SetTimeLeft(0.05f);
	Mission.Run(0.3f);
	ABFWall* Other = Mission.World->SpawnActor<ABFWall>(FVector(Defender->GetActorLocation().X - 300.f, Defender->GetActorLocation().Y + 400.f, 0.f), FRotator::ZeroRotator);
	Mission.Run(0.1f);
	const TArray<ABFCharacter*> Attackers = Mission.Operators(EBFSide::Attack);
	if (TestTrue(TEXT("Attackers"), Attackers.Num() > 0) && TestNotNull(TEXT("Another wall"), Other))
	{
		TestFalse(TEXT("An attacker cannot reinforce"), Other->CanInteract(Attackers[0]));
		TestTrue(TEXT("A defender still can"), Other->CanInteract(Defender));
		Mission.Match->SetReinforcements(0);
		TestFalse(TEXT("Not without reinforcements left"), Other->CanInteract(Defender));
	}

	Wall->Reset();
	Wall->BuildNow();
	TestFalse(TEXT("A new round takes the steel away"), Wall->IsReinforced());
	TestEqual(TEXT("And mends the board"), Wall->GetHoleCount(), 0);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
