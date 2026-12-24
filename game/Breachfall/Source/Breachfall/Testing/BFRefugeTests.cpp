// Tests of the first real map, the refuge: the plan and what stands in it agree, every room can be reached on foot from
// every way in, nobody starts inside a wall, the rounds come to an end on each of the five sites. Run with tools/test.ps1.

#include "Testing/BFTestMission.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "AI/BFBotController.h"
#include "AI/BFNavGrid.h"
#include "Engine/OverlapResult.h"

namespace BFRefugeTest
{
	const TCHAR* const OldRefuge = TEXT("/Game/Maps/L_RifugioVecchio");
	const TCHAR* Refuge = TEXT("/Game/Maps/L_Rifugio"); // the one the rounds are played in

	FString NameOf(const FBFMapRoom* Room)
	{
		return Room ? Room->Id.ToString() : FString(TEXT("OUTSIDE"));
	}

	FString LabelOf(const AActor* Actor)
	{
		const UStaticMeshComponent* Shape = Actor ? Actor->FindComponentByClass<UStaticMeshComponent>() : nullptr;
		return FString::Printf(TEXT("%s, %s at %s"), *GetNameSafe(Actor), *GetNameSafe(Shape ? Shape->GetStaticMesh() : nullptr), Shape ? *Shape->Bounds.GetBox().ToString() : TEXT("-"));
	}

	/** The solid thing a body standing there would be in, if any. */
	FString InTheWay(UWorld* World, const FVector& Where, float Radius, float Half, const AActor* But)
	{
		TArray<FOverlapResult> Hits;
		FCollisionQueryParams Query;
		Query.AddIgnoredActor(But);
		World->OverlapMultiByChannel(Hits, Where, FQuat::Identity, ECC_Pawn, FCollisionShape::MakeCapsule(Radius, Half), Query);
		for (const FOverlapResult& Hit : Hits)
		{
			if (Hit.bBlockingHit && Hit.GetActor() && !Hit.GetActor()->IsA<APawn>())
			{
				return LabelOf(Hit.GetActor());
			}
		}
		return FString();
	}
}

/** On both refuges: the same plan, other walls and other furniture. */
IMPLEMENT_COMPLEX_AUTOMATION_TEST(FBFRefugePlanTest, "Breachfall.Refuge.Plan", BFMissionTest::Flags)
void FBFRefugePlanTest::GetTests(TArray<FString>& OutBeautifiedNames, TArray<FString>& OutTestCommands) const
{
	OutBeautifiedNames.Add(TEXT("New"));
	OutTestCommands.Add(BFRefugeTest::Refuge);
	OutBeautifiedNames.Add(TEXT("Old"));
	OutTestCommands.Add(BFRefugeTest::OldRefuge);
}

bool FBFRefugePlanTest::RunTest(const FString& Parameters)
{
	BFMissionTest::FScopedMission Mission(true, *Parameters);
	const ABFMapInfo* Map = ABFMapInfo::Current();
	if (!TestNotNull(TEXT("The map tells about itself"), Map))
	{
		return false;
	}
	TestEqual(TEXT("Three storeys"), Map->Floors.Num(), 3);
	TestEqual(TEXT("Five sites"), Map->Sites.Num(), 5);
	TestEqual(TEXT("Four ways in"), Map->Entries.Num(), 4);

	// starts: outside for who attacks, in the room they name for who defends, never inside something
	TMap<FString, int32> Places;
	for (TActorIterator<APlayerStart> It(Mission.World); It; ++It)
	{
		const FString Name = It->GetName();
		const FVector Where = It->GetActorLocation();
		const FBFMapRoom* Room = Map->RoomAt(Where);
		if (It->PlayerStartTag == TEXT("Defense"))
		{
			TestTrue(FString::Printf(TEXT("%s is in the room it names (%s)"), *Name, *BFRefugeTest::NameOf(Room)), Room && Name.Contains(TEXT("_") + Room->Id.ToString() + TEXT("_")));
			Places.FindOrAdd(BFRefugeTest::NameOf(Room))++;
		}
		else if (!It->PlayerStartTag.IsNone())
		{
			TestTrue(FString::Printf(TEXT("%s is outside (%s)"), *Name, *BFRefugeTest::NameOf(Room)), !Room && Map->IsOutOfHouse(Where));
			for (int32 Entry = 0; Entry < Map->Entries.Num(); ++Entry)
			{
				Places.FindOrAdd(FString::Printf(TEXT("%s%d"), *It->PlayerStartTag.ToString(), Entry)) += Name.Contains(FString::Printf(TEXT("_E%d_"), Entry)) ? 1 : 0;
			}
		}
		const bool bDrone = It->PlayerStartTag == TEXT("Drone");
		const FString Thing = BFRefugeTest::InTheWay(Mission.World, Where, bDrone ? 12.f : 34.f, bDrone ? 12.f : 88.f, *It);
		TestTrue(FString::Printf(TEXT("%s at %s is free (%s)"), *Name, *Where.ToCompactString(), *Thing), Thing.IsEmpty());
		FHitResult Ground;
		TestTrue(FString::Printf(TEXT("%s has the ground under it"), *Name), Mission.World->LineTraceSingleByChannel(Ground, Where, Where - FVector(0.f, 0.f, 170.f), ECC_Pawn));
	}
	for (int32 Entry = 0; Entry < Map->Entries.Num(); ++Entry)
	{
		TestEqual(FString::Printf(TEXT("Five attackers fit at way in %d"), Entry), Places.FindRef(FString::Printf(TEXT("Attack%d"), Entry)), 5);
		TestEqual(FString::Printf(TEXT("And their drones at way in %d"), Entry), Places.FindRef(FString::Printf(TEXT("Drone%d"), Entry)), 5);
	}
	for (const FBFMapRoom& Room : Map->Rooms)
	{
		if (Room.bObjective)
		{
			TestTrue(FString::Printf(TEXT("At least three defenders start in %s (%d)"), *Room.Id.ToString(), Places.FindRef(Room.Id.ToString())), Places.FindRef(Room.Id.ToString()) >= 3);
		}
	}

	// bombs and sites
	TSet<FName> Armed;
	for (TActorIterator<ABFBomb> It(Mission.World); It; ++It)
	{
		TestEqual(FString::Printf(TEXT("The bomb of %s is in that room"), *It->Room.ToString()), BFRefugeTest::NameOf(Map->RoomAt(It->GetActorLocation() + FVector(0.f, 0.f, 40.f))), It->Room.ToString());
		Armed.Add(It->Room);
	}
	for (const FBFMapSite& Site : Map->Sites)
	{
		TestTrue(FString::Printf(TEXT("%s and %s have their bombs"), *Site.A.ToString(), *Site.B.ToString()), Armed.Contains(Site.A) && Armed.Contains(Site.B));
	}

	// walls and hatches: the rooms they say, on both sides
	int32 Walls = 0;
	int32 Flat = 0;
	int32 Openings = 0;
	TMap<FName, int32> Around;
	for (TActorIterator<ABFWall> It(Mission.World); It; ++It)
	{
		const FTransform Frame = It->GetActorTransform();
		Around.FindOrAdd(It->RoomFront)++;
		Around.FindOrAdd(It->RoomBack)++;
		if (It->IsBarricade())
		{
			++Openings;
			continue;
		}
		if (It->IsFlat())
		{
			++Flat;
			const FBFMapRoom* Over = Map->RoomAt(It->GetMiddle() + FVector(0.f, 0.f, 60.f));
			const FBFMapRoom* Under = Map->RoomAt(It->GetMiddle() - FVector(0.f, 0.f, 120.f));
			TestTrue(FString::Printf(TEXT("%s is between %s and %s, as it says (%s, %s)"), *BFRefugeTest::LabelOf(*It), *BFRefugeTest::NameOf(Under), *BFRefugeTest::NameOf(Over), *It->RoomBack.ToString(), *It->RoomFront.ToString()),
				Under && Under->Id == It->RoomBack && (It->RoomFront.IsNone() ? !Over : Over && Over->Id == It->RoomFront));
			continue;
		}
		++Walls;
		const FBFMapRoom* Front = Map->RoomAt(Frame.TransformPosition(FVector(40.f, 0.f, 60.f)));
		const FBFMapRoom* Back = Map->RoomAt(Frame.TransformPosition(FVector(-40.f, 0.f, 60.f)));
		TestTrue(FString::Printf(TEXT("%s stands between %s and %s (%s, %s)"), *BFRefugeTest::LabelOf(*It), *BFRefugeTest::NameOf(Back), *BFRefugeTest::NameOf(Front), *It->RoomBack.ToString(), *It->RoomFront.ToString()),
			(Front ? Front->Id : FName()) == It->RoomFront && (Back ? Back->Id : FName()) == It->RoomBack && (Front || Back));
	}
	AddInfo(FString::Printf(TEXT("%d sections of wall, %d hatches and soft floors, %d barricades"), Walls, Flat, Openings));
	for (const FBFMapSite& Site : Map->Sites)
	{
		TestTrue(FString::Printf(TEXT("There is something to break or reinforce around %s and %s"), *Site.A.ToString(), *Site.B.ToString()), Around.FindRef(Site.A) > 3 && Around.FindRef(Site.B) > 3);
	}

	// cameras
	TSet<int32> Orders;
	for (TActorIterator<ABFSecurityCamera> It(Mission.World); It; ++It)
	{
		Orders.Add(It->Order);
		const FTransform Eye = It->GetEyeTransform();
		FHitResult Hit;
		FCollisionQueryParams Query;
		Query.AddIgnoredActor(*It);
		Mission.World->LineTraceSingleByChannel(Hit, Eye.GetLocation(), Eye.GetLocation() + Eye.GetUnitAxis(EAxis::X) * 6000.f, ECC_Visibility, Query);
		TestTrue(FString::Printf(TEXT("%s looks at something at least 3 m away (%.0f cm, %s)"), *It->DeviceName.ToString(), Hit.Distance, *GetNameSafe(Hit.GetActor())), !Hit.bBlockingHit || Hit.Distance > 300.f);
	}
	TestEqual(TEXT("Eight cameras, in an order without doubles"), Orders.Num(), 8);

	// a drone fits through each of its openings
	for (const FBFMapHole& Hole : Map->Holes)
	{
		FHitResult Hit;
		const FVector Up(0.f, 0.f, 3.f); // the openings are told 10 cm over the floor
		const bool bStopped = Mission.World->SweepSingleByChannel(Hit, Hole.Outside + Up, Hole.Inside + Up, FQuat::Identity, ECC_Pawn, FCollisionShape::MakeSphere(10.f));
		TestFalse(FString::Printf(TEXT("The opening for the drones at %s is free (%s)"), *Hole.Outside.ToCompactString(), *BFRefugeTest::LabelOf(Hit.GetActor())), bStopped);
	}
	return true;
}

/** On both refuges: the same plan, other walls and other furniture. */
IMPLEMENT_COMPLEX_AUTOMATION_TEST(FBFRefugeWaysTest, "Breachfall.Refuge.EveryRoomOnFoot", BFMissionTest::Flags)
void FBFRefugeWaysTest::GetTests(TArray<FString>& OutBeautifiedNames, TArray<FString>& OutTestCommands) const
{
	OutBeautifiedNames.Add(TEXT("New"));
	OutTestCommands.Add(BFRefugeTest::Refuge);
	OutBeautifiedNames.Add(TEXT("Old"));
	OutTestCommands.Add(BFRefugeTest::OldRefuge);
}

bool FBFRefugeWaysTest::RunTest(const FString& Parameters)
{
	BFMissionTest::FScopedMission Mission(true, *Parameters);
	const ABFMapInfo* Map = ABFMapInfo::Current();
	UBFNavGrid* Grid = UBFNavGrid::Get(Mission.World);
	if (!TestNotNull(TEXT("The map tells about itself"), Map) || !TestNotNull(TEXT("Walking map"), Grid))
	{
		return false;
	}
	Mission.Run(0.2f);
	const double Began = FPlatformTime::Seconds();
	int32 Turns = 0;
	while (!Grid->Warm(20.f) && ++Turns < 2000)
	{
	}
	AddInfo(FString::Printf(TEXT("The walking map is ready after %.1f s of work"), FPlatformTime::Seconds() - Began));
	TArray<FVector> Starts;
	for (int32 Entry = 0; Entry < Map->Entries.Num(); ++Entry)
	{
		for (TActorIterator<APlayerStart> It(Mission.World); It; ++It)
		{
			if (It->GetName().Contains(FString::Printf(TEXT("Start_Attack_E%d_2"), Entry)))
			{
				Starts.Add(It->GetActorLocation());
			}
		}
	}
	TestEqual(TEXT("A start for each way in"), Starts.Num(), Map->Entries.Num());
	double Slowest = 0.0;
	double Total = 0.0;
	int32 Asked = 0;
	for (const FBFMapRoom& Room : Map->Rooms)
	{
		FVector Goal = Map->MiddleOf(Room);
		const FString Id = Room.Id.ToString();
		if (Id.StartsWith(TEXT("SCALE")))
		{
			Goal.X = 1210.0; // the landing: the middle is the well between the flights
		}
		else if (Id.StartsWith(TEXT("TORRE")))
		{
			Goal += FVector(95.0, 95.0, 0.0); // in front of the door, where the winding stairs are flat
		}
		FString Lengths;
		for (int32 Entry = 0; Entry < Starts.Num(); ++Entry)
		{
			TArray<FVector> Path;
			const double Before = FPlatformTime::Seconds();
			const bool bFound = Grid->FindPath(Starts[Entry], Goal, Path);
			const double Took = 1000.0 * (FPlatformTime::Seconds() - Before);
			Slowest = FMath::Max(Slowest, Took);
			Total += Took;
			++Asked;
			const FBFMapRoom* End = Path.Num() > 0 ? Map->RoomAt(Path.Last() + FVector(0.f, 0.f, 60.f)) : nullptr;
			TestTrue(FString::Printf(TEXT("%s can be reached from %s (the way ends in %s)"), *Room.Id.ToString(), *Map->Entries[Entry].Label.ToString(), *BFRefugeTest::NameOf(End)), bFound && End == &Room);
			if (Entry == 0 && End != &Room)
			{
				AddInfo(FString::Printf(TEXT("%s, %s: %s"), *Id, *Goal.ToCompactString(), *Grid->Describe(Goal)));
			}
			double Length = 0.0;
			for (int32 Index = 0; Index < Path.Num(); ++Index)
			{
				Length += FVector::Dist(Path[Index], Index ? Path[Index - 1] : Starts[Entry]);
			}
			Lengths += FString::Printf(TEXT(" %.0f m"), Length / 100.0);
		}
		UE_LOG(LogBreachfall, Display, TEXT("REFUGE %s, storey %d: %s"), *Room.Id.ToString(), Room.Floor, *Lengths);
	}
	AddInfo(FString::Printf(TEXT("Ways looked for: %d, %.1f ms on average, the slowest %.1f ms"), Asked, Total / FMath::Max(Asked, 1), Slowest));
	TestTrue(FString::Printf(TEXT("A way is found without a hitch (%.1f ms at most)"), Slowest), Slowest < 60.0);
	return true;
}

namespace BFRefugeTest
{
	/** Five against five without help, on one site: true when the attack wins. */
	bool Play(FAutomationTestBase& Test, int32 Site, int32 Seed, const TCHAR* Goal, TArray<float>& Lengths, TArray<float>& Firsts)
	{
		FMath::RandInit(Seed);
		BFMissionTest::FScopedMission Mission(false, Refuge, *FString::Printf(TEXT("Team=5?Skill=0.45?Goal=%s?Site=%d"), Goal, Site));
		const ABFMapInfo* Map = ABFMapInfo::Current();
		Mission.Mode->SetTimeLeft(20.f);
		Mission.Run(20.2f);
		float First = -1.f;
		TMap<FName, FString> Tracks;
		float Clock = 0.f;
		while (Mission.Match->GetPhase() != EBFPhase::RoundOver && Mission.Match->GetPhase() != EBFPhase::Ended && Clock < 300.f)
		{
			Mission.Run(0.5f);
			Clock += 0.5f;
			for (TActorIterator<ABFCharacter> It(Mission.World); It && First < 0.f; ++It)
			{
				First = It->IsDown() ? Clock : First;
			}
			// where each attacker has been, every ten seconds: a bot that stays somewhere shows at once
			for (TActorIterator<ABFCharacter> It(Mission.World); It && FMath::Fmod(Clock, 10.f) < 0.25f; ++It)
			{
				const ABFBotController* Mind = Cast<ABFBotController>(It->GetController());
				if (Mind && !It->IsDown() && It->GetSide() == EBFSide::Attack)
				{
					Tracks.FindOrAdd(It->GetCallsign()) += FString::Printf(TEXT(" %.0f:%.0f,%.0f,%.0f>%.0f,%.0f,%.0f"), Clock, It->GetActorLocation().X, It->GetActorLocation().Y, It->GetActorLocation().Z,
						Mind->GetPathGoal().X, Mind->GetPathGoal().Y, Mind->GetPathGoal().Z);
				}
			}
		}
		int32 Out[2] = { 0, 0 };
		for (TActorIterator<ABFCharacter> It(Mission.World); It; ++It)
		{
			Out[It->GetSide() == EBFSide::Attack ? 0 : 1] += It->IsDown() ? 1 : 0;
		}
		const bool bAttack = Mission.Match->GetScore(Mission.Match->GetAttackTeam()) > 0;
		Lengths.Add(Clock);
		Firsts.Add(First);
		UE_LOG(LogBreachfall, Display, TEXT("REFUGE %s, site %d (%s): %s wins in %.0f s, first down at %.0f s, down %d attackers and %d defenders"), Goal, Site,
			Map && Map->Sites.IsValidIndex(Site) ? *Map->Sites[Site].A.ToString() : TEXT("-"), bAttack ? TEXT("attack") : TEXT("defence"), Clock, First, Out[0], Out[1]);
		for (TActorIterator<ABFCharacter> It(Mission.World); It && Clock > 150.f && Map; ++It)
		{
			const ABFBotController* Mind = Cast<ABFBotController>(It->GetController());
			if (Mind && !It->IsDown())
			{
				UE_LOG(LogBreachfall, Display, TEXT("REFUGE   left: %s (%s) in %s at %s, speed %.0f, job %s, %s, enemy %s"), *It->GetCallsign().ToString(), *BFMatch::SideName(It->GetSide()).ToString(),
					*NameOf(Map->RoomAt(It->GetActorLocation())), *It->GetActorLocation().ToCompactString(), It->GetVelocity().Size(), *GetNameSafe(Mind->GetJob()), *Mind->Describe(), *GetNameSafe(Mind->GetEnemy()));
				UBFNavGrid* Grid = UBFNavGrid::Get(Mission.World);
				TArray<FVector> Way;
				if (It->GetSide() == EBFSide::Attack && Grid)
				{
					UE_LOG(LogBreachfall, Display, TEXT("REFUGE     track%s"), *Tracks.FindRef(It->GetCallsign()));
					const FVector Here = It->GetActorLocation();
					const bool bFound = Grid->FindPath(Here, Mind->GetPathGoal(), Way);
					const FVector Next = Way.Num() > 0 ? Way[0] + FVector(0.0, 0.0, 90.0) : Mind->GetPathGoal();
					FHitResult Hit;
					FCollisionQueryParams Params;
					Params.AddIgnoredActor(*It);
					Mission.World->SweepSingleByChannel(Hit, Here, Here + (Next - Here).GetSafeNormal2D() * 60.0, FQuat::Identity, ECC_Pawn, FCollisionShape::MakeCapsule(It->GetSimpleCollisionRadius(), It->GetSimpleCollisionHalfHeight() - 1.f), Params);
					UE_LOG(LogBreachfall, Display, TEXT("REFUGE     way %d with %d points, next %s, in front %s at %s (inside %d); here: %s; there: %s"), bFound, Way.Num(), *Next.ToCompactString(),
						*LabelOf(Hit.GetActor()), *Hit.ImpactPoint.ToCompactString(), Hit.bStartPenetrating, *Grid->Describe(Here), *Grid->Describe(Mind->GetPathGoal()));
				}
			}
		}
		Test.TestTrue(FString::Printf(TEXT("%s on site %d comes to an end (%.0f s)"), Goal, Site, Clock), Clock < 290.f);
		return bAttack;
	}

	float Middle(TArray<float> Values)
	{
		Values.Sort();
		return Values.Num() > 0 ? Values[Values.Num() / 2] : 0.f;
	}
}

/**
 * A site each, so that they can be asked for one by one: "Breachfall.Refuge.Rounds.Site2". The balance is judged once all five are played.
 * The same seed gives nearly the same round: tools\test.ps1 -Extra '-BFSeed=1000' plays others, '-BFOldRefuge' plays them in the old one.
 */
IMPLEMENT_COMPLEX_AUTOMATION_TEST(FBFRefugeRoundsTest, "Breachfall.Refuge.Rounds", BFMissionTest::Flags)
void FBFRefugeRoundsTest::GetTests(TArray<FString>& OutBeautifiedNames, TArray<FString>& OutTestCommands) const
{
	for (int32 Site = 0; Site < 5; ++Site)
	{
		OutBeautifiedNames.Add(FString::Printf(TEXT("Site%d"), Site));
		OutTestCommands.Add(FString::FromInt(Site));
	}
}

bool FBFRefugeRoundsTest::RunTest(const FString& Parameters)
{
	static TMap<int32, int32> Won;
	static TArray<float> AllLengths;
	static TArray<float> AllFirsts;
	constexpr int32 Rounds = 3;
	const int32 Site = FCString::Atoi(*Parameters);
	TArray<float> Lengths;
	TArray<float> Firsts;
	int32 Attack = 0;
	int32 FirstSeed = 500;
	FParse::Value(FCommandLine::Get(), TEXT("BFSeed="), FirstSeed);
	TGuardValue<const TCHAR*> There(BFRefugeTest::Refuge, FParse::Param(FCommandLine::Get(), TEXT("BFOldRefuge")) ? BFRefugeTest::OldRefuge : BFRefugeTest::Refuge);
	for (int32 Round = 0; Round < Rounds; ++Round)
	{
		Attack += BFRefugeTest::Play(*this, Site, FirstSeed + Site + 5 * Round, TEXT("Bomb"), Lengths, Firsts) ? 1 : 0;
	}
	UE_LOG(LogBreachfall, Display, TEXT("REFUGE site %d: attack wins %d of %d, usual length %.0f s, first down at %.0f s"), Site, Attack, Rounds, BFRefugeTest::Middle(Lengths), BFRefugeTest::Middle(Firsts));
	TestTrue(TEXT("Nobody falls before having had the time to come in"), BFRefugeTest::Middle(Firsts) > 8.f);
	Won.Add(Site, Attack);
	AllLengths.Append(Lengths);
	AllFirsts.Append(Firsts);
	if (Won.Num() == 5)
	{
		int32 Total = 0;
		for (const TPair<int32, int32>& One : Won)
		{
			Total += One.Value;
		}
		const float Length = BFRefugeTest::Middle(AllLengths);
		UE_LOG(LogBreachfall, Display, TEXT("REFUGE rounds: attack wins %d of 15, usual length %.0f s, first down at %.0f s"), Total, Length, BFRefugeTest::Middle(AllFirsts));
		TestTrue(FString::Printf(TEXT("Both sides can win (%d of 15 to the attack)"), Total), Total >= 4 && Total <= 11);
		TestTrue(FString::Printf(TEXT("Neither a massacre at once nor a wait (%.0f s)"), Length), Length > 45.f && Length < 200.f);
		Won.Reset();
		AllLengths.Reset();
		AllFirsts.Reset();
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBFRefugeGoalsTest, "Breachfall.Refuge.AreaAndHostage", BFMissionTest::Flags)
bool FBFRefugeGoalsTest::RunTest(const FString& Parameters)
{
	TArray<float> Lengths;
	TArray<float> Firsts;
	int32 Attack = 0;
	for (int32 Round = 0; Round < 6; ++Round)
	{
		Attack += BFRefugeTest::Play(*this, Round, 700 + Round, Round % 2 ? TEXT("Hostage") : TEXT("Area"), Lengths, Firsts) ? 1 : 0;
	}
	UE_LOG(LogBreachfall, Display, TEXT("REFUGE area and hostage: attack wins %d of 6, usual length %.0f s"), Attack, BFRefugeTest::Middle(Lengths));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBFOldRefugeRoundsTest, "Breachfall.Refuge.OldRounds", BFMissionTest::Flags)
bool FBFOldRefugeRoundsTest::RunTest(const FString& Parameters)
{
	TGuardValue<const TCHAR*> There(BFRefugeTest::Refuge, BFRefugeTest::OldRefuge);
	TArray<float> Lengths;
	TArray<float> Firsts;
	int32 Attack = 0;
	for (int32 Site = 0; Site < 5; ++Site)
	{
		Attack += BFRefugeTest::Play(*this, Site, 900 + Site, TEXT("Bomb"), Lengths, Firsts) ? 1 : 0;
	}
	UE_LOG(LogBreachfall, Display, TEXT("OLD REFUGE: attack wins %d of 5, usual length %.0f s, first down at %.0f s"), Attack, BFRefugeTest::Middle(Lengths), BFRefugeTest::Middle(Firsts));
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
