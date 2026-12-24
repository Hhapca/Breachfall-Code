// The map of a house with more than one storey: ways by the stairs, rooms one above the other, hatches between them.

#include "Testing/BFTestMission.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "AI/BFBotController.h"
#include "AI/BFNavGrid.h"

namespace BFStoreyTest
{
	/** A room 10 m wide with another one on top, a ramp for stairs and, in the floor between them, a hatch. */
	struct FHouse
	{
		ABFWall* Hatch = nullptr;

		explicit FHouse(BFMissionTest::FScopedMission& Mission)
		{
			// the upper floor (its top at 340), with a gap for the stairs (x 100..700, y 400..600) and one for the hatch (x -400..-290, y -55..55);
			// in three layers as in the refuge, the boards, the slab and the ceiling: only the first is a floor
			const auto Slab = [&Mission](double X0, double X1, double Y0, double Y1)
			{
				double High = 340.0;
				for (const double Thick : { 2.0, 26.0, 2.0 })
				{
					Mission.Box(FVector(0.5 * (X0 + X1), 0.5 * (Y0 + Y1), High - 0.5 * Thick), FVector(X1 - X0, Y1 - Y0, Thick));
					High -= Thick;
				}
			};
			Slab(-800, 800, -600, -55);
			Slab(-800, 800, 55, 400);
			Slab(-800, -400, -55, 55);
			Slab(-290, 800, -55, 55);
			Slab(-800, 100, 400, 600);
			Slab(700, 800, 400, 600);
			// the stairs: from (100, 500) on the ground to (700, 500) above
			AStaticMeshActor* Ramp = Mission.Box(FVector(400.0, 500.0, 170.0), FVector(FMath::Sqrt(600.0 * 600.0 + 340.0 * 340.0), 180.0, 10.0));
			Ramp->SetActorRotation(FRotator(FMath::RadiansToDegrees(FMath::Atan2(340.0, 600.0)), 0.0, 0.0));
			Hatch = Mission.World->SpawnActorDeferred<ABFWall>(ABFWall::StaticClass(), FTransform(FRotator(90.f, 0.f, 0.f), FVector(-290.0, 0.0, 325.0)));
			Hatch->Kind = EBFPanel::Hatch;
			Hatch->Width = 110.f;
			Hatch->Height = 110.f;
			Hatch->Thickness = 30.f;
			Hatch->SkinThickness = 3.f;
			Hatch->RoomFront = TEXT("SOPRA");
			Hatch->RoomBack = TEXT("SOTTO");
			Hatch->FinishSpawning(Hatch->GetActorTransform());
		}
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBFTwoStoreysTest, "Breachfall.Storeys.WaysByTheStairs", BFMissionTest::Flags)
bool FBFTwoStoreysTest::RunTest(const FString& Parameters)
{
	BFMissionTest::FScopedMission Mission(true);
	const BFStoreyTest::FHouse House(Mission);
	Mission.Run(0.2f);
	UBFNavGrid* Grid = UBFNavGrid::Get(Mission.World);
	if (!TestNotNull(TEXT("Walking map"), Grid))
	{
		return false;
	}
	const FVector Below(-300.f, -300.f, 88.f);
	const FVector Above(-300.f, -300.f, 428.f);
	TestTrue(TEXT("A place below"), Grid->IsFree(Below));
	TestTrue(TEXT("And one above it"), Grid->IsFree(Above));
	const FString Floors = Grid->Describe(Above);
	TestTrue(TEXT("The layers inside the slab are not floors: ") + Floors, Floors.Contains(TEXT("floors: 340")) && !Floors.Contains(TEXT(" 312 ")) && !Floors.Contains(TEXT(" 312;")));
	TArray<FVector> Path;
	TestTrue(TEXT("A way up"), Grid->FindPath(Below, Above, Path));
	double Length = 0.0;
	FVector Last = Below;
	for (const FVector& Point : Path)
	{
		Length += FVector::Dist2D(Last, Point);
		Last = Point;
	}
	TestTrue(FString::Printf(TEXT("By the stairs, not through the floor (%.0f cm)"), Length), Length > 1200.0);
	TestTrue(FString::Printf(TEXT("It ends on the upper floor (%.0f)"), Path.IsEmpty() ? 0.0 : Path.Last().Z), !Path.IsEmpty() && FMath::Abs(Path.Last().Z - 340.0) < 5.0);
	TestTrue(TEXT("And a way down"), Grid->FindPath(Above, Below, Path) && !Path.IsEmpty() && FMath::Abs(Path.Last().Z) < 5.0);
	// the middle of the ramp belongs to it, not to what is above or below
	TestTrue(TEXT("Halfway up the stairs"), Grid->FindPath(FVector(400.f, 500.f, 170.f + 88.f), Above, Path) && !Path.IsEmpty());

	while (!Grid->Warm(50.f))
	{
	}
	TestEqual(TEXT("The whole map known after the preparation"), Grid->GetKnownCount(), Grid->GetColumnCount());
	AddInfo(FString::Printf(TEXT("%d columns, %d places"), Grid->GetColumnCount(), Grid->GetPlaceCount()));

	// the hatch gone: a hole in the upper floor, and the room below as before
	TestTrue(TEXT("On the hatch one can stand"), Grid->IsFree(FVector(-345.f, 0.f, 428.f)));
	House.Hatch->BreakDown(-FVector::UpVector);
	House.Hatch->BuildNow();
	Mission.Run(0.1f);
	TestFalse(TEXT("Not on the hole"), Grid->IsFree(FVector(-345.f, 0.f, 428.f)));
	TestTrue(TEXT("Under it yes"), Grid->IsFree(FVector(-345.f, 0.f, 88.f)));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBFBotUsesStairsTest, "Breachfall.Storeys.BotsClimbAndDrop", BFMissionTest::Flags)
bool FBFBotUsesStairsTest::RunTest(const FString& Parameters)
{
	FMath::RandInit(5);
	BFMissionTest::FScopedMission Mission(false);
	const BFStoreyTest::FHouse House(Mission);
	Mission.Run(0.2f);
	Mission.Mode->SetTimeLeft(0.1f); // the drones' minute over
	Mission.Run(0.5f);
	// one attacker alone: up by the stairs, down through the hatch
	ABFBotController* Bot = nullptr;
	for (TActorIterator<ABFBotController> It(Mission.World); It; ++It)
	{
		It->SightRange = 0.f;
		const ABFCharacter* Body = Cast<ABFCharacter>(It->GetPawn());
		if (Body && Body->GetSide() == EBFSide::Attack && !Bot)
		{
			Bot = *It;
		}
	}
	ABFCharacter* Operator = Bot ? Cast<ABFCharacter>(Bot->GetPawn()) : nullptr;
	if (!TestNotNull(TEXT("An attacker"), Operator))
	{
		return false;
	}
	Operator->TeleportTo(FVector(-300.f, -300.f, 95.f), FRotator::ZeroRotator, false, true);
	Bot->TakeRopeWay(House.Hatch);
	float Highest = 0.f;
	float Time = 0.f;
	for (; Time < 40.f && !(House.Hatch->IsGone() && Highest > 380.f && Operator->GetActorLocation().Z < 150.f); Time += 0.5f)
	{
		Mission.Run(0.5f);
		Highest = FMath::Max(Highest, static_cast<float>(Operator->GetActorLocation().Z));
	}
	TestTrue(FString::Printf(TEXT("Up to the room above (%.0f)"), Highest), Highest > 400.f);
	TestTrue(TEXT("The hatch gave way"), House.Hatch->IsGone());
	TestTrue(FString::Printf(TEXT("And down through it (%.0f, in %.1f s)"), Operator->GetActorLocation().Z, Time), Operator->GetActorLocation().Z < 150.f);
	return true;
}

#endif
