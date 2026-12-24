// Tests of the mission as it is in the villa: cameras, openings for the drones, starts, the rounds of the bots; and of
// the assets of drones, cameras and rifle. Run with tools/test.ps1.

#include "Testing/BFTestMission.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "AI/BFBotController.h"
#include "AI/BFNavGrid.h"
#include "Camera/CameraActor.h"
#include "Gadgets/BFGadgetLibrary.h"
#include "UObject/UnrealType.h"
#include "World/BFDefuser.h"

namespace BFMapTest
{
	const TCHAR* Villa = TEXT("/Game/Maps/L_TestRange");

	/** The four rooms of the villa, without the walls (the same as the plan of the screen of the choices). */
	const TMap<FName, FBox>& Rooms()
	{
		static const TMap<FName, FBox> All = {
			{ TEXT("SOGGIORNO"), FBox(FVector(22.f, -578.f, 0.f), FVector(620.f, 144.f, 305.f)) },
			{ TEXT("STUDIO"), FBox(FVector(632.f, -578.f, 0.f), FVector(978.f, 144.f, 305.f)) },
			{ TEXT("LAVANDERIA"), FBox(FVector(22.f, 156.f, 0.f), FVector(460.f, 578.f, 305.f)) },
			{ TEXT("CUCINA"), FBox(FVector(472.f, 156.f, 0.f), FVector(978.f, 578.f, 305.f)) } };
		return All;
	}

	FName RoomAt(const FVector& Place)
	{
		for (const TPair<FName, FBox>& Room : Rooms())
		{
			if (Room.Value.IsInsideXY(Place))
			{
				return Room.Key;
			}
		}
		return NAME_None;
	}

	bool IsInside(const FVector& Place)
	{
		return !RoomAt(Place).IsNone();
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBFMissionMapTest, "Breachfall.Content.MissionMap", BFMissionTest::Flags)
bool FBFMissionMapTest::RunTest(const FString& Parameters)
{
	BFMissionTest::FScopedMission Mission(true, BFMapTest::Villa);
	TMap<FName, int32> Starts;
	TMap<FString, int32> Places;
	const int32 Entries = ABFGameMode::GetEntries().Num();
	for (TActorIterator<APlayerStart> It(Mission.World); It; ++It)
	{
		Starts.FindOrAdd(It->PlayerStartTag)++;
		const FString Name = It->GetName();
		if (It->PlayerStartTag == TEXT("Defense"))
		{
			// each defender in the room of their bomb: the name says which
			const FName Room = BFMapTest::RoomAt(It->GetActorLocation());
			TestTrue(FString::Printf(TEXT("%s starts inside, in the room it names"), *Name), !Room.IsNone() && Name.Contains(TEXT("_") + Room.ToString()));
			Places.FindOrAdd(Room.ToString())++;
		}
		else if (It->PlayerStartTag == TEXT("Attack") || It->PlayerStartTag == TEXT("Drone"))
		{
			TestFalse(FString::Printf(TEXT("%s is outside"), *Name), BFMapTest::IsInside(It->GetActorLocation()));
			for (int32 Entry = 0; Entry < Entries; ++Entry)
			{
				Places.FindOrAdd(FString::Printf(TEXT("%s_E%d"), *It->PlayerStartTag.ToString(), Entry)) += Name.Contains(FString::Printf(TEXT("_E%d_"), Entry)) ? 1 : 0;
			}
		}
	}
	for (int32 Entry = 0; Entry < Entries; ++Entry)
	{
		TestEqual(FString::Printf(TEXT("Two attackers can start at way in %d"), Entry), Places.FindRef(FString::Printf(TEXT("Attack_E%d"), Entry)), 2);
		TestEqual(FString::Printf(TEXT("And their drones at way in %d"), Entry), Places.FindRef(FString::Printf(TEXT("Drone_E%d"), Entry)), 2);
	}
	for (const TPair<FName, FBox>& Room : BFMapTest::Rooms())
	{
		TestEqual(FString::Printf(TEXT("Two defenders can start in %s"), *Room.Key.ToString()), Places.FindRef(Room.Key.ToString()), 2);
	}
	TestEqual(TEXT("A start without a side, for the map opened on its own"), Starts.FindRef(NAME_None), 1);

	// the objective: a bomb in each room, and every site two rooms with a wall between them that can be broken
	TSet<FName> Armed;
	for (TActorIterator<ABFBomb> It(Mission.World); It; ++It)
	{
		TestEqual(FString::Printf(TEXT("The bomb of %s is in that room"), *It->Room.ToString()), BFMapTest::RoomAt(It->GetActorLocation()), It->Room);
		Armed.Add(It->Room);
	}
	TestEqual(TEXT("Four bombs, one per room"), Armed.Num(), 4);
	int32 Walls = 0;
	for (const TPair<FName, FName>& Site : ABFMatchState::GetSites())
	{
		int32 Between = 0;
		for (TActorIterator<ABFWall> It(Mission.World); It; ++It)
		{
			Between += (It->RoomFront == Site.Key && It->RoomBack == Site.Value) || (It->RoomFront == Site.Value && It->RoomBack == Site.Key) ? 1 : 0;
		}
		TestTrue(FString::Printf(TEXT("Walls to break or reinforce between %s and %s (%d)"), *Site.Key.ToString(), *Site.Value.ToString(), Between), Between > 0);
		Walls += Between;
	}
	for (TActorIterator<ABFWall> It(Mission.World); It; ++It)
	{
		if (It->IsFlat())
		{
			// a hatch or a soft ceiling: the room is under it, the sky over it
			TestTrue(FString::Printf(TEXT("%s is over %s"), *It->GetName(), *It->RoomBack.ToString()), It->GetActorForwardVector().Z > 0.9
				&& BFMapTest::RoomAt(It->GetMiddle() - FVector(0.f, 0.f, 120.f)) == It->RoomBack && It->RoomFront.IsNone());
			continue;
		}
		// both sides of a section are the rooms it says
		const FName Front = BFMapTest::RoomAt(It->GetActorTransform().TransformPosition(FVector(40.f, 0.f, 60.f)));
		const FName Back = BFMapTest::RoomAt(It->GetActorTransform().TransformPosition(FVector(-40.f, 0.f, 60.f)));
		TestTrue(FString::Printf(TEXT("%s stands between %s and %s"), *It->GetName(), *It->RoomBack.ToString(), *It->RoomFront.ToString()), Front == It->RoomFront && Back == It->RoomBack);
	}
	AddInfo(FString::Printf(TEXT("%d breakable wall sections between the rooms of the sites"), Walls));

	// cameras: each with its name, a free view, and a light that can be seen
	TSet<FString> Names;
	TSet<int32> Orders;
	int32 Indoors = 0;
	for (TActorIterator<ABFSecurityCamera> It(Mission.World); It; ++It)
	{
		Names.Add(It->DeviceName.ToString());
		Orders.Add(It->Order);
		const FTransform Eye = It->GetEyeTransform();
		Indoors += BFMapTest::IsInside(Eye.GetLocation()) ? 1 : 0;
		FHitResult Hit;
		FCollisionQueryParams Query;
		Query.AddIgnoredActor(*It);
		Mission.World->LineTraceSingleByChannel(Hit, Eye.GetLocation(), Eye.GetLocation() + Eye.GetUnitAxis(EAxis::X) * 4000.f, ECC_Visibility, Query);
		TestTrue(FString::Printf(TEXT("%s looks at something at least 3 m away (%.0f cm)"), *It->DeviceName.ToString(), Hit.Distance), Hit.bBlockingHit && Hit.Distance > 300.f);
		TestTrue(FString::Printf(TEXT("%s has its models"), *It->DeviceName.ToString()), It->Head->GetStaticMesh() && It->Mount->GetStaticMesh());
		TestFalse(FString::Printf(TEXT("%s has the light off while nobody looks"), *It->DeviceName.ToString()), It->IsLightOn());
	}
	TestEqual(TEXT("Eight cameras"), Names.Num(), 8);
	TestEqual(TEXT("In an order without doubles"), Orders.Num(), 8);
	TestEqual(TEXT("One in each room"), Indoors, 4);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBFBotsInVillaTest, "Breachfall.Mission.BotsKnowTheVilla", BFMissionTest::Flags)
bool FBFBotsInVillaTest::RunTest(const FString& Parameters)
{
	FMath::RandInit(7);
	BFMissionTest::FScopedMission Mission(false, BFMapTest::Villa);
	if (!TestNotNull(TEXT("Game mode"), Mission.Mode))
	{
		return false;
	}
	// the operators are blind: they walk their rounds and nobody is shot; the round's work is another test
	auto Blind = [&Mission]
	{
		for (TActorIterator<ABFBotController> It(Mission.World); It; ++It)
		{
			It->SightRange = 0.f;
			It->bPlaysObjective = false;
		}
	};
	Blind();

	// how close everybody gets to each point of their route
	TMap<const ABFRoute*, TArray<float>> Closest;
	for (TActorIterator<ABFRoute> It(Mission.World); It; ++It)
	{
		Closest.Add(*It).Init(UE_BIG_NUMBER, It->Points.Num());
	}
	TestEqual(TEXT("A round for each operator and each drone"), Closest.Num(), 6);
	auto Follow = [&]
	{
		for (TActorIterator<ABFBotController> It(Mission.World); It; ++It)
		{
			const APawn* Pawn = It->GetPawn();
			const ABFPlayerState* Who = It->GetPlayerState<ABFPlayerState>();
			if (Pawn && Who)
			{
				const int32 Number = ABFGameMode::GetOperators(Who->GetSide()).IndexOfByKey(Who->GetCallsign());
				const ABFRoute* Route = ABFRoute::Find(Mission.World, Who->GetSide(), Number, Pawn->IsA<ABFDrone>());
				if (TArray<float>* Distances = Closest.Find(Route))
				{
					for (int32 Index = 0; Index < Distances->Num(); ++Index)
					{
						(*Distances)[Index] = FMath::Min((*Distances)[Index], static_cast<float>(FVector::Dist2D(Pawn->GetActorLocation(), Route->Points[Index])));
					}
				}
			}
		}
	};
	auto CheckRoutes = [&](bool bDrones)
	{
		for (const TPair<const ABFRoute*, TArray<float>>& Item : Closest)
		{
			// a round that only the mission's clock can finish: what matters is the way in
			const int32 Points = bDrones ? Item.Key->LoopFrom + 1 : Item.Key->Points.Num();
			for (int32 Index = 0; Index < Points && Item.Key->bForDrone == bDrones; ++Index)
			{
				const FVector& Point = Item.Key->Points[Index];
				TestTrue(FString::Printf(TEXT("%s %s %d reaches point %d of its round (%.0f, %.0f): %.0f cm away"), *BFMatch::SideName(Item.Key->Side).ToString(),
					bDrones ? TEXT("drone") : TEXT("operator"), Item.Key->Number, Index, Point.X, Point.Y, Item.Value[Index]), Item.Value[Index] < 45.f);
				AddInfo(FString::Printf(TEXT("%s %d, point %d (%.0f, %.0f): %.0f cm"), *Item.Key->GetActorNameOrLabel(), Item.Key->Number, Index, Point.X, Point.Y, Item.Value[Index]));
			}
		}
	};

	int32 Marks = 0;
	TSet<const ABFDrone*> Entered;
	Mission.Run(59.5f, [&]
	{
		Follow();
		for (const ABFDrone* Drone : Mission.Drones())
		{
			if (BFMapTest::IsInside(Drone->GetActorLocation()) && Drone->GetActorLocation().Z > 20.f)
			{
				Entered.Add(Drone);
			}
		}
		Marks = FMath::Max(Marks, Mission.Match->GetMarks(EBFSide::Attack).Num());
	}, 0.05f);
	TestEqual(TEXT("Both drones have entered the house within the minute"), Entered.Num(), 2);
	TestTrue(TEXT("They have identified at least one defender"), Marks > 0);
	CheckRoutes(true);

	Mission.Run(100.f, [&]
	{
		Blind();
		Follow();
	}, 0.05f);
	TestEqual(TEXT("Everybody is still on their feet"), Mission.Operators(EBFSide::Attack).Num() + Mission.Operators(EBFSide::Defense).Num(), 4);
	for (const EBFSide Side : { EBFSide::Attack, EBFSide::Defense })
	{
		for (const ABFCharacter* Operator : Mission.Operators(Side))
		{
			const FVector Place = Operator->GetActorLocation();
			TestTrue(FString::Printf(TEXT("%s is in the house"), *Operator->GetCallsign().ToString()), BFMapTest::IsInside(Place));
			// the floor of the rooms is 15 cm above the garden
			TestEqual(FString::Printf(TEXT("%s stands on the floor"), *Operator->GetCallsign().ToString()),
				static_cast<float>(Place.Z) - Operator->GetSimpleCollisionHalfHeight(), 15.f, 4.f);
		}
	}
	CheckRoutes(false);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBFWalkingMapTest, "Breachfall.Mission.WalkingMapOfTheVilla", BFMissionTest::Flags)
bool FBFWalkingMapTest::RunTest(const FString& Parameters)
{
	BFMissionTest::FScopedMission Mission(true, BFMapTest::Villa);
	UBFNavGrid* Grid = UBFNavGrid::Get(Mission.World);
	if (!TestNotNull(TEXT("Walking map"), Grid))
	{
		return false;
	}
	Mission.Run(0.2f);
	// from the street to each room, and from each room to each other one
	const TArray<FVector> Places = { FVector(-720.f, -350.f, 101.f), FVector(1540.f, -230.f, 100.f), FVector(330.f, -300.f, 115.f),
		FVector(800.f, -300.f, 115.f), FVector(250.f, 380.f, 115.f), FVector(720.f, 380.f, 115.f) };
	TArray<FVector> Path;
	for (int32 From = 0; From < Places.Num(); ++From)
	{
		for (int32 To = 0; To < Places.Num(); ++To)
		{
			if (From == To)
			{
				continue;
			}
			const double Start = FPlatformTime::Seconds();
			const bool bFound = Grid->FindPath(Places[From], Places[To], Path);
			float Length = 0.f;
			FVector Last = Places[From];
			for (const FVector& Point : Path)
			{
				Length += static_cast<float>(FVector::Dist2D(Last, Point));
				Last = Point;
			}
			TestTrue(FString::Printf(TEXT("A way from %d to %d"), From, To), bFound && !Path.IsEmpty());
			if (bFound && !Path.IsEmpty())
			{
				TestTrue(FString::Printf(TEXT("It ends at %d (%.0f cm off)"), To, FVector::Dist2D(Path.Last(), Places[To])), FVector::Dist2D(Path.Last(), Places[To]) < 30.f);
				AddInfo(FString::Printf(TEXT("%d to %d: %d points, %.1f m, %.1f ms"), From, To, Path.Num(), Length / 100.f, (FPlatformTime::Seconds() - Start) * 1000.0));
			}
		}
	}
	for (const FVector& Place : Places)
	{
		AddInfo(FString::Printf(TEXT("(%.0f, %.0f): %s"), Place.X, Place.Y, *Grid->Describe(Place)));
	}
	AddInfo(FString::Printf(TEXT("doorway: %s"), *Grid->Describe(FVector(626.f, 40.f, 115.f))));
	// no way through a whole wall: from the living room to the study the way goes by the door
	TestTrue(TEXT("The middle of a wall is not a place to stand"), !Grid->IsFree(FVector(626.f, -300.f, 115.f)));
	TestTrue(TEXT("A doorway is"), Grid->IsFree(FVector(626.f, 40.f, 115.f)));
	Grid->FindPath(FVector(560.f, -300.f, 115.f), FVector(700.f, -300.f, 115.f), Path);
	TestTrue(TEXT("Around by the door"), Path.Num() >= 2);
	// a charge opens the wall: the way goes through it
	ABFWall* Wall = nullptr;
	for (TActorIterator<ABFWall> It(Mission.World); It && !Wall; ++It)
	{
		Wall = It->IsOpenAt(FVector(626.f, -300.f, 120.f)) || FMath::Abs(It->GetActorLocation().X - 626.f) > 10.f || FMath::Abs(It->GetActorLocation().Y + 300.f) > 80.f ? nullptr : *It;
	}
	if (TestNotNull(TEXT("The wall between the living room and the study"), Wall))
	{
		ABFWall::BlastAround(Mission.World, FVector(616.f, -300.f, 135.f), 45.f, false);
		Wall->BuildNow();
		Mission.Run(0.1f);
		TestTrue(TEXT("Through the opening a person fits"), Grid->IsFree(FVector(626.f, -300.f, 115.f)) || Grid->IsFree(FVector(626.f, -310.f, 115.f)) || Grid->IsFree(FVector(626.f, -290.f, 115.f)));
		Grid->FindPath(FVector(560.f, -300.f, 115.f), FVector(700.f, -300.f, 115.f), Path);
		TestTrue(FString::Printf(TEXT("Straight through it now (%d points)"), Path.Num()), Path.Num() == 1);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBFBotsPlayTheRoundTest, "Breachfall.Mission.BotsPlayTheRound", BFMissionTest::Flags)
bool FBFBotsPlayTheRoundTest::RunTest(const FString& Parameters)
{
	// each site in turn: other walls to reinforce, other ways in, other bombs
	const TArray<TPair<FName, FName>> Sites = ABFMatchState::GetSites();
	for (int32 Site = 0; Site < Sites.Num(); ++Site)
	{
		FMath::RandInit(11 + Site);
		BFMissionTest::FScopedMission Mission(false, BFMapTest::Villa, *FString::Printf(TEXT("Site=%d"), Site));
		if (!TestNotNull(TEXT("Game mode"), Mission.Mode) || !TestEqual(TEXT("The site asked for"), Mission.Match->GetSite(), Site))
		{
			continue;
		}
		const FString Name = Sites[Site].Key.ToString() + TEXT(" + ") + Sites[Site].Value.ToString();
		// blind, so that nobody is shot: what is looked at is the work of the round
		auto Blind = [&Mission]
		{
			for (TActorIterator<ABFBotController> It(Mission.World); It; ++It)
			{
				It->SightRange = 0.f;
				It->PlantAfter = 12.f;
			}
		};
		Blind();
		Mission.Run(0.2f, Blind);
		const int32 Pool = Mission.Match->GetReinforcements();

		// the drones' minute: the defence reinforces the walls between the site and the rest of the house
		Mission.Run(59.f, Blind);
		int32 Reinforced = 0;
		for (TActorIterator<ABFWall> It(Mission.World); It; ++It)
		{
			if (It->IsReinforced())
			{
				++Reinforced;
				const bool bFront = It->RoomFront == Sites[Site].Key || It->RoomFront == Sites[Site].Value;
				const bool bBack = It->RoomBack == Sites[Site].Key || It->RoomBack == Sites[Site].Value;
				TestTrue(FString::Printf(TEXT("%s: %s is a wall of the site"), *Name, *It->GetActorNameOrLabel()), bFront != bBack);
				TestEqual(FString::Printf(TEXT("%s: %s has its steel on the side of the site"), *Name, *It->GetActorNameOrLabel()), It->GetSteelSide(), bFront ? 1 : -1);
			}
		}
		TestTrue(FString::Printf(TEXT("%s: the defence has used its reinforcements (%d of %d)"), *Name, Reinforced, Pool), Reinforced >= FMath::Min(Pool, 3));
		TestEqual(FString::Printf(TEXT("%s: as many as the pool has lost"), *Name), Mission.Match->GetReinforcements(), Pool - Reinforced);

		// the action: the attacker with the defuser takes it to a bomb of the site
		float Waited = 0.f;
		while (Mission.Match->GetPhase() != EBFPhase::Planted && Mission.Match->GetPhase() != EBFPhase::RoundOver && Waited < 170.f)
		{
			Mission.Run(1.f, Blind);
			Waited += 1.f;
		}
		for (TActorIterator<ABFBotController> It(Mission.World); It && Mission.Match->GetPhase() != EBFPhase::Planted; ++It)
		{
			UE_LOG(LogBreachfall, Display, TEXT("LATE %s at %s: %s"), *GetNameSafe(It->GetPawn()), It->GetPawn() ? *It->GetPawn()->GetActorLocation().ToCompactString() : TEXT("-"), *It->Describe());
		}
		ABFDefuser* Defuser = Mission.Match->GetDefuser();
		if (!TestEqual(FString::Printf(TEXT("%s: the attack has put the defuser on a bomb (after %.0f s of action)"), *Name, Waited),
				static_cast<int32>(Mission.Match->GetPhase()), static_cast<int32>(EBFPhase::Planted))
			|| !TestNotNull(TEXT("Defuser"), Defuser) || !TestNotNull(TEXT("On a bomb"), Defuser->GetBomb()))
		{
			continue;
		}
		const FName Room = Defuser->GetBomb()->Room;
		TestTrue(FString::Printf(TEXT("%s: a bomb of the site (%s)"), *Name, *Room.ToString()), Room == Sites[Site].Key || Room == Sites[Site].Value);
		AddInfo(FString::Printf(TEXT("%s: %d walls reinforced, planted in %s after %.0f s of action"), *Name, Reinforced, *Room.ToString(), Waited));

		// the defence switches it off before its time
		Waited = 0.f;
		while (Mission.Match->GetPhase() == EBFPhase::Planted && Waited < BFMatch::FuseSeconds + 2.f)
		{
			Mission.Run(1.f, Blind);
			Waited += 1.f;
		}
		TestEqual(FString::Printf(TEXT("%s: the defence has switched it off (after %.0f s)"), *Name, Waited), static_cast<int32>(Defuser->GetState()),
			static_cast<int32>(EBFDefuserState::Stopped));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBFGadgetLibraryTest, "Breachfall.Content.GadgetLibrary", BFMissionTest::Flags)
bool FBFGadgetLibraryTest::RunTest(const FString& Parameters)
{
	const UBFGadgetLibrary* Library = UBFGadgetLibrary::Get();
	if (!TestNotNull(TEXT("/Game/Gadgets/DA_Gadgets (tools/level.ps1 -Script build_gadgets.py)"), Library))
	{
		return false;
	}
	// nothing is missing: a model, a sound or a material without its asset would be silent in the game
	for (TFieldIterator<FProperty> It(UBFGadgetLibrary::StaticClass(), EFieldIteratorFlags::ExcludeSuper); It; ++It)
	{
		if (const FObjectPropertyBase* Object = CastField<FObjectPropertyBase>(*It))
		{
			TestNotNull(*FString::Printf(TEXT("%s is set"), *It->GetName()), Object->GetObjectPropertyValue_InContainer(Library));
		}
		else if (const FArrayProperty* Array = CastField<FArrayProperty>(*It))
		{
			FScriptArrayHelper_InContainer Items(Array, Library);
			const FObjectPropertyBase* Inner = CastField<FObjectPropertyBase>(Array->Inner);
			TestTrue(FString::Printf(TEXT("%s has something"), *It->GetName()), Items.Num() > 0);
			for (int32 Index = 0; Inner && Index < Items.Num(); ++Index)
			{
				TestNotNull(*FString::Printf(TEXT("%s[%d] is set"), *It->GetName(), Index), Inner->GetObjectPropertyValue(Items.GetRawPtr(Index)));
			}
		}
	}
	TestEqual(TEXT("Walks in four directions"), Library->RifleWalk.Num(), 4);
	TestEqual(TEXT("Runs in four directions"), Library->RifleJog.Num(), 4);
	TestEqual(TEXT("Six ways to fall"), Library->Deaths.Num(), 6);
	TestEqual(TEXT("Holes in plaster, wood, metal and brick"), Library->BulletHoles.Num(), 4);

	// the parts whose material changes in the game have the names the code looks for
	TestTrue(TEXT("The drone has its light"), Library->DroneBody && Library->DroneBody->GetMaterialIndex(TEXT("Luce")) != INDEX_NONE);
	TestTrue(TEXT("The camera has its red light"), Library->CameraHead && Library->CameraHead->GetMaterialIndex(TEXT("Led")) != INDEX_NONE);
	TestTrue(TEXT("The camera has its lens"), Library->CameraHead && Library->CameraHead->GetMaterialIndex(TEXT("Vetro")) != INDEX_NONE);

	// the drone passes through the openings of the villa (30 x 26 cm)
	if (Library->DroneBody && Library->DroneWheel)
	{
		const FVector Size = Library->DroneBody->GetBoundingBox().GetSize();
		TestTrue(TEXT("The drone is lower than the openings"), Size.Z < 24.f);
		TestTrue(TEXT("The drone is narrower than the openings"), FMath::Max(Size.Y, 2.f * (7.4f + Library->DroneWheel->GetBoundingBox().Max.Y)) < 26.f);
	}
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
