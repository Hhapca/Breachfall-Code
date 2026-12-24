// The comrades: places pointed out, the phrases of the wheel, the replay of how one went down, watching the others.

#include "Testing/BFTestMission.h"
#include "AI/BFBotController.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Characters/BFFirstPersonView.h"
#include "Characters/BFOperatorBody.h"
#include "Comms/BFCommsTool.h"
#include "Comms/BFPhrases.h"
#include "Comms/BFReplay.h"
#include "Comms/BFWatchTool.h"
#include "Gadgets/BFObservationTool.h"
#include "HAL/FileManager.h"
#include "Misc/Paths.h"
#include "Player/BFPlayerController.h"
#include "UI/BFMissionView.h"

namespace BFCommsTest
{
	/** A player on their feet in a side, next to its bots. */
	ABFPlayerController* Join(const BFMissionTest::FScopedMission& Mission, EBFSide Side, FName Callsign, const FVector& Where, float Yaw)
	{
		ABFPlayerController* Player = Mission.World->SpawnActor<ABFPlayerController>();
		ABFPlayerState* State = Player ? Player->GetPlayerState<ABFPlayerState>() : nullptr;
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		ABFCharacter* Operator = State ? Mission.World->SpawnActor<ABFCharacter>(Where, FRotator(0.f, Yaw, 0.f), Params) : nullptr;
		if (!Operator)
		{
			return nullptr;
		}
		State->Enlist(Side, Callsign);
		Player->Possess(Operator);
		Player->SetControlRotation(FRotator(0.f, Yaw, 0.f));
		return Player;
	}

	void ToAction(const BFMissionTest::FScopedMission& Mission)
	{
		Mission.Mode->SetTimeLeft(0.05f);
		Mission.Run(0.3f);
	}

	int32 StandIns(const UWorld* World)
	{
		int32 Count = 0;
		for (TActorIterator<ABFCharacter> It(World); It; ++It)
		{
			Count += It->IsStandIn() ? 1 : 0;
		}
		return Count;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBFPhrasesTest, "Breachfall.Comms.Phrases", BFMissionTest::Flags)
bool FBFPhrasesTest::RunTest(const FString& Parameters)
{
	TestFalse(TEXT("The file of the phrases is used"), BFPhrases::UsesFallback());
	TestEqual(TEXT("All the phrases"), BFPhrases::Wheel().Num(), 15);
	TestEqual(TEXT("On two pages"), BFPhrases::Pages(), 2);
	TestTrue(TEXT("Advice and words for whoever is out"), BFPhrases::Tips().Num() >= 10 && BFPhrases::Consolations().Num() >= 5);
	for (const FBFPhrase& One : BFPhrases::Wheel())
	{
		TestTrue(FString::Printf(TEXT("The symbol of '%s' exists"), *One.Text.ToString()),
			IFileManager::Get().FileExists(*(FPaths::ProjectContentDir() / TEXT("UI/Svg") / One.Symbol.ToString() + TEXT(".svg"))));
		TestTrue(TEXT("Short enough for the wheel"), One.Text.ToString().Len() <= 40);
	}
	TestEqual(TEXT("The second page starts after the first"), BFPhrases::At(1, 0), BFPhrases::PerPage);
	TestEqual(TEXT("Its last place is empty"), BFPhrases::At(1, 7), static_cast<int32>(INDEX_NONE));
	BFPhrases::FBook Book;
	TestFalse(TEXT("Not JSON"), BFPhrases::Parse(TEXT("ciao"), Book));
	TestFalse(TEXT("No phrases"), BFPhrases::Parse(TEXT("{\"ruota_comunicazione\":[]}"), Book));
	TestTrue(TEXT("The broken ones are left out"), BFPhrases::Parse(TEXT("{\"ruota_comunicazione\":[{\"id\":\"a\"},7,{\"id\":\"b\",\"testo\":\"Qui\",\"punto\":true}]}"), Book)
		&& Book.Wheel.Num() == 1 && Book.Wheel[0].bPlace);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBFPingTest, "Breachfall.Comms.PointingOut", BFMissionTest::Flags)
bool FBFPingTest::RunTest(const FString& Parameters)
{
	BFMissionTest::FScopedMission Mission;
	BFCommsTest::ToAction(Mission);
	Mission.Box(FVector(0.f, 1500.f, 150.f), FVector(400.f, 20.f, 300.f));
	ABFPlayerController* Player = BFCommsTest::Join(Mission, EBFSide::Defense, TEXT("TESTER"), FVector(0.f, 500.f, 95.f), 90.f);
	if (!TestNotNull(TEXT("A player"), Player))
	{
		return false;
	}
	UBFCommsTool* Tool = Player->GetCommsTool();
	Mission.Run(0.2f);
	TestTrue(TEXT("Something to point at"), Tool->Ping());
	const TArray<FBFPing> Pings = Mission.Match->GetPings(EBFSide::Defense);
	if (TestEqual(TEXT("The defenders see it"), Pings.Num(), 1))
	{
		TestTrue(TEXT("On the wall in front"), FMath::IsNearlyEqual(FVector(Pings[0].Location).Y, 1490.0, 3.0) && Pings[0].By == TEXT("TESTER"));
	}
	TestEqual(TEXT("The attackers do not"), Mission.Match->GetPings(EBFSide::Attack).Num(), 0);
	TestFalse(TEXT("Not twice in a moment"), Tool->Ping());
	Mission.Run(0.5f);
	TestTrue(TEXT("But again a little later"), Tool->Ping());
	TestEqual(TEXT("One at a time each"), Mission.Match->GetPings(EBFSide::Defense).Num(), 1);
	Mission.Run(ABFMatchState::PingSeconds + 0.3f);
	TestEqual(TEXT("It fades"), Mission.Match->GetPings(EBFSide::Defense).Num(), 0);

	// an enemy in sight is marked, one behind a wall is not
	ABFCharacter* Enemy = Mission.Operators(EBFSide::Attack)[0];
	Enemy->SetActorLocation(FVector(0.f, 1800.f, 95.f), false, nullptr, ETeleportType::TeleportPhysics);
	Tool->Ping();
	TestEqual(TEXT("Behind the wall: no mark"), Mission.Match->GetMarks(EBFSide::Defense).Num(), 0);
	Enemy->SetActorLocation(FVector(0.f, 1200.f, 95.f), false, nullptr, ETeleportType::TeleportPhysics);
	Mission.Run(0.5f);
	Tool->Ping();
	TestEqual(TEXT("In sight: marked for the team"), Mission.Match->GetMarks(EBFSide::Defense).Num(), 1);

	// the wheel: up is the first phrase, clockwise the others; the middle says nothing
	Tool->OpenWheel();
	TestTrue(TEXT("The wheel opens"), Tool->IsWheelOpen() && Tool->GetPlace() == INDEX_NONE);
	Tool->MoveWheel(FVector2D(0.0, -20.0));
	TestEqual(TEXT("Up"), Tool->GetPlace(), 0);
	Tool->MoveWheel(FVector2D(40.0, 8.0));
	TestEqual(TEXT("Right"), Tool->GetPlace(), 2);
	Tool->CloseWheel();
	const TArray<FBFCall> Calls = Mission.Match->GetCalls(EBFSide::Defense);
	TestTrue(TEXT("Letting go says it"), Calls.Num() == 1 && Calls[0].Phrase == 2 && Calls[0].By == TEXT("TESTER"));
	TestEqual(TEXT("Only to the side"), Mission.Match->GetCalls(EBFSide::Attack).Num(), 0);
	int32 Heard = 1;
	for (int32 Try = 0; Try < 10; ++Try)
	{
		Heard += Tool->Say(3) ? 1 : 0;
	}
	TestEqual(TEXT("Nobody floods the team"), Heard, UBFCommsTool::MostPhrases);
	TestFalse(TEXT("A phrase that does not exist"), Tool->Say(200));

	FBFMissionView View;
	View.Read(Player, 0.05f);
	TestEqual(TEXT("The display has them all"), View.Calls.Num(), UBFCommsTool::MostPhrases);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBFReplayTest, "Breachfall.Comms.ReplayThenComrades", BFMissionTest::Flags)
bool FBFReplayTest::RunTest(const FString& Parameters)
{
	BFMissionTest::FScopedMission Mission(true, nullptr, TEXT("Team=3"));
	BFCommsTest::ToAction(Mission);
	ABFPlayerController* Player = BFCommsTest::Join(Mission, EBFSide::Defense, TEXT("TESTER"), FVector(0.f, 500.f, 95.f), 90.f);
	const TArray<ABFCharacter*> Enemies = Mission.Operators(EBFSide::Attack);
	if (!TestNotNull(TEXT("A player"), Player) || !TestTrue(TEXT("Enemies"), Enemies.Num() >= 2))
	{
		return false;
	}
	ABFCharacter* Own = CastChecked<ABFCharacter>(Player->GetPawn());
	Player->SetAsLocalPlayerController(); // the person at this machine: here the replay is really played
	ABFCharacter* Killer = Enemies[0];
	UBFWatchTool* Watch = Player->GetWatchTool();
	FBFMissionView View;
	// both of them walk while they are recorded
	double Along = 0.0;
	Mission.Run(4.f, [&]
	{
		Along += 5.0;
		Killer->SetActorLocation(FVector(Along, 1500.0, 95.0), false, nullptr, ETeleportType::TeleportPhysics);
		Own->SetActorLocation(FVector(-Along, 500.0, 95.0), false, nullptr, ETeleportType::TeleportPhysics);
	});
	const double Fell = Own->GetActorLocation().X;
	Own->TakeDamage(1000.f, FDamageEvent(), Killer->GetController(), Killer);
	TestTrue(TEXT("Out at once"), Own->IsOut());
	Mission.Run(0.3f);
	TestFalse(TEXT("First their own fall"), Watch->IsReplaying());
	Mission.Run(1.f);
	if (!TestTrue(TEXT("Then how it happened"), Watch->IsReplaying()))
	{
		return false;
	}
	const FBFReplayClip& Clip = Watch->GetClip();
	TestTrue(TEXT("By whom"), Clip.Killer == Killer && Clip.Victim == Own);
	TestTrue(TEXT("Some seconds of it"), FMath::IsWithin(Clip.GetLength(), 3.5f, 5.f));
	TestTrue(TEXT("The body was still up at the start and is down at the end"), !Clip.Frames[0].bDown && Clip.Frames.Last().bDown);
	TestTrue(TEXT("It was somewhere else"), FMath::Abs(FVector(Clip.Frames[0].Body).X - Fell) > 200.0);
	TestTrue(TEXT("The distance"), FMath::IsWithin(Clip.Distance, 9.f, 14.f));
	TestTrue(TEXT("Through the eyes of the enemy, as they were"), Player->GetViewTarget() == Killer && Killer->GetShownView().bOn);
	TestEqual(TEXT("With a stand-in for the body"), BFCommsTest::StandIns(Mission.World), 1);
	View.Read(Player, 0.05f);
	TestTrue(TEXT("The display knows"), View.Screen == FBFMissionView::EScreen::Replay && View.ReplayKiller == Killer->GetCallsign());
	TestEqual(TEXT("The stand-in is nobody's comrade"), Mission.Operators(EBFSide::Defense).Num(), 4);

	Watch->Skip();
	TestFalse(TEXT("It can be skipped"), Watch->IsReplaying());
	TestEqual(TEXT("The stand-in goes away"), BFCommsTest::StandIns(Mission.World), 0);
	TestFalse(TEXT("The enemy's eyes are their own again"), Killer->GetShownView().bOn);
	Mission.Run(0.2f);
	ABFCharacter* First = Watch->GetWatched();
	if (!TestNotNull(TEXT("Then a comrade"), First))
	{
		return false;
	}
	TestTrue(TEXT("Of the same side, through their eyes"), First->GetSide() == EBFSide::Defense && Player->GetViewTarget() == First && First != Own);
	View.Read(Player, 0.05f);
	TestTrue(TEXT("The display shows them"), View.bWatching && View.Operator == First && View.MatesLeft == 3);
	Watch->Step(1);
	ABFCharacter* Second = Watch->GetWatched();
	TestTrue(TEXT("Another one"), Second && Second != First && Player->GetViewTarget() == Second);
	Watch->Step(-1);
	TestTrue(TEXT("And back"), Watch->GetWatched() == First);

	// the one watched goes out: a moment, then another
	First->TakeDamage(1000.f, FDamageEvent(), Killer->GetController(), Killer);
	Mission.Run(0.5f);
	TestTrue(TEXT("Their fall is seen"), Watch->GetWatched() == First);
	Mission.Run(1.5f);
	TestTrue(TEXT("Then somebody who is still there"), Watch->GetWatched() && Watch->GetWatched() != First && !Watch->GetWatched()->IsOut());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBFReplayBodiesTest, "Breachfall.Comms.ReplayWithBodies", BFMissionTest::Flags)
bool FBFReplayBodiesTest::RunTest(const FString& Parameters)
{
	// the same with the real models: the stand-in is dressed, falls and goes away; the enemy's arms are made on the spot
	BFMissionTest::FScopedMission Mission(true, nullptr, TEXT("Team=3"));
	BFCommsTest::ToAction(Mission);
	Mission.Bodies->Set(true);
	ABFPlayerController* Player = BFCommsTest::Join(Mission, EBFSide::Defense, TEXT("LIBECCIO"), FVector(0.f, 500.f, 95.f), 90.f);
	if (!TestNotNull(TEXT("A player"), Player))
	{
		return false;
	}
	Player->SetAsLocalPlayerController();
	ABFCharacter* Own = CastChecked<ABFCharacter>(Player->GetPawn());
	ABFCharacter* Killer = Mission.Operators(EBFSide::Attack)[0];
	Mission.Run(3.f);
	TestTrue(TEXT("The player has a body"), Own->Body->IsDressed());
	// the models look along +Y: that side of the body has to be the way the operator looks, on their feet and head down
	const auto LooksAhead = [](const ABFCharacter* Operator) { return (Operator->Body->GetRightVector() | Operator->GetActorForwardVector()) > 0.99; };
	TestTrue(TEXT("The body looks where the player looks"), LooksAhead(Own));
	TestTrue(TEXT("And so does a bot's"), LooksAhead(Killer));
	Own->TakeDamage(1000.f, FDamageEvent(), Killer->GetController(), Killer);
	Mission.Run(1.3f);
	const ABFCharacter* StandIn = nullptr;
	for (TActorIterator<ABFCharacter> It(Mission.World); It; ++It)
	{
		StandIn = It->IsStandIn() ? *It : StandIn;
	}
	UBFWatchTool* Watch = Player->GetWatchTool();
	if (!TestTrue(TEXT("The replay"), Watch->IsReplaying()) || !TestNotNull(TEXT("The stand-in"), StandIn))
	{
		return false;
	}
	TestTrue(TEXT("Dressed like the player"), StandIn->Body->IsDressed());
	TestTrue(TEXT("The enemy's arms and rifle"), Killer->FirstPerson->IsDressed() && Killer->FirstPerson->IsShown());
	TestTrue(TEXT("The fallen body is out of sight"), Own->Body->GetChildActor() && Own->Body->GetChildActor()->IsHidden());
	Mission.Run(5.f);
	TestTrue(TEXT("Over by itself, on to a comrade"), !Watch->IsReplaying() && Watch->GetWatched());
	TestEqual(TEXT("No stand-in is left"), BFCommsTest::StandIns(Mission.World), 0);
	TestFalse(TEXT("The fallen body is back"), Own->Body->GetChildActor()->IsHidden());
	TestTrue(TEXT("The comrade's arms"), Watch->GetWatched() && Watch->GetWatched()->FirstPerson->IsDressed());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBFWatchEdgesTest, "Breachfall.Comms.NothingToReplay", BFMissionTest::Flags)
bool FBFWatchEdgesTest::RunTest(const FString& Parameters)
{
	BFMissionTest::FScopedMission Mission(true, nullptr, TEXT("Team=3"));
	BFCommsTest::ToAction(Mission);
	ABFSecurityCamera* Camera = Mission.World->SpawnActor<ABFSecurityCamera>(FVector(500.f, 400.f, 250.f), FRotator::ZeroRotator);
	ABFPlayerController* Player = BFCommsTest::Join(Mission, EBFSide::Defense, TEXT("TESTER"), FVector(0.f, 500.f, 95.f), 90.f);
	if (!TestNotNull(TEXT("A player"), Player))
	{
		return false;
	}
	ABFCharacter* Own = CastChecked<ABFCharacter>(Player->GetPawn());
	UBFWatchTool* Watch = Player->GetWatchTool();
	Mission.Run(1.f);
	Own->TakeDamage(1000.f, FDamageEvent(), nullptr, nullptr); // a fall: nobody did it
	Mission.Run(1.f);
	TestTrue(TEXT("Their own fall for a while"), !Watch->IsReplaying() && !Watch->GetWatched());
	Mission.Run(1.5f);
	ABFCharacter* Mate = Watch->GetWatched();
	TestTrue(TEXT("Then the comrades, without a replay"), Mate && !Watch->IsReplaying());

	// the cameras come first, and closing them goes back to the comrade
	TestTrue(TEXT("A camera can be opened"), Player->GetObservationTool()->Open(Camera));
	Mission.Run(0.3f);
	TestTrue(TEXT("It is what the player sees"), Player->GetViewTarget() == Camera);
	TestTrue(TEXT("From there they can still point things out"), Player->GetCommsTool()->Ping());
	Player->GetObservationTool()->Close();
	Mission.Run(0.2f);
	TestTrue(TEXT("Back to the comrade"), Watch->GetWatched() == Mate && Player->GetViewTarget() == Mate);
	Mission.Run(0.5f);
	TestFalse(TEXT("Without a device whoever is out points at nothing"), Player->GetCommsTool()->Ping());

	// back in the fight
	Player->GetPlayerState<ABFPlayerState>()->SetIn();
	Mission.Run(0.2f);
	TestTrue(TEXT("Nobody is watched any more"), !Watch->GetWatched() && Player->GetViewTarget() == Own);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBFBotsCallTest, "Breachfall.Comms.BotsCallOut", BFMissionTest::Flags)
bool FBFBotsCallTest::RunTest(const FString& Parameters)
{
	int32 Faced = 0;
	for (int32 Seed = 0; Seed < 10; ++Seed)
	{
		FMath::RandInit(Seed);
		BFMissionTest::FScopedMission Mission;
		BFCommsTest::ToAction(Mission);
		const TArray<ABFCharacter*> Attack = Mission.Operators(EBFSide::Attack);
		const TArray<ABFCharacter*> Defense = Mission.Operators(EBFSide::Defense);
		if (!TestTrue(TEXT("Both sides"), Attack.Num() == 2 && Defense.Num() == 2))
		{
			return false;
		}
		Defense[0]->SetActorLocation(FVector(0.f, 0.f, 95.f), false, nullptr, ETeleportType::TeleportPhysics);
		Defense[0]->GetController()->SetControlRotation(FRotator(0.f, 180.f, 0.f));
		// closer than the distance at which nobody is noticed in the first seconds of the round; and the attackers stand still,
		// or now and then they win the fight before a word is said. Their drone is in sight too: seen first, it must not swallow the call
		Attack[0]->SetActorLocation(FVector(-650.f, 0.f, 95.f), false, nullptr, ETeleportType::TeleportPhysics);
		for (ABFCharacter* Attacker : Attack)
		{
			Attacker->GetController()->SetActorTickEnabled(false);
		}
		Mission.Mode->bFreezeBots = false;
		float Waited = 0.f;
		for (; Waited < 5.f && Mission.Match->GetCalls(EBFSide::Defense).IsEmpty(); Waited += 0.1f)
		{
			Mission.Run(0.1f);
		}
		TestTrue(FString::Printf(TEXT("Not before having noticed (%.1f s)"), Waited), Waited > 0.15f);
		Mission.Run(0.3f); // time for a second voice, that must not come
		const FVector ToThem = (Attack[0]->GetActorLocation() - Defense[0]->GetActorLocation()).GetSafeNormal2D();
		FHitResult Between;
		FCollisionQueryParams Eyes;
		Eyes.AddIgnoredActor(Attack[0]);
		Eyes.AddIgnoredActor(Defense[0]);
		const bool bHidden = Mission.World->LineTraceSingleByChannel(Between, Defense[0]->GetPawnViewLocation(), Attack[0]->GetActorLocation(), ECC_Visibility, Eyes);
		if (Mission.Match->GetCalls(EBFSide::Defense).IsEmpty() && (bHidden || Defense[0]->GetActorLocation().X > 400.0 || FVector::DotProduct(ToThem, Defense[0]->GetActorForwardVector()) < 0.5))
		{
			continue; // it had gone to its place, or watches another door
		}
		++Faced;
		UE_LOG(LogBreachfall, Display, TEXT("CALL start %d: at %s towards %s, enemy %s, calls %d; %s"), Seed, *Defense[0]->GetActorLocation().ToCompactString(), *Defense[0]->GetActorForwardVector().ToCompactString(),
			*GetNameSafe(Cast<ABFBotController>(Defense[0]->GetController())->GetEnemy()), Mission.Match->GetCalls(EBFSide::Defense).Num(), *Cast<ABFBotController>(Defense[0]->GetController())->Describe());
		TestEqual(FString::Printf(TEXT("One voice says that there is an enemy (start %d)"), Seed), Mission.Match->GetCalls(EBFSide::Defense).Num(), 1);
		TestEqual(TEXT("And where"), Mission.Match->GetPings(EBFSide::Defense).Num(), 1);
	}
	TestTrue(FString::Printf(TEXT("Most starts bring them face to face (%d of 10)"), Faced), Faced >= 6);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
