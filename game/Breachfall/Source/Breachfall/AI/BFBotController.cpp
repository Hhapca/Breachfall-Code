#include "AI/BFBotController.h"

#include "AI/BFNavGrid.h"
#include "Breachfall.h"
#include "Comms/BFPhrases.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Game/BFGameMode.h"
#include "Game/BFMatchState.h"
#include "Game/BFOperators.h"
#include "Game/BFPlayerState.h"
#include "Gadgets/BFDrone.h"
#include "Gadgets/BFSecurityCamera.h"
#include "Gadgets/BFVision.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerStart.h"
#include "Player/BFCharacter.h"
#include "Player/BFPlayerController.h"
#include "Weapons/BFWeaponCatalog.h"
#include "Weapons/BFWeaponComponent.h"
#include "World/BFBomb.h"
#include "World/BFDefuser.h"
#include "World/BFDoor.h"
#include "World/BFHostage.h"
#include "World/BFMapInfo.h"
#include "World/BFRopeWall.h"
#include "World/BFRoute.h"
#include "World/BFWall.h"

namespace BFBot
{
	/** There, on that floor and not on the one above it: a body and a point of the ground, or two bodies. */
	bool IsAt(const FVector& Body, const FVector& Place, double Radius)
	{
		return FVector::Dist2D(Body, Place) < Radius && FMath::Abs(Body.Z - Place.Z) < 170.0;
	}
}

ABFBotController::ABFBotController()
{
	PrimaryActorTick.bCanEverTick = true;
	bAttachToPawn = false;
}

void ABFBotController::PostInitializeComponents()
{
	Super::PostInitializeComponents();
	if (HasAuthority() && GetWorld() && GetWorld()->GetAuthGameMode())
	{
		InitPlayerState();
		if (PlayerState)
		{
			PlayerState->SetIsABot(true);
		}
	}
}

void ABFBotController::OnPossess(APawn* InPawn)
{
	Super::OnPossess(InPawn);
	const ABFPlayerState* Who = GetPlayerState<ABFPlayerState>();
	if (!Who || !InPawn)
	{
		return;
	}
	// the operator's own route; the recruits take the others in turn
	const TArray<FName> Specialists = BFOperators::Specialists(Who->GetSide());
	const int32 Number = BFOperators::IsRecruit(Who->GetCallsign()) ? Specialists.Num() + BFOperators::RecruitNumber(Who->GetCallsign()) - 1
		: Specialists.IndexOfByKey(Who->GetCallsign());
	Route = ABFRoute::Find(GetWorld(), Who->GetSide(), FMath::Max(Number, 0), InPawn->IsA<ABFDrone>());
	Point = 0;
	WaitLeft = 0.f;
	Enemy = nullptr;
	Suspect = nullptr;
	Notice = SeenTime = SettledTime = 0.f;
	LostTime = 1000.f;
	AlertLeft = HoldLeft = HuntLeft = CoverLeft = NextCover = CrouchLeft = StepLeft = 0.f;
	bToCover = bCoverUsed = bShooting = false;
	const float Kind = FMath::FRand();
	Temper = Kind < 0.3f ? EBFBotTemper::Bold : Kind < 0.6f ? EBFBotTemper::Careful : EBFBotTemper::Steady;
	CuriousLeft = 0.f;
	LastPlace = InPawn->GetActorLocation();
	LookPhase = FMath::FRandRange(0.f, 10.f);
	LookAround = static_cast<float>(InPawn->GetActorRotation().Yaw);
	Path.Reset();
	PathGoal = FVector(UE_BIG_NUMBER);
	NextPath = 0.0;
	Job = nullptr;
	JobTime = 0.f;
	Skipped.Reset();
	Home = InPawn->GetActorLocation();
	GuardIndex = FMath::RandRange(0, 2);
	GuardWait = 0.f;
	Posts.Reset();
	PostsLooked = 0;
	bGlance = false;
	PlantDelay = PlantAfter * FMath::FRandRange(0.7f, 1.4f);
	if (Who->GetSide() == EBFSide::Attack && InPawn->IsA<ABFCharacter>())
	{
		WaitLeft = FMath::FRandRange(0.f, 5.f); // not all through the doors at the same moment
	}
	bRoaming = bRoamStraight = false;
	RoamHole = INDEX_NONE;
	RopeStep = ERopeStep::None;
	bRopeThought = false;
	RopeGoal = nullptr;
	RopeWall = nullptr;
	ApplySkill();
}

void ABFBotController::OnUnPossess()
{
	StopWatching();
	Super::OnUnPossess();
}

void ABFBotController::SetSkill(float NewSkill)
{
	Skill = FMath::Clamp(NewSkill, 0.f, 1.f);
	ApplySkill();
}

void ABFBotController::ApplySkill()
{
	Level = FBFBotSkill::Of(Skill);
	if (const ABFCharacter* Operator = Cast<ABFCharacter>(GetPawn()))
	{
		// with heads only the body takes nothing: two bullets in the head are enough, not three
		const ABFMatchState* Match = ABFMatchState::Get(this);
		const bool bHeads = Match && Match->GetRules().bHeadshotsOnly;
		Operator->Weapon->SetDamageScale(Level.BulletDamage / BFWeaponCatalog::DefaultZefiro().Damage);
		Operator->Weapon->HeadDamage = bHeads ? Level.HeadDamage * 1.5f : Level.HeadDamage;
	}
}

void ABFBotController::NoteIdentified(const FVector& From)
{
	Curious = From;
	CuriousLeft = 3.f;
}

void ABFBotController::HearShot(const UWorld* World, const FVector& Where, EBFSide Shooter)
{
	for (TActorIterator<ABFBotController> It(World); It; ++It)
	{
		const ABFCharacter* Operator = Cast<ABFCharacter>(It->GetPawn());
		if (Operator && !Operator->IsDown() && Operator->GetSide() == BFMatch::Opponent(Shooter) && FVector::Dist(Operator->GetActorLocation(), Where) < 2200.f)
		{
			const float Error = It->Level.NoiseError;
			It->Curious = Where + FVector(FMath::FRandRange(-Error, Error), FMath::FRandRange(-Error, Error), 0.f);
			It->CuriousLeft = FMath::FRandRange(1.8f, 2.8f);
			It->AlertLeft = 7.f;
			// some go and see
			if (It->HuntLeft <= 0.f && FVector::Dist(Operator->GetActorLocation(), Where) < 1600.f && FMath::FRand() < (It->Temper == EBFBotTemper::Bold ? 0.5f : 0.12f))
			{
				It->HuntPlace = Where;
				It->HuntLeft = 9.f;
			}
		}
	}
}

void ABFBotController::HearStep(const UWorld* World, const FVector& Where, EBFSide Walker, float Volume)
{
	const double Now = World->GetTimeSeconds();
	for (TActorIterator<ABFBotController> It(World); It; ++It)
	{
		const ABFCharacter* Operator = Cast<ABFCharacter>(It->GetPawn());
		if (!Operator || Operator->IsDown() || Operator->GetSide() != BFMatch::Opponent(Walker) || Now < It->NextNoise || It->Enemy.IsValid() || Operator->IsWorking())
		{
			continue;
		}
		// a run is heard twelve metres away, a walk six; half as far through a wall
		const float Reach = 1200.f * Volume;
		const FVector Ear = Operator->GetActorLocation();
		const double Distance = FVector::Dist(Ear, Where);
		if (Distance > Reach)
		{
			continue;
		}
		FCollisionQueryParams Params(SCENE_QUERY_STAT(BFBotEar), false, Operator);
		FHitResult Hit;
		if (Distance > 0.5 * Reach && World->LineTraceSingleByChannel(Hit, Ear, Where, ECC_Visibility, Params) && !Cast<APawn>(Hit.GetActor()))
		{
			continue;
		}
		It->NextNoise = Now + FMath::FRandRange(6.f, 10.f); // it does not jump at every step
		const float Error = It->Level.NoiseError;
		It->Curious = Where + FVector(FMath::FRandRange(-Error, Error), FMath::FRandRange(-Error, Error), 0.f);
		It->CuriousLeft = FMath::FRandRange(1.2f, 2.f);
		It->AlertLeft = FMath::Max(It->AlertLeft, 4.f);
	}
}

void ABFBotController::NoteHurt(const FVector& From)
{
	AlertLeft = 9.f;
	SettledTime *= 0.45f;
	AimError += FVector2D(FMath::FRandRange(-1.f, 1.f), FMath::FRandRange(0.f, 1.f)) * 0.7f * Level.FirstError;
	if (!Enemy.IsValid())
	{
		Curious = From + FVector(FMath::FRandRange(-60.f, 60.f), FMath::FRandRange(-60.f, 60.f), 0.f);
		CuriousLeft = 2.5f;
	}
}

void ABFBotController::NoteBullet(float Strength)
{
	AlertLeft = FMath::Max(AlertLeft, 6.f);
	SettledTime *= 1.f - 0.3f * FMath::Clamp(Strength, 0.f, 1.f);
}

void ABFBotController::HearCall(const UWorld* World, const FVector& Where, EBFSide Side)
{
	for (TActorIterator<ABFBotController> It(World); It; ++It)
	{
		const ABFCharacter* Operator = Cast<ABFCharacter>(It->GetPawn());
		if (Operator && !Operator->IsDown() && Operator->GetSide() == Side && !It->Enemy.IsValid() && FVector::Dist(Operator->GetActorLocation(), Where) < 2200.f)
		{
			It->Curious = Where;
			It->CuriousLeft = 2.f;
		}
	}
}

void ABFBotController::CallOut(const AActor* Seen)
{
	ABFMatchState* Match = ABFMatchState::Get(this);
	const ABFCharacter* Operator = Cast<ABFCharacter>(GetPawn());
	const int32 Phrase = BFPhrases::Find(TEXT("nemico_qui"));
	const double Now = GetWorld()->GetTimeSeconds();
	if (!Match || !Operator || !Seen || !Seen->IsA<ABFCharacter>() || Phrase == INDEX_NONE || Now < NextCall
		|| Match->GetCalls(Operator->GetSide()).ContainsByPredicate([Phrase](const FBFCall& One) { return One.Phrase == Phrase; }))
	{
		return;
	}
	NextCall = Now + 14.0;
	Match->AddCall(Operator->GetSide(), Operator->GetCallsign(), Phrase);
	Match->AddPing(Operator->GetSide(), Operator->GetCallsign(), Seen->GetActorLocation(), Phrase);
}

void ABFBotController::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const ABFGameMode* Mode = GetWorld()->GetAuthGameMode<ABFGameMode>();
	const ABFMatchState* Match = ABFMatchState::Get(this);
	ABFCharacter* Operator = Cast<ABFCharacter>(GetPawn());
	ABFDrone* Drone = Cast<ABFDrone>(GetPawn());
	const EBFPhase Phase = Match ? Match->GetPhase() : EBFPhase::Ended;
	const bool bLive = Phase == EBFPhase::Free || Phase == EBFPhase::Droning || Phase == EBFPhase::Action || Phase == EBFPhase::Planted;
	if (!Mode || !Match || Mode->bFreezeBots || !bLive)
	{
		if (Operator)
		{
			Operator->Weapon->SetTrigger(false);
		}
		StopWatching();
		return;
	}
	if (Operator && !Operator->IsDown())
	{
		DriveOperator(Operator, DeltaSeconds);
		WatchCameras(DeltaSeconds);
		return;
	}
	if (Operator && Operator->IsDowned())
	{
		// on the floor: the hand on the wound, and wait for a comrade
		Operator->Weapon->SetTrigger(false);
		Operator->PressWound(true);
		StopWatching();
		return;
	}
	StopWatching();
	if (Drone && !Drone->IsWrecked())
	{
		DriveDrone(Drone, DeltaSeconds);
	}
}

void ABFBotController::TurnTo(const FRotator& Wanted, float DegreesPerSecond, float DeltaSeconds)
{
	// fast over a large angle, slowing down on the target: a hand, not a motor
	const FRotator Now = GetControlRotation();
	const FRotator Left = (Wanted - Now).GetNormalized();
	const float Angle = static_cast<float>(FMath::Max(FMath::Abs(Left.Yaw), FMath::Abs(Left.Pitch)));
	FRotator View = Now + Left * (Angle > 0.01f ? FMath::Min(1.f, FMath::Min(DegreesPerSecond, Angle * 11.f + 6.f) * DeltaSeconds / Angle) : 1.f);
	View.Pitch = FMath::Clamp(FRotator::NormalizeAxis(View.Pitch), -80.f, 80.f);
	View.Roll = 0.f;
	SetControlRotation(View);
	if (APawn* Driven = GetPawn())
	{
		Driven->FaceRotation(View, DeltaSeconds); // only player controllers do it by themselves
	}
}

FVector ABFBotController::FollowRoute(const FVector& From, float Arrived, float DeltaSeconds)
{
	if (!Route || Route->Points.IsEmpty())
	{
		return Roam(From, Arrived, DeltaSeconds);
	}
	if (WaitLeft > 0.f)
	{
		WaitLeft -= DeltaSeconds;
		StuckTime = 0.f;
		return FVector::ZeroVector;
	}
	Point = FMath::Clamp(Point, 0, Route->Points.Num() - 1);
	const FVector To = (Route->Points[Point] - From) * FVector(1.f, 1.f, 0.f);
	if (BFBot::IsAt(From, Route->Points[Point], Arrived))
	{
		WaitLeft = Route->GetWait(Point) * FMath::FRandRange(0.8f, 1.3f);
		Point = Route->Next(Point);
		return FVector::ZeroVector;
	}
	// walking against something: after a while it goes on to the next place
	StuckTime += DeltaSeconds;
	if (FVector::Dist2D(From, LastPlace) > 18.f)
	{
		LastPlace = From;
		StuckTime = 0.f;
	}
	if (StuckTime > 2.2f)
	{
		StuckTime = 0.f;
		NextPath = 0.0;
		Point = Route->Next(Point);
	}
	return GetPawn() && GetPawn()->IsA<ABFDrone>() ? To.GetSafeNormal() : Steer(From, Route->Points[Point]);
}

FVector ABFBotController::Roam(const FVector& From, float Arrived, float DeltaSeconds)
{
	const ABFMapInfo* Map = ABFMapInfo::Current();
	if (!Map)
	{
		return FVector::ZeroVector;
	}
	if (WaitLeft > 0.f)
	{
		WaitLeft -= DeltaSeconds;
		StuckTime = 0.f;
		return FVector::ZeroVector;
	}
	if (!bRoaming)
	{
		bRoaming = true;
		bRoamStraight = false;
		StuckTime = 0.f;
		RoamHole = INDEX_NONE;
		if (GetPawn()->IsA<ABFDrone>() && Map->IsOutOfHouse(From) && !Map->Holes.IsEmpty())
		{
			// the nearest opening, or the one after it
			TArray<int32> Order;
			for (int32 Index = 0; Index < Map->Holes.Num(); ++Index)
			{
				Order.Add(Index);
			}
			Order.Sort([&](int32 A, int32 B) { return FVector::DistSquared(From, Map->Holes[A].Outside) < FVector::DistSquared(From, Map->Holes[B].Outside); });
			RoamHole = Order[Order.Num() > 1 && FMath::FRand() < 0.35f ? 1 : 0];
			RoamGoal = Map->Holes[RoamHole].Outside;
		}
		else
		{
			TArray<const FBFMapRoom*> Places;
			for (const FBFMapRoom& Room : Map->Rooms)
			{
				const bool bSite = Map->Sites.ContainsByPredicate([&](const FBFMapSite& Site) { return Site.A == Room.Id || Site.B == Room.Id; });
				if ((bSite || Room.bObjective) && FVector::Dist2D(Map->MiddleOf(Room), From) > 200.0)
				{
					Places.Add(&Room);
				}
			}
			if (Places.IsEmpty())
			{
				bRoaming = false;
				return FVector::ZeroVector;
			}
			RoamGoal = Map->MiddleOf(*Places[FMath::RandRange(0, Places.Num() - 1)]) + FVector(0.0, 0.0, 45.0); // over the floor, not in it
		}
	}
	const bool bRoom = RoamHole == INDEX_NONE && !bRoamStraight;
	if (BFBot::IsAt(From, RoamGoal, bRoom ? 90.0 : static_cast<double>(Arrived)))
	{
		if (RoamHole != INDEX_NONE)
		{
			RoamGoal = Map->Holes[RoamHole].Inside; // through it, straight
			RoamHole = INDEX_NONE;
			bRoamStraight = true;
			return FVector::ZeroVector;
		}
		bRoaming = false;
		WaitLeft = bRoom ? FMath::FRandRange(1.f, 3.f) : 0.f;
		return FVector::ZeroVector;
	}
	StuckTime += DeltaSeconds;
	if (FVector::Dist2D(From, LastPlace) > 18.f)
	{
		LastPlace = From;
		StuckTime = 0.f;
	}
	if (StuckTime > 2.4f)
	{
		bRoaming = false; // a closed door, boards: somewhere else
		NextPath = 0.0;
		return FVector::ZeroVector;
	}
	return bRoamStraight ? ((RoamGoal - From) * FVector(1.f, 1.f, 0.f)).GetSafeNormal() : Steer(From, RoamGoal);
}

FVector ABFBotController::Loosen(const FVector& Way, float DeltaSeconds)
{
	if (LooseLeft > 0.f)
	{
		LooseLeft -= DeltaSeconds;
		return LooseWay;
	}
	PressedTime = GetPawn()->GetVelocity().SizeSquared2D() < FMath::Square(15.f) ? PressedTime + DeltaSeconds : 0.f;
	if (PressedTime > 0.8f)
	{
		PressedTime = 0.f;
		LooseLeft = FMath::FRandRange(0.25f, 0.9f);
		LooseWay = (-Way).RotateAngleAxis(FMath::FRandRange(-70.f, 70.f), FVector::UpVector);
		// two in the same doorway: one of them, always the same, gives way for as long as the other needs
		FHitResult Hit;
		FCollisionQueryParams Params(SCENE_QUERY_STAT(BFBotCrowd), false, GetPawn());
		const FVector From = GetPawn()->GetActorLocation();
		if (GetWorld()->SweepSingleByChannel(Hit, From, From + Way * 60.0, FQuat::Identity, ECC_Pawn, FCollisionShape::MakeSphere(28.f), Params) && Cast<ACharacter>(Hit.GetActor()))
		{
			const bool bGivesWay = !Cast<ABFBotController>(Cast<APawn>(Hit.GetActor())->GetController()) || GetPawn()->GetUniqueID() > Hit.GetActor()->GetUniqueID();
			LooseLeft = bGivesWay ? FMath::FRandRange(1.3f, 2.2f) : 0.15f;
		}
		return LooseWay;
	}
	return Way;
}

FVector ABFBotController::Steer(const FVector& From, const FVector& Goal)
{
	const double Now = GetWorld()->GetTimeSeconds();
	if (FVector::Dist(Goal, PathGoal) > 25.f || Now >= NextPath)
	{
		PathGoal = Goal;
		NextPath = Now + 3.0;
		PathPoint = 0;
		UBFNavGrid* Grid = UBFNavGrid::Get(this);
		if (!Grid || !Grid->FindPath(From, Goal, Path))
		{
			Path.Reset();
		}
	}
	if (Path.IsEmpty())
	{
		return ((Goal - From) * FVector(1.f, 1.f, 0.f)).GetSafeNormal(); // no way on the map: straight, and the stuck check helps
	}
	while (PathPoint < Path.Num() - 1 && BFBot::IsAt(From, Path[PathPoint], 32.0))
	{
		++PathPoint;
	}
	if (PathPoint == Path.Num() - 1 && FVector::Dist2D(From, Path[PathPoint]) < 18.f)
	{
		return FVector::ZeroVector; // as close as the map lets it get
	}
	return ((Path[PathPoint] - From) * FVector(1.f, 1.f, 0.f)).GetSafeNormal();
}

void ABFBotController::OpenDoorAhead(ABFCharacter* Operator, const FVector& Way)
{
	FHitResult Hit;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(BFBotDoor), false, Operator);
	const FVector From = Operator->GetActorLocation();
	if (GetWorld()->SweepSingleByChannel(Hit, From, From + Way * 85.f, FQuat::Identity, ECC_Visibility, FCollisionShape::MakeSphere(20.f), Params))
	{
		if (ABFDoor* Door = Cast<ABFDoor>(Hit.GetActor()); Door && !Door->IsOpen())
		{
			Door->Interact(Operator);
		}
		else if (Door && StuckTime > 0.9f)
		{
			Door->Interact(Operator); // an open leaf between it and the way on: shut, and out of the way
			StuckTime = 0.f;
		}
		else if (ABFWall* Boards = Cast<ABFWall>(Hit.GetActor()); Boards && Boards->IsBarricade())
		{
			StuckTime = PressedTime = 0.f; // not stuck: busy
			if (Operator->GetSide() == EBFSide::Defense && Boards->CanInteract(Operator))
			{
				Operator->StartWork(Boards);
			}
			else
			{
				TurnTo((Boards->GetMiddle() - Operator->GetPawnViewLocation()).Rotation(), 260.f, GetWorld()->GetDeltaSeconds());
				if (FVector::DotProduct(GetControlRotation().Vector().GetSafeNormal2D(), Way) > 0.8)
				{
					Operator->TryMelee();
				}
			}
		}
	}
}

void ABFBotController::LookForEnemies(float DeltaSeconds)
{
	SightTimer -= DeltaSeconds;
	if (SightTimer <= 0.f)
	{
		SightTimer = 0.12f;
		FVector Eye;
		FRotator View;
		GetPawn()->GetActorEyesViewPoint(Eye, View);
		const EBFSide Side = BFVision::SideOf(GetPawn());
		AActor* Now = Enemy.Get();
		bool bExpected = false; // it comes through the very door the sight is on
		// whoever is being fought stays the target while in sight, even at the edge of the eye
		if (!Now || Now->IsA<ABFDrone>() || !BFVision::IsActive(Now) || !BFVision::CanSee(GetWorld(), Eye, Now, GetPawn()))
		{
			// a person first; a drone only when there is nobody, and it is left alone as soon as somebody shows up
			AActor* Seen = SightRange > 0.f ? BFVision::FindEnemy(GetWorld(), FTransform(View, Eye), Side, SightAngle, SightRange, GetPawn(), true, false) : nullptr;
			if (!Seen && SightRange > 0.f)
			{
				Seen = BFVision::FindEnemy(GetWorld(), FTransform(View, Eye), Side, SightAngle, SightRange, GetPawn(), false, true);
			}
			if (!Seen && SightRange > 0.f)
			{
				Seen = FindDownedEnemy(Eye, View); // nobody standing in sight: the one on the floor is finished off
			}
			// seeing is not noticing yet: it takes a moment, longer far away, at the edge of the eye, for who is low and still
			if (Seen != Suspect.Get())
			{
				Notice = Seen && Suspect.IsValid() ? 0.4f * Notice : FMath::Min(Notice, 0.3f);
				Suspect = Seen;
			}
			if (Seen)
			{
				const FVector To = Seen->GetActorLocation() - Eye;
				const float Off = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(static_cast<float>(FVector::DotProduct(To.GetSafeNormal(), View.Vector())), -1.f, 1.f)));
				const ABFCharacter* Person = Cast<ABFCharacter>(Seen);
				bExpected = bWatching && Off < 20.f;
				const float Factor = (bExpected ? 0.7f : 1.f) * FBFBotSkill::NoticeFactor(Off / FMath::Max(SightAngle, 1.f), static_cast<float>(To.Size()), static_cast<float>(Seen->GetVelocity().Size2D()),
					Person && Person->GetStance() != EBFStance::Standing, AlertLeft > 0.f || LostTime < 6.f);
				// nobody is shot from afar while the attack is still where the round has put it, nor shoots from there: only in the first
				// seconds, and only until a shot is heard
				const ABFCharacter* Self = Cast<ABFCharacter>(GetPawn());
				const ABFMatchState* Match = ABFMatchState::Get(this);
				const bool bArriving = Match && Match->GetPhase() == EBFPhase::Action && !Match->GetRules().IsDeathmatch()
					&& Match->GetTimeLeft() > Match->GetRules().ActionSeconds - 12.f && To.Size() > 700.0 && AlertLeft <= 0.f
					&& Person && Self && (Person->GetSide() == EBFSide::Attack ? Person->IsAtTheStart() : Self->IsAtTheStart());
				Notice += bArriving ? 0.f : 0.12f / FMath::Max(Level.NoticeSeconds * Factor, 0.02f);
			}
			else
			{
				Notice = FMath::Max(0.f, Notice - 0.12f);
			}
			Now = Seen && Notice >= 1.f ? Seen : nullptr;
		}
		if (Now != Enemy.Get())
		{
			if (!Now)
			{
				LostTime = 0.f;
				bShooting = false;
				// it holds the angle for a while, then by temper goes to look
				HoldLeft = Temper == EBFBotTemper::Bold ? FMath::FRandRange(0.6f, 1.4f) : Temper == EBFBotTemper::Careful ? FMath::FRandRange(3.5f, 6.f) : FMath::FRandRange(1.8f, 3.2f);
				HuntPlace = LastKnown;
				HuntLeft = Temper == EBFBotTemper::Careful ? 0.f : 8.f;
			}
			else
			{
				if (!Cast<ABFCharacter>(Enemy.Get())) // also when it was busy with a drone
				{
					CallOut(Now);
				}
				BelievedVelocity = Now->GetVelocity();
				AimError = FVector2D(FMath::RandBool() ? 1.f : -1.f, FMath::FRandRange(-0.5f, 0.5f)) * Level.FirstError * FMath::FRandRange(0.6f, 1.f);
				SettledTime = bExpected ? 0.7f * Level.SettleSeconds : 0.f; // the sight was there already
				StepLeft = 0.f;
				PauseLeft = 0.f;
				if (LostTime > 12.f)
				{
					bCoverUsed = false; // another fight
				}
			}
			SeenTime = Now && bExpected ? 0.35f * Level.ReactionSeconds : 0.f;
		}
		Enemy = Now;
	}
	if (const AActor* Now = Enemy.Get())
	{
		SeenTime += DeltaSeconds;
		SettledTime += DeltaSeconds;
		AlertLeft = 7.f;
		LastKnown = Now->GetActorLocation();
	}
	else
	{
		LostTime += DeltaSeconds;
	}
}

AActor* ABFBotController::FindDownedEnemy(const FVector& Eye, const FRotator& View) const
{
	const EBFSide Side = BFVision::SideOf(GetPawn());
	AActor* Best = nullptr;
	float BestDistance = SightRange;
	for (TActorIterator<ABFCharacter> It(GetWorld()); It; ++It)
	{
		ABFCharacter* Other = *It;
		if (!Other->IsDowned() || Other->GetSide() != BFMatch::Opponent(Side))
		{
			continue;
		}
		const FVector To = Other->GetActorLocation() - Eye;
		const float Distance = static_cast<float>(To.Size());
		const float Angle = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(static_cast<float>(FVector::DotProduct(To.GetSafeNormal(), View.Vector())), -1.f, 1.f)));
		if (Distance < BestDistance && Angle <= SightAngle && BFVision::CanSee(GetWorld(), Eye, Other, GetPawn()))
		{
			BestDistance = Distance;
			Best = Other;
		}
	}
	return Best;
}

ABFCharacter* ABFBotController::FindMateToHelp(const ABFCharacter* Operator) const
{
	ABFCharacter* Best = nullptr;
	float BestDistance = 1800.f;
	for (TActorIterator<ABFCharacter> It(GetWorld()); It; ++It)
	{
		ABFCharacter* Mate = *It;
		if (Mate == Operator || !Mate->CanInteract(Operator) || Skipped.Contains(Mate))
		{
			continue;
		}
		// walking there and the five seconds of help must come before the end of the blood
		const float Distance = static_cast<float>(FVector::Dist(Mate->GetActorLocation(), Operator->GetActorLocation()));
		const float Needed = Distance / FMath::Max(Operator->GetDesiredSpeed(), 100.f) + ABFCharacter::ReviveSeconds + 1.f;
		if (Distance < BestDistance && Needed < Mate->GetBleedSecondsLeft())
		{
			BestDistance = Distance;
			Best = Mate;
		}
	}
	return Best;
}

void ABFBotController::Crouch(ABFCharacter* Operator, bool bDown)
{
	Operator->GetCharacterMovement()->bWantsToCrouch = bDown;
}

float ABFBotController::PaceNow() const
{
	const ABFMatchState* Match = ABFMatchState::Get(this);
	const EBFSide Side = BFVision::SideOf(GetPawn());
	if (Match && Match->GetPhase() == EBFPhase::Planted && Side == EBFSide::Defense)
	{
		return HurriedPace; // the device is running
	}
	if (AlertLeft > 0.f)
	{
		return QuietPace;
	}
	if (Match && Match->GetPhase() == EBFPhase::Action && Side == EBFSide::Attack)
	{
		if (Match->GetTimeLeft() < 40.f)
		{
			return HurriedPace;
		}
		// quietly around the objective
		for (const FVector& Place : ObjectivePlaces())
		{
			if (BFBot::IsAt(GetPawn()->GetActorLocation(), Place, 600.0))
			{
				return QuietPace;
			}
		}
	}
	return RoundPace;
}

bool ABFBotController::MayShootAt(const AActor* Target) const
{
	// a person can answer to one or two at a time: the others move, hold their angle, take their turn
	const APawn* Person = Cast<APawn>(Target);
	if (!Person || !Cast<APlayerController>(Person->GetController()))
	{
		return true;
	}
	int32 Others = 0;
	for (TActorIterator<ABFBotController> It(GetWorld()); It; ++It)
	{
		Others += *It != this && It->bShooting && It->Enemy.Get() == Target ? 1 : 0;
	}
	return Others < Level.MostShooters;
}

FVector ABFBotController::AimAt(const ABFCharacter* Operator, const AActor* Target, const FVector& Eye, float DeltaSeconds)
{
	const bool bDrone = Target->IsA<ABFDrone>();
	const ABFMatchState* Match = ABFMatchState::Get(this);
	// the chest; with heads only, the head
	const float Height = Match && Match->GetRules().bHeadshotsOnly ? 0.8f : 0.25f;
	const FVector Middle = Target->GetActorLocation() + FVector(0.f, 0.f, bDrone ? 0.f : Target->GetSimpleCollisionHalfHeight() * Height);
	// it goes on as if the target kept its way, and takes a moment to see that it has turned
	const FVector Real = Target->GetVelocity();
	BelievedVelocity = FMath::VInterpTo(BelievedVelocity, Real, DeltaSeconds, 1.f / FMath::Max(Level.FooledSeconds, 0.02f));
	const FVector Believed = Middle + (BelievedVelocity - Real) * Level.FooledSeconds;

	// the error wanders, and gets smaller while the fight goes on
	AimErrorTimer -= DeltaSeconds;
	if (AimErrorTimer <= 0.f)
	{
		AimErrorTimer = FMath::FRandRange(0.2f, 0.45f);
		const float Moving = 0.35f * FMath::Clamp(static_cast<float>(Operator->GetVelocity().Size2D()) / 200.f, 0.f, 1.f);
		const float Size = Level.LastError + (Level.FirstError - Level.LastError) * FMath::Exp(-SettledTime / FMath::Max(Level.SettleSeconds, 0.05f)) + Moving;
		const float Angle = FMath::FRandRange(0.f, 2.f * UE_PI);
		AimDrift = FVector2D(FMath::Cos(Angle), 0.7f * FMath::Sin(Angle)) * Size * FMath::FRandRange(0.35f, 1.f);
	}
	AimError = FMath::Vector2DInterpTo(AimError, AimDrift, DeltaSeconds, 5.f);
	return Believed;
}

void ABFBotController::Fight(ABFCharacter* Operator, AActor* Target, const FVector& Eye, float DeltaSeconds)
{
	UBFWeaponComponent* Weapon = Operator->Weapon;
	const bool bDrone = Target->IsA<ABFDrone>();
	const FVector Aim = AimAt(Operator, Target, Eye, DeltaSeconds);
	const float Distance = static_cast<float>(FVector::Dist(Eye, Aim));
	FRotator Wanted = (Aim - Eye).Rotation();
	Wanted.Yaw += AimError.X;
	Wanted.Pitch += AimError.Y;
	TurnTo(Wanted, Level.TurnSpeed, DeltaSeconds);
	Operator->SetAiming(Distance > 250.f);

	const FRotator Off = (Wanted - GetControlRotation()).GetNormalized();
	const bool bOnTarget = FMath::Abs(Off.Yaw) < FMath::Max(4.f, FMath::RadiansToDegrees(60.f / FMath::Max(Distance, 100.f))) && FMath::Abs(Off.Pitch) < 5.f;
	const bool bAimed = Distance < 400.f || Operator->GetAimAlpha() > 0.85f;
	const float Reaction = bDrone ? Level.DroneSeconds : Level.ReactionSeconds;
	BurstLeft -= DeltaSeconds;
	PauseLeft -= DeltaSeconds;
	NextPull -= DeltaSeconds;
	ShootingAge = BurstLeft > 0.f ? 0.f : ShootingAge + DeltaSeconds;
	if (ShootingAge > 2.f)
	{
		bShooting = false; // somebody else's turn
	}
	// a teammate between it and the enemy: it holds the fire (the bullets would come back to it)
	const bool bClear = !IsTeammateInLine(Operator, Eye, Aim);
	if (SeenTime > Reaction && bOnTarget && bAimed && bClear && BurstLeft <= 0.f && PauseLeft <= 0.f && (bShooting || MayShootAt(Target)))
	{
		// long bursts close by, two or three rounds far away
		const float Near = 1.f - FMath::Clamp((Distance - 500.f) / 1500.f, 0.f, 1.f);
		BurstLeft = bDrone ? FMath::FRandRange(0.16f, 0.28f) : FMath::Lerp(FMath::FRandRange(0.14f, 0.26f), FMath::FRandRange(0.35f, 0.7f), Near);
		PauseLeft = BurstLeft + Level.PauseSeconds * FMath::FRandRange(0.6f, 1.3f) * FMath::Lerp(1.15f, 0.8f, Near);
		bShooting = true;
		ShootingAge = 0.f;
	}
	// the main weapon is empty with the enemy close: the pistol is faster than a new magazine
	if (Weapon->GetMagazine() == 0 && !Weapon->IsSidearmOut() && !bDrone && Distance < 1500.f)
	{
		Weapon->Swap(true);
	}
	bool bPull = BurstLeft > 0.f && bClear;
	if (!Weapon->bAutomatic && Weapon->GetMagazine() > 0)
	{
		// one pull a shot, no faster than a finger
		Weapon->SetTrigger(false);
		bPull &= NextPull <= 0.f;
		if (bPull)
		{
			NextPull = FMath::Lerp(0.42f, 0.2f, Skill);
		}
	}
	Weapon->SetTrigger(bPull);

	if (!bDrone)
	{
		MoveInFight(Operator, Target, Distance, DeltaSeconds);
	}
}

void ABFBotController::MoveInFight(ABFCharacter* Operator, const AActor* Target, float Distance, float DeltaSeconds)
{
	Operator->WalkSpeed = 300.f;
	NextCover -= DeltaSeconds;
	CrouchLeft -= DeltaSeconds;
	const bool bHurt = Operator->GetHealth() < (Temper == EBFBotTemper::Bold ? 0.3f : 0.5f) * Operator->GetMaxHealth();
	const bool bEmpty = Operator->Weapon->IsReloading() || Operator->Weapon->GetMagazine() == 0;
	if (!bToCover && NextCover <= 0.f && (bEmpty || (bHurt && !bCoverUsed)) && FMath::FRand() < Level.Footwork + 0.2f)
	{
		bToCover = FindCover(Operator, Target->GetActorLocation() + FVector(0.0, 0.0, 65.0), Cover);
		CoverLeft = bToCover ? FMath::FRandRange(2.5f, 4.5f) : 0.f;
		bCoverUsed |= bToCover && bHurt;
	}
	if (NextCover <= 0.f)
	{
		NextCover = 1.5f;
	}
	if (bToCover)
	{
		// backwards or sideways to it, with the eyes and the sight still on the enemy
		Crouch(Operator, false);
		const FVector Way = FVector::Dist2D(Operator->GetActorLocation(), Cover) > 30.0 ? Steer(Operator->GetActorLocation(), Cover) : FVector::ZeroVector;
		CoverLeft -= 0.5f * DeltaSeconds;
		if (Way.IsNearlyZero() || CoverLeft <= 0.f)
		{
			bToCover = false; // it does not cover, after all
			return;
		}
		Operator->AddMovementInput(Way);
		return;
	}
	StepLeft -= DeltaSeconds;
	if (StepLeft <= 0.f)
	{
		StepLeft = FMath::FRandRange(0.45f, 1.1f);
		StepWay = FVector::ZeroVector;
		if (FMath::FRand() < Level.Footwork)
		{
			const FVector To = ((Target->GetActorLocation() - Operator->GetActorLocation()) * FVector(1.f, 1.f, 0.f)).GetSafeNormal();
			const FVector Side = FVector(-To.Y, To.X, 0.f) * (FMath::RandBool() ? 1.f : -1.f);
			// from side to side; the bold closes in, the careful gives ground, nobody comes to the end of the barrel
			const float Forward = Distance < 350.f ? -0.7f : Temper == EBFBotTemper::Bold ? 0.6f : Temper == EBFBotTemper::Careful ? -0.35f : 0.f;
			UBFNavGrid* Grid = UBFNavGrid::Get(this);
			for (const FVector& Try : { Side + To * Forward, -Side + To * Forward, Side, -Side })
			{
				const FVector Way = Try.GetSafeNormal();
				if (!Grid || (Grid->IsFree(Operator->GetActorLocation() + Way * 60.f) && Grid->IsFree(Operator->GetActorLocation() + Way * 120.f)))
				{
					StepWay = Way;
					break;
				}
			}
		}
		else if (Distance > 700.f && CrouchLeft <= 0.f && FMath::FRand() < (Temper == EBFBotTemper::Careful ? 0.5f : 0.2f))
		{
			CrouchLeft = FMath::FRandRange(1.2f, 2.4f);
		}
	}
	Crouch(Operator, CrouchLeft > 0.f && StepWay.IsNearlyZero());
	if (!StepWay.IsNearlyZero())
	{
		Operator->AddMovementInput(StepWay);
	}
}

bool ABFBotController::FindCover(const ABFCharacter* Operator, const FVector& Threat, FVector& OutPlace)
{
	UBFNavGrid* Grid = UBFNavGrid::Get(this);
	if (!Grid)
	{
		return false;
	}
	const FVector From = Operator->GetActorLocation();
	FCollisionQueryParams Params(SCENE_QUERY_STAT(BFBotCover), false, Operator);
	TArray<FVector> Places;
	const float Turn = FMath::FRandRange(0.f, 30.f);
	for (const float Radius : { 160.f, 300.f, 460.f })
	{
		for (int32 Index = 0; Index < 12; ++Index)
		{
			const FVector Place = From + FRotator(0.f, Turn + 30.f * Index, 0.f).Vector() * Radius;
			FHitResult Hit;
			const bool bOutOfSight = GetWorld()->LineTraceSingleByChannel(Hit, Threat, Place + FVector(0.0, 0.0, 60.0), ECC_Visibility, Params)
				&& GetWorld()->LineTraceSingleByChannel(Hit, Threat, Place - FVector(0.0, 0.0, 20.0), ECC_Visibility, Params);
			// not towards the one it is running from
			if (bOutOfSight && FVector::Dist2D(Place, Threat) > 0.7 * FVector::Dist2D(From, Threat) && Grid->IsFree(Place))
			{
				Places.Add(Place);
			}
		}
		// the nearest with a short way to it
		for (const FVector& Place : Places)
		{
			TArray<FVector> Way;
			if (Grid->FindPath(From, Place, Way))
			{
				double Length = 0.0;
				FVector Last = From;
				for (const FVector& Next : Way)
				{
					Length += FVector::Dist2D(Last, Next);
					Last = Next;
				}
				if (Length < 700.0)
				{
					OutPlace = Place;
					return true;
				}
			}
			break; // one search for each ring
		}
		Places.Reset();
	}
	return false;
}

bool ABFBotController::StayInCover(ABFCharacter* Operator, const FVector& Eye, float DeltaSeconds)
{
	if (!bToCover)
	{
		return false;
	}
	CoverLeft -= DeltaSeconds;
	if (CoverLeft <= 0.f)
	{
		bToCover = false;
		Crouch(Operator, false);
		HoldLeft = 0.f;
		return false;
	}
	Operator->WalkSpeed = 330.f;
	if (FVector::Dist2D(Operator->GetActorLocation(), Cover) > 30.0)
	{
		if (const FVector Way = Steer(Operator->GetActorLocation(), Cover); !Way.IsNearlyZero())
		{
			Operator->SetAiming(false);
			Operator->AddMovementInput(Way);
			TurnTo((LastKnown - Eye).Rotation(), 170.f, DeltaSeconds);
			return true;
		}
	}
	// behind it: a full magazine, low, the sight on where they would come from
	Crouch(Operator, true);
	Operator->SetAiming(!Operator->Weapon->IsReloading());
	TurnTo((LastKnown - Eye).Rotation(), 170.f, DeltaSeconds);
	return true;
}

FString ABFBotController::Describe() const
{
	const ABFCharacter* Operator = Cast<ABFCharacter>(GetPawn());
	return FString::Printf(TEXT("rope %d, hold %.1f, notice %.2f of %s, curious %.1f, hunt %.1f, cover %d, wait %.1f, guard %.1f, posts %d, roaming %d to %s, way %d/%d to %s, stuck %.1f, skipped %d, working %d, vaulting %d, falling %d"),
		static_cast<int32>(RopeStep), HoldLeft, Notice, *GetNameSafe(Suspect.Get()), CuriousLeft, HuntLeft, bToCover, WaitLeft, GuardWait, Posts.Num(), bRoaming, *RoamGoal.ToCompactString(), PathPoint, Path.Num(),
		*PathGoal.ToCompactString(), StuckTime, Skipped.Num(), Operator && Operator->IsWorking(), Operator && Operator->IsVaulting(), Operator && Operator->GetCharacterMovement()->IsFalling());
}

bool ABFBotController::MayHunt(const ABFCharacter* Operator, const FVector& Where) const
{
	const ABFMatchState* Match = ABFMatchState::Get(this);
	const ABFPlayerState* Who = GetPlayerState<ABFPlayerState>();
	if (!Match || !Who || Match->GetPhase() == EBFPhase::Planted || Match->GetPhase() == EBFPhase::Droning || (Who->CarriesDefuser() && Match->GetTimeLeft() < 60.f))
	{
		return false;
	}
	if (Match->GetRules().IsDeathmatch() || Who->GetSide() == EBFSide::Attack)
	{
		return true;
	}
	// a defender does not leave the objective behind, least of all by the stairs
	return FVector::Dist2D(Where, Home) + 2.0 * FMath::Abs(Where.Z - Home.Z) < (Temper == EBFBotTemper::Bold ? 1000.0 : 500.0);
}

bool ABFBotController::Hunt(ABFCharacter* Operator, const FVector& Eye, const FRotator& View, float DeltaSeconds)
{
	if (HuntLeft <= 0.f || SightRange <= 0.f)
	{
		return false;
	}
	HuntLeft -= DeltaSeconds;
	if (!MayHunt(Operator, HuntPlace))
	{
		HuntLeft = 0.f;
		return false;
	}
	AlertLeft = FMath::Max(AlertLeft, 1.f);
	Operator->WalkSpeed = 1.45f * QuietPace;
	if (WalkTowards(Operator, HuntPlace, 90.f, DeltaSeconds))
	{
		return true;
	}
	HuntLeft = FMath::Min(HuntLeft, 2.5f); // here: a look around, then back to the work
	Scan(View, DeltaSeconds);
	return true;
}

void ABFBotController::DriveOperator(ABFCharacter* Operator, float DeltaSeconds)
{
	LookForEnemies(DeltaSeconds);
	bWatching = false;
	Operator->WalkSpeed = PaceNow();
	FVector Eye;
	FRotator View;
	Operator->GetActorEyesViewPoint(Eye, View);
	CuriousLeft -= DeltaSeconds;
	AlertLeft -= DeltaSeconds;

	if (AActor* Target = Enemy.Get())
	{
		Operator->StopWork(); // the fight first
		Fight(Operator, Target, Eye, DeltaSeconds);
		return;
	}
	Operator->Weapon->SetTrigger(false);
	bShooting = false;
	BurstLeft = 0.f;
	if (!bToCover)
	{
		Crouch(Operator, false);
	}
	if (Operator->IsWorking())
	{
		// holding the key: it keeps still and on the work until it is done
		if (const AActor* Work = Operator->GetWorkTarget())
		{
			const FVector Spot = Work->IsA<ABFWall>() && Cast<ABFWall>(Work)->Kind != EBFPanel::Wall ? Cast<ABFWall>(Work)->GetMiddle() : Work->IsA<ABFWall>() ? Cast<ABFWall>(Work)->FromWall(FVector2f(Cast<ABFWall>(Work)->Width * 0.5f, 120.f), 0.f)
				: Work->GetActorLocation();
			TurnTo((Spot - Eye).Rotation(), 120.f, DeltaSeconds);
		}
		return;
	}
	if (Operator->Weapon->IsSidearmOut())
	{
		Operator->Weapon->Swap(false);
	}
	else if (Operator->Weapon->GetMagazine() < 0.4f * Operator->Weapon->MagazineSize)
	{
		Operator->Weapon->Reload();
	}

	PlanRope(Operator);
	if ((Operator->IsOnRope() || (RopeStep >= ERopeStep::Climb && RopeStep != ERopeStep::ToHatch)) && FollowRope(Operator, Eye, DeltaSeconds))
	{
		return; // hanging in the air or on the roof: there is nothing else to do there
	}
	if (StayInCover(Operator, Eye, DeltaSeconds))
	{
		return;
	}
	Operator->SetAiming(AlertLeft > 0.f && LostTime < 8.f);
	if (HoldLeft > 0.f)
	{
		HoldLeft -= DeltaSeconds;
		TurnTo((LastKnown - Eye).Rotation(), 170.f, DeltaSeconds); // the sight on the place where the enemy went out of view
		return;
	}
	if (Notice > 0.3f && Suspect.IsValid())
	{
		TurnTo((Suspect->GetActorLocation() - Eye).Rotation(), 110.f, DeltaSeconds); // was that somebody?
		return;
	}
	if (CuriousLeft > 0.f)
	{
		TurnTo((Curious - Eye).Rotation(), 190.f, DeltaSeconds);
		return;
	}
	if (Hunt(Operator, Eye, View, DeltaSeconds))
	{
		return;
	}
	if (FollowRope(Operator, Eye, DeltaSeconds))
	{
		return;
	}
	// a comrade on the floor and nobody to fight: it goes to get them up
	if (ABFCharacter* Mate = FindMateToHelp(Operator); Mate && GoAndWork(Operator, Eye, Mate->GetActorLocation(), 105.f, Mate, DeltaSeconds))
	{
		return;
	}
	if (PlayObjective(Operator, Eye, View, DeltaSeconds))
	{
		return;
	}

	const FVector Way = FollowRoute(Operator->GetActorLocation(), 35.f, DeltaSeconds);
	if (Way.IsNearlyZero())
	{
		Scan(View, DeltaSeconds);
		return;
	}
	LookPhase += DeltaSeconds;
	OpenDoorAhead(Operator, Way);
	FRotator Wanted = Way.Rotation();
	LookAround = static_cast<float>(Wanted.Yaw);
	Wanted.Yaw += FMath::Sin(LookPhase * 0.9f) * 16.f;
	TurnTo(Wanted, 130.f, DeltaSeconds);
	Operator->AddMovementInput(Loosen(Way, DeltaSeconds));
}

void ABFBotController::Scan(const FRotator& View, float DeltaSeconds)
{
	// standing: the eyes go from one way in to another, that is to where one sees farthest
	LookPhase += DeltaSeconds;
	if (LookPhase > LookUntil)
	{
		LookUntil = LookPhase + FMath::FRandRange(1.8f, 4.f);
		const FVector Eye = GetPawn()->GetPawnViewLocation();
		FCollisionQueryParams Params(SCENE_QUERY_STAT(BFBotScan), false, GetPawn());
		float Best = -1.f;
		const float Start = FMath::FRandRange(0.f, 30.f);
		for (int32 Index = 0; Index < 12; ++Index)
		{
			const float Yaw = Start + 30.f * Index;
			FHitResult Hit;
			const FVector Way = FRotator(0.f, Yaw, 0.f).Vector();
			const float Far = GetWorld()->LineTraceSingleByChannel(Hit, Eye, Eye + Way * 1500.f, ECC_Visibility, Params) ? Hit.Distance : 1500.f;
			// not twice the same
			const float Turn = FMath::Abs(FRotator::NormalizeAxis(Yaw - LookAround));
			const float Score = Far * FMath::FRandRange(0.45f, 1.f) * (Turn < 35.f ? 0.4f : 1.f);
			if (Score > Best)
			{
				Best = Score;
				LookNext = Yaw;
			}
		}
		LookAround = LookNext;
	}
	TurnTo(FRotator(0.f, LookAround, 0.f), AlertLeft > 0.f ? 150.f : 95.f, DeltaSeconds);
}

bool ABFBotController::IsTeammateInLine(const ABFCharacter* Operator, const FVector& Eye, const FVector& Aim) const
{
	FHitResult Hit;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(BFBotLine), false, Operator);
	if (GetWorld()->SweepSingleByChannel(Hit, Eye, Aim, FQuat::Identity, BFCollision::Projectile, FCollisionShape::MakeSphere(14.f), Params))
	{
		if (Hit.GetActor() && Hit.GetActor()->IsA<ABFHostage>())
		{
			return true; // never through the hostage: whoever kills them loses the round
		}
		const ABFCharacter* InLine = Cast<ABFCharacter>(Hit.GetActor());
		if (InLine && InLine != Operator && !InLine->IsDown() && InLine->GetSide() == Operator->GetSide())
		{
			return true;
		}
	}
	// the bullets wander around the aim and fly on past a miss: a comrade standing close to that line holds the fire too
	// (a drone at a comrade's feet is not worth a bullet in the leg). The first stretch is left out, or two side by side
	// at a door would never shoot
	const FVector Along = (Aim - Eye).GetSafeNormal();
	const double Length = FVector::Dist(Eye, Aim);
	const FVector From = Eye + Along * FMath::Min(80.0, 0.5 * Length);
	const FVector Past = Aim + Along * 150.0;
	for (TActorIterator<ABFCharacter> It(GetWorld()); It; ++It)
	{
		const ABFCharacter* Mate = *It;
		if (Mate == Operator || Mate->IsDown() || Mate->GetSide() != Operator->GetSide())
		{
			continue;
		}
		const FVector Centre = Mate->GetActorLocation();
		const FVector Up(0.0, 0.0, 0.8 * Mate->GetSimpleCollisionHalfHeight());
		FVector OnLine, OnBody;
		FMath::SegmentDistToSegmentSafe(From, Past, Centre - Up, Centre + Up, OnLine, OnBody);
		if (FVector::Dist(OnLine, OnBody) < 60.0)
		{
			return true;
		}
	}
	return false;
}

// ---------------------------------------------------------------------------------------------
// in from outside
// ---------------------------------------------------------------------------------------------
FVector ABFBotController::WhereNow() const
{
	return GetPawn() ? GetPawn()->GetActorLocation() : FVector::ZeroVector;
}

void ABFBotController::TakeRopeWay(ABFWall* Goal)
{
	bRopeThought = true;
	ABFRopeWall* Wall = nullptr;
	if (Goal && Goal->IsFlat() && !Goal->RoomFront.IsNone())
	{
		// between two storeys: up by the stairs, down through it
		RopeGoal = Goal;
		RopeWall = nullptr;
		RopeStep = ERopeStep::ToHatch;
		RopeTime = 0.f;
		return;
	}
	if (Goal && Goal->IsFlat())
	{
		// the side of the roof nearest to where it is now, among those with the hatch in front
		double Least = UE_BIG_NUMBER;
		for (TActorIterator<ABFRopeWall> It(GetWorld()); It; ++It)
		{
			const FVector Local = It->GetActorTransform().InverseTransformPosition(Goal->GetMiddle());
			const FVector Foot = It->HangAt(static_cast<float>(Local.Y), 0.f);
			const double Distance = FVector::Dist2D(Foot, WhereNow());
			if (FMath::Abs(Local.Y) < It->Width * 0.5 - 45.0 && Distance < Least)
			{
				Least = Distance;
				Wall = *It;
			}
		}
	}
	else if (Goal)
	{
		Wall = ABFRopeWall::Nearest(GetWorld(), Goal->GetMiddle(), 60.f);
	}
	if (Wall)
	{
		RopeGoal = Goal;
		RopeWall = Wall;
		RopeStep = ERopeStep::ToWall;
		RopeTime = 0.f;
		RopeWait = FMath::FRandRange(0.5f, 1.8f);
	}
}

void ABFBotController::PlanRope(const ABFCharacter* Operator)
{
	const ABFMatchState* Match = ABFMatchState::Get(this);
	const ABFPlayerState* Who = GetPlayerState<ABFPlayerState>();
	if (bRopeThought || !bPlaysObjective || !Match || !Who || Match->GetPhase() != EBFPhase::Action || Operator->GetSide() != EBFSide::Attack)
	{
		return;
	}
	bRopeThought = true;
	if (Who->CarriesDefuser() || FMath::FRandRange(0.f, 100.f) >= RopeChance)
	{
		return;
	}
	TArray<ABFWall*> Ways;
	const TArray<FName> Rooms = Match->GetSite() != INDEX_NONE ? Match->GetObjectiveRooms() : TArray<FName>();
	for (TActorIterator<ABFWall> It(GetWorld()); It; ++It)
	{
		// a window one fits through and with a wall to hang from, or a hatch
		const bool bIn = It->IsBarricade() ? It->bWindow && It->Width > 60.f && It->Height > 85.f && ABFRopeWall::Nearest(GetWorld(), It->GetMiddle(), 60.f)
			: It->Kind == EBFPanel::Hatch && !It->IsReinforced();
		if (bIn)
		{
			Ways.Add(*It);
			if (Rooms.Contains(It->RoomFront) || Rooms.Contains(It->RoomBack))
			{
				Ways.Add(*It); // those of the objective more often
			}
		}
	}
	if (Ways.Num() > 0)
	{
		TakeRopeWay(Ways[FMath::RandRange(0, Ways.Num() - 1)]);
	}
}

bool ABFBotController::FollowRope(ABFCharacter* Operator, const FVector& Eye, float DeltaSeconds)
{
	const ABFRopeWall* Wall = RopeWall.Get();
	ABFWall* Goal = RopeGoal.Get();
	if (RopeStep != ERopeStep::None && Goal && Goal->IsFlat() && !Goal->RoomFront.IsNone())
	{
		return FollowHatch(Operator, Goal, Eye, DeltaSeconds);
	}
	const FVector Here = Operator->GetActorLocation();
	const double Feet = Here.Z - Operator->GetSimpleCollisionHalfHeight();
	if (RopeStep == ERopeStep::None || !Wall || !Goal)
	{
		RopeStep = ERopeStep::None;
		return false;
	}
	if (Operator->IsVaulting())
	{
		return true;
	}
	RopeTime += DeltaSeconds;
	const FTransform& Frame = Wall->GetActorTransform();
	const FVector Local = Frame.InverseTransformPosition(Here);
	const FVector Middle = Frame.InverseTransformPosition(Goal->GetMiddle());
	const bool bOnRoof = FMath::Abs(Feet - Frame.GetLocation().Z - Wall->Height) < 40.0;
	if (!Operator->IsOnRope() && !bOnRoof && RopeStep != ERopeStep::ToWall)
	{
		if (Operator->GetCharacterMovement()->IsMovingOnGround())
		{
			RopeStep = ERopeStep::None; // inside, or back on the ground
			NextPath = 0.0;
			return false;
		}
		return true; // falling
	}

	if (RopeStep == ERopeStep::ToWall)
	{
		if (RopeTime > 30.f)
		{
			RopeStep = ERopeStep::None;
			return false;
		}
		// a window with a post in the middle: in front of one of its halves
		const float Beside = Goal->IsFlat() ? 0.f : Goal->Width * 0.25f;
		const FVector Foot = Wall->HangAt(static_cast<float>(Middle.Y) + Beside, 0.f) + Wall->GetOut() * 20.0;
		if (WalkTowards(Operator, Foot, 38.f, DeltaSeconds))
		{
			return true;
		}
		if (!Wall->CanInteract(Operator))
		{
			RopeStep = ERopeStep::None;
			return false;
		}
		RopeWall->Interact(Operator);
		RopeStep = ERopeStep::Climb;
		RopeTime = 0.f;
		return true;
	}

	if (RopeStep == ERopeStep::Climb && Operator->IsOnRope())
	{
		TurnTo((Goal->GetMiddle() - Eye).Rotation(), 170.f, DeltaSeconds);
		if (RopeTime > 14.f)
		{
			RopeWall->Interact(Operator); // no way in from here
			RopeStep = ERopeStep::None;
			return true;
		}
		const float Up = Goal->IsFlat() ? Wall->GetHighest() : FMath::Min(static_cast<float>(Middle.Z), Wall->GetHighest());
		const FVector Way = Wall->HangAt(static_cast<float>(Middle.Y) + (Goal->IsFlat() ? 0.f : Goal->Width * 0.25f), Up) - Here;
		if (FMath::Abs(Way.Z) > 14.0 || Way.Size2D() > 16.0)
		{
			Operator->AddMovementInput(Way.GetSafeNormal());
			return true;
		}
		RopeWait -= DeltaSeconds;
		if (RopeWait <= 0.f && Operator->TryVault() && Goal->IsFlat())
		{
			RopeStep = ERopeStep::Roof;
			RopeTime = 0.f;
			RopeWait = 0.f;
		}
		return true;
	}

	// on the roof: to the hatch, blows until it gives way, and down; if steel is under it, off the edge again
	if (RopeStep == ERopeStep::Roof && Goal->IsReinforced())
	{
		RopeStep = ERopeStep::Leave;
	}
	if (RopeStep == ERopeStep::Roof && RopeTime < 25.f)
	{
		OpenHatch(Operator, Goal, Eye, DeltaSeconds);
		return true;
	}
	RopeStep = ERopeStep::Leave;
	Operator->AddMovementInput(Wall->GetOut());
	TurnTo(Wall->GetOut().Rotation(), 170.f, DeltaSeconds);
	return true;
}

void ABFBotController::OpenHatch(ABFCharacter* Operator, const ABFWall* Hatch, const FVector& Eye, float DeltaSeconds)
{
	const FVector To = (Hatch->GetMiddle() - Operator->GetActorLocation()) * FVector(1.0, 1.0, 0.0);
	if (Hatch->IsGone())
	{
		TurnTo(To.Size() > 15.0 ? FRotator(-35.f, To.Rotation().Yaw, 0.f) : FRotator(-70.f, GetControlRotation().Yaw, 0.f), 170.f, DeltaSeconds);
		Operator->AddMovementInput(To.GetSafeNormal());
		return;
	}
	if (To.Size() > 95.0)
	{
		TurnTo(To.Rotation(), 170.f, DeltaSeconds);
		Operator->AddMovementInput(To.GetSafeNormal());
		return;
	}
	const FRotator Down = (Hatch->GetMiddle() - Eye).Rotation();
	TurnTo(Down, 260.f, DeltaSeconds);
	Crouch(Operator, true); // to reach the boards with the stock of the rifle
	if (GetControlRotation().Equals(Down, 9.f))
	{
		Operator->TryMelee();
	}
}

bool ABFBotController::FollowHatch(ABFCharacter* Operator, ABFWall* Hatch, const FVector& Eye, float DeltaSeconds)
{
	RopeTime += DeltaSeconds;
	const double Above = Operator->GetActorLocation().Z - Operator->GetSimpleCollisionHalfHeight() - Hatch->GetMiddle().Z;
	const bool bGround = Operator->GetCharacterMovement()->IsMovingOnGround();
	if (RopeStep == ERopeStep::Roof && Above < -60.0)
	{
		if (!bGround)
		{
			return true; // falling through it
		}
		RopeStep = ERopeStep::None; // inside
		NextPath = 0.0;
		return false;
	}
	if (Hatch->IsReinforced() || RopeTime > (RopeStep == ERopeStep::Roof ? 20.f : 60.f))
	{
		RopeStep = ERopeStep::None;
		NextPath = 0.0;
		return false;
	}
	if (RopeStep == ERopeStep::ToHatch)
	{
		const FVector Aside = (Operator->GetActorLocation() - Hatch->GetMiddle()).GetSafeNormal2D();
		if (Above > -60.0 && FVector::Dist2D(Operator->GetActorLocation(), Hatch->GetMiddle()) < 190.0)
		{
			RopeStep = ERopeStep::Roof;
			RopeTime = 0.f;
			return true;
		}
		if (!WalkTowards(Operator, Hatch->GetMiddle() + (Above > -60.0 && !Aside.IsNearlyZero() ? Aside : FVector(1.0, 0.0, 0.0)) * 110.0 + FVector(0.0, 0.0, 60.0), 60.f, DeltaSeconds))
		{
			RopeTime += 3.f; // no way there
		}
		return true;
	}
	OpenHatch(Operator, Hatch, Eye, DeltaSeconds);
	return true;
}

// ---------------------------------------------------------------------------------------------
// the round's work
// ---------------------------------------------------------------------------------------------
bool ABFBotController::WalkTowards(ABFCharacter* Operator, const FVector& Place, float Near, float DeltaSeconds)
{
	const FVector From = Operator->GetActorLocation();
	if (BFBot::IsAt(From, Place, Near))
	{
		return false;
	}
	const FVector Way = Steer(From, Place);
	if (Way.IsNearlyZero())
	{
		return false;
	}
	// against something for a while: as close as it gets, and a new way next time
	StuckTime += DeltaSeconds;
	if (FVector::Dist2D(From, LastPlace) > 18.f)
	{
		LastPlace = From;
		StuckTime = 0.f;
	}
	if (StuckTime > 3.f)
	{
		StuckTime = 0.f;
		NextPath = 0.0;
		return false;
	}
	OpenDoorAhead(Operator, Way);
	LookPhase += DeltaSeconds;
	FRotator Wanted = Way.Rotation();
	LookAround = static_cast<float>(Wanted.Yaw);
	Wanted.Yaw += FMath::Sin(LookPhase * 0.9f) * 12.f;
	TurnTo(Wanted, 140.f, DeltaSeconds);
	Operator->AddMovementInput(Loosen(Way, DeltaSeconds));
	return true;
}

bool ABFBotController::GoAndWork(ABFCharacter* Operator, const FVector& Eye, const FVector& Place, float Near, AActor* Target, float DeltaSeconds)
{
	IBFInteractable* Thing = Cast<IBFInteractable>(Target);
	if (!Thing)
	{
		return false;
	}
	if (Job.Get() != Target)
	{
		Job = Target;
		JobTime = 0.f;
		JobLimit = 35.f;
		TArray<FVector> Way;
		if (UBFNavGrid* Grid = UBFNavGrid::Get(this); Grid && Grid->FindPath(Operator->GetActorLocation(), Place, Way))
		{
			double Length = 0.0;
			for (int32 Index = 1; Index < Way.Num(); ++Index)
			{
				Length += FVector::Dist(Way[Index - 1], Way[Index]);
			}
			JobLimit += static_cast<float>(2.0 * Length) / FMath::Max(RoundPace, 100.f);
		}
	}
	JobTime += DeltaSeconds;
	if (JobTime > JobLimit)
	{
		// it cannot get there: something else
		UE_LOG(LogBreachfall, Display, TEXT("Bot: %s gives up %s from %s; %s"), *Operator->GetCallsign().ToString(), *GetNameSafe(Target), *Operator->GetActorLocation().ToCompactString(), *Describe());
		Skipped.Add(Target);
		Job = nullptr;
		return false;
	}
	if (WalkTowards(Operator, Place, Near, DeltaSeconds))
	{
		return true;
	}
	// there: it faces the target and holds the key
	const ABFWall* Wall = Cast<ABFWall>(Target);
	const FVector Spot = Wall && Wall->Kind != EBFPanel::Wall ? Wall->GetMiddle() : Wall ? Wall->FromWall(FVector2f(Wall->Width * 0.5f, 120.f), 0.f) : Target->GetActorLocation();
	const FRotator Wanted = (Spot - Eye).Rotation();
	TurnTo(Wanted, 170.f, DeltaSeconds);
	if (FMath::Abs(FRotator::NormalizeAxis(Wanted.Yaw - GetControlRotation().Yaw)) < 12.f && Thing->CanInteract(Operator))
	{
		Operator->StartWork(Target);
	}
	return true;
}

bool ABFBotController::Guard(ABFCharacter* Operator, const TArray<FVector>& Places, float Near, const FRotator& View, float DeltaSeconds)
{
	if (Places.IsEmpty())
	{
		return false;
	}
	GuardIndex %= Places.Num();
	if (GuardWait <= 0.f && WalkTowards(Operator, Places[GuardIndex], Near, DeltaSeconds))
	{
		return true;
	}
	// there: a look around, then another of the places
	if (GuardWait <= 0.f)
	{
		// who defends holds a place for a while: who moves less is heard and seen less
		const float Patience = Operator->GetSide() == EBFSide::Defense ? (Temper == EBFBotTemper::Careful ? 2.6f : 1.7f) : 1.f;
		GuardWait = FMath::FRandRange(5.f, 11.f) * Patience;
	}
	GuardWait -= DeltaSeconds;
	if (GuardWait <= 0.f && Places.Num() > 1)
	{
		GuardIndex = (GuardIndex + FMath::RandRange(1, Places.Num() - 1)) % Places.Num();
	}
	Scan(View, DeltaSeconds);
	return true;
}

void ABFBotController::PlanPosts(const ABFCharacter* Operator)
{
	static uint64 LastFrame = 0;
	UBFNavGrid* Grid = UBFNavGrid::Get(this);
	if (PostsLooked >= 8 || Posts.Num() >= 2 || LastFrame == GFrameCounter || !Grid)
	{
		return;
	}
	LastFrame = GFrameCounter;
	++PostsLooked;
	const TArray<FVector> Goals = ObjectivePlaces();
	TArray<FVector> Starts;
	for (TActorIterator<APlayerStart> It(GetWorld()); It; ++It)
	{
		if (It->PlayerStartTag == TEXT("Attack"))
		{
			Starts.Add(It->GetActorLocation());
		}
	}
	TArray<FVector> Way;
	if (Goals.IsEmpty() || Starts.IsEmpty() || !Grid->FindPath(Goals[FMath::RandRange(0, Goals.Num() - 1)], Starts[FMath::RandRange(0, Starts.Num() - 1)], Way))
	{
		return;
	}
	// from the objective outwards, a step at a time: the doors are where the room changes
	TArray<FVector> Steps;
	for (int32 Index = 1; Index < Way.Num(); ++Index)
	{
		const int32 Count = FMath::Max(1, FMath::CeilToInt32(FVector::Dist(Way[Index - 1], Way[Index]) / 40.0));
		for (int32 Step = 0; Step < Count; ++Step)
		{
			Steps.Add(FMath::Lerp(Way[Index - 1], Way[Index], static_cast<double>(Step) / Count));
		}
	}
	TArray<int32> Doors;
	for (int32 Index = 1; Index < Steps.Num() && Doors.Num() < 3; ++Index)
	{
		const FName Before = ABFMatchState::RoomAt(Steps[Index - 1] + FVector(0.0, 0.0, 60.0));
		if (!Before.IsNone() && ABFMatchState::RoomAt(Steps[Index] + FVector(0.0, 0.0, 60.0)) != Before && (Doors.IsEmpty() || Index - Doors.Last() > 4))
		{
			Doors.Add(Index);
		}
	}
	if (Doors.IsEmpty())
	{
		return;
	}
	// most of them hold the room itself; the bold ones, and now and then the others, a room before it
	const float Chance = Temper == EBFBotTemper::Bold ? 0.7f : Temper == EBFBotTemper::Steady ? 0.15f : 0.f;
	int32 Which = FMath::FRand() < Chance ? FMath::RandRange(1, 2) : 0;
	for (Which = FMath::Min(Which, Doors.Num() - 1); Which >= 0; --Which)
	{
		// a way in that a comrade watches already: another one, as long as there are tries left
		bool bWatched = false;
		for (TActorIterator<ABFBotController> It(GetWorld()); It && PostsLooked < 7; ++It)
		{
			bWatched |= BFVision::SideOf(It->GetPawn()) == EBFSide::Defense && It->Posts.ContainsByPredicate([&](const FPost& Other) { return BFBot::IsAt(Other.Watch, Steps[Doors[Which]], 200.0); });
		}
		if (bWatched)
		{
			continue;
		}
		FPost Post;
		if (FindPost(Operator, Steps, Doors[Which], Post))
		{
			// both in one room: going from one to the other must not mean crossing a corridor under fire
			if (!Posts.IsEmpty() && ABFMatchState::RoomAt(Post.Place + FVector(0.0, 0.0, 60.0)) != ABFMatchState::RoomAt(Posts[0].Place + FVector(0.0, 0.0, 60.0)))
			{
				return;
			}
			Posts.Add(Post);
			return;
		}
	}
}

bool ABFBotController::FindPost(const ABFCharacter* Operator, const TArray<FVector>& Steps, int32 Door, FPost& OutPost) const
{
	UBFNavGrid* Grid = UBFNavGrid::Get(this);
	const FVector Breast(0.0, 0.0, 115.0);
	const FName Room = ABFMatchState::RoomAt(Steps[Door - 1] + FVector(0.0, 0.0, 60.0));
	const FVector Floor = Steps[Door - 1];
	const FVector Watch = Steps[Door] + Breast;
	const FVector Beyond = Steps[FMath::Min(Door + 8, Steps.Num() - 1)] + Breast; // three metres behind the door
	FCollisionQueryParams Params(SCENE_QUERY_STAT(BFBotPost), false, Operator);
	TArray<FVector> Openings;
	for (TActorIterator<ABFDoor> It(GetWorld()); It; ++It)
	{
		Openings.Add(It->GetOpening());
		Params.AddIgnoredActor(*It); // the attackers will open it
	}
	const auto IsSeen = [&](const FVector& From, const FVector& To)
	{
		FHitResult Hit;
		return !GetWorld()->LineTraceSingleByChannel(Hit, From, To, ECC_Visibility, Params);
	};
	TArray<FVector> Taken;
	for (TActorIterator<ABFBotController> It(GetWorld()); It; ++It)
	{
		if (BFVision::SideOf(It->GetPawn()) == EBFSide::Defense)
		{
			for (const FPost& Post : It->Posts)
			{
				Taken.Add(Post.Place);
			}
		}
	}
	const float Turn = FMath::FRandRange(0.f, 15.f);
	float Best = -100.f;
	for (float Radius = 250.f; Radius < 1100.f; Radius += 120.f)
	{
		for (int32 Index = 0; Index < 24; ++Index)
		{
			const FVector Place = Floor + FRotator(0.f, Turn + 15.f * Index, 0.f).Vector() * Radius;
			if (ABFMatchState::RoomAt(Place + FVector(0.0, 0.0, 60.0)) != Room || !Grid->IsFree(Place))
			{
				continue;
			}
			const FVector Eye = Place + FVector(0.0, 0.0, 150.0);
			if (!IsSeen(Eye, Watch))
			{
				continue;
			}
			// not in a doorway nor in a narrow passage: nobody could go through any more, comrades included
			bool bInTheWay = Openings.ContainsByPredicate([&](const FVector& Opening) { return BFBot::IsAt(Place, Opening, 115.0); });
			for (int32 Side = 0; Side < 4 && !bInTheWay; ++Side)
			{
				const FVector Across = FRotator(0.f, 45.f * Side, 0.f).Vector() * 75.0;
				bInTheWay = !IsSeen(Eye, Eye + Across) && !IsSeen(Eye, Eye - Across);
			}
			if (bInTheWay)
			{
				continue;
			}
			// at the side of the door: who comes has to step in and turn to see it
			float Score = IsSeen(Eye, Beyond) ? 0.f : 2.f;
			// something in front of the legs
			const FVector Ahead = (Watch - Eye).GetSafeNormal2D();
			Score += IsSeen(Place + FVector(0.0, 0.0, 55.0), Place + FVector(0.0, 0.0, 55.0) + Ahead * 130.0) ? 0.f : 1.5f;
			// a wall behind the back, or at least on one side
			int32 Walls = 0;
			for (const float Yaw : { 90.f, 180.f, 270.f })
			{
				Walls += IsSeen(Eye, Eye + Ahead.RotateAngleAxis(Yaw, FVector::UpVector) * 140.0) ? 0 : 1;
			}
			Score += 0.7f * Walls;
			Score -= FMath::Abs(Radius - 600.f) / 400.f;
			// nor on the way everybody walks along
			for (int32 Step = FMath::Max(0, Door - 25); Step < Door; ++Step)
			{
				if (BFBot::IsAt(Place, Steps[Step], 70.0))
				{
					Score -= 2.f;
					break;
				}
			}
			for (const FVector& Other : Taken)
			{
				Score -= BFBot::IsAt(Place, Other, 220.0) ? 3.f : 0.f;
			}
			Score += FMath::FRandRange(0.f, 1.5f); // not the same corner every round
			if (Score > Best)
			{
				Best = Score;
				OutPost.Place = Place;
				OutPost.Watch = Watch;
			}
		}
	}
	return Best > -100.f;
}

bool ABFBotController::HoldPosts(ABFCharacter* Operator, const FVector& Eye, const FRotator& View, float DeltaSeconds)
{
	if (Posts.IsEmpty())
	{
		return false;
	}
	GuardIndex %= Posts.Num();
	const FPost Post = Posts[GuardIndex];
	if (GuardWait <= 0.f || !BFBot::IsAt(Operator->GetActorLocation(), Post.Place, 130.0)) // a fight has taken it away: back to it
	{
		if (WalkTowards(Operator, Post.Place, 35.f, DeltaSeconds))
		{
			GuardWait = 0.f;
			return true;
		}
		if (!BFBot::IsAt(Operator->GetActorLocation(), Post.Place, 90.0))
		{
			Posts.RemoveAt(GuardIndex); // it cannot get there
			return !Posts.IsEmpty();
		}
		GuardWait = FMath::FRandRange(14.f, 26.f) * (Temper == EBFBotTemper::Careful ? 1.8f : Temper == EBFBotTemper::Bold ? 0.8f : 1.2f);
		LookUntil = 0.f;
	}
	GuardWait -= DeltaSeconds;
	if (AlertLeft > 0.f)
	{
		GuardWait = FMath::Max(GuardWait, 1.f); // somebody is about: it stays where it is
	}
	if (GuardWait <= 0.f && Posts.Num() > 1)
	{
		GuardIndex = (GuardIndex + 1) % Posts.Num();
	}
	Crouch(Operator, Temper == EBFBotTemper::Careful);
	// the sight on the way in, a glance elsewhere every now and then
	if (bGlance)
	{
		Scan(View, DeltaSeconds);
		bGlance = LookPhase < LookUntil - 0.05f;
		return true;
	}
	LookPhase += DeltaSeconds;
	if (LookPhase > LookUntil)
	{
		LookUntil = LookPhase + FMath::FRandRange(3.f, 7.f);
		if (FMath::FRand() < 0.35f)
		{
			bGlance = true;
			LookUntil = 0.f; // it picks another side at once
			return true;
		}
	}
	bWatching = true;
	// the weapon already up, when there is somebody to wait for
	const ABFMatchState* Match = ABFMatchState::Get(this);
	Operator->SetAiming(Temper != EBFBotTemper::Bold && Match && Match->GetPhase() == EBFPhase::Action && FVector::Dist(Post.Watch, Eye) > 250.0);
	FRotator Wanted = (Post.Watch - Eye).Rotation();
	Wanted.Yaw += FMath::Sin(LookPhase * 0.7f) * 5.f;
	LookAround = static_cast<float>(Wanted.Yaw);
	TurnTo(Wanted, AlertLeft > 0.f ? 150.f : 95.f, DeltaSeconds);
	return true;
}

TArray<FVector> ABFBotController::ObjectivePlaces() const
{
	TArray<FVector> Places;
	const ABFMatchState* Match = ABFMatchState::Get(this);
	if (!Match)
	{
		return Places;
	}
	switch (Match->GetRules().Objective)
	{
	case EBFObjective::Hostage:
		if (const ABFHostage* Hostage = Match->GetHostage())
		{
			Places.Add(Hostage->GetActorLocation());
		}
		break;
	case EBFObjective::Area:
		// the middle of the room and four places around it, inside its walls
		for (const FName& Room : Match->GetObjectiveRooms())
		{
			const FBox Box = ABFMatchState::GetRoomBox(Room).ExpandBy(FVector(-90.f, -90.f, 0.f));
			const FVector Centre = ABFMatchState::GetRoomMiddle(Room, 90.f);
			const FVector Half = Box.GetExtent() * FVector(0.6f, 0.6f, 0.f);
			Places.Add(Centre);
			for (const FVector& Way : { FVector(1.f, 1.f, 0.f), FVector(-1.f, 1.f, 0.f), FVector(1.f, -1.f, 0.f), FVector(-1.f, -1.f, 0.f) })
			{
				if (ABFMatchState::RoomAt(Centre + Half * Way) == Room) // rooms are not all square
				{
					Places.Add(Centre + Half * Way);
				}
			}
		}
		break;
	default:
		for (const ABFBomb* Bomb : Match->GetSiteBombs())
		{
			Places.Add(Bomb->GetActorLocation());
		}
		break;
	}
	return Places;
}

FVector ABFBotController::WallPlace(const ABFWall* Wall) const
{
	const ABFMatchState* Match = ABFMatchState::Get(this);
	if (Wall->IsFlat())
	{
		// under it, or on the floor beside it when the objective is the room above; a step aside, the eyes on it
		const FVector Middle = Wall->GetMiddle();
		const FVector Aside = (WhereNow() - Middle).GetSafeNormal2D();
		const bool bAbove = !Wall->RoomFront.IsNone() && Match && Match->GetObjectiveRooms().Contains(Wall->RoomFront);
		return Middle + (Aside.IsNearlyZero() ? FVector(1.0, 0.0, 0.0) : Aside) * (bAbove ? 100.0 : 60.0) + FVector(0.0, 0.0, bAbove ? 60.0 : -190.0);
	}
	// a way in from outside is closed from inside
	const bool bFront = Wall->RoomBack.IsNone() || (Match && Match->GetObjectiveRooms().Contains(Wall->RoomFront));
	return Wall->FromWall(FVector2f(Wall->Width * 0.5f, 0.f), bFront ? 72.f : -72.f);
}

ABFWall* ABFBotController::ChooseWall(const ABFCharacter* Operator)
{
	const ABFMatchState* Match = ABFMatchState::Get(this);
	const TArray<FName> Rooms = Match && Match->GetSite() != INDEX_NONE ? Match->GetObjectiveRooms() : TArray<FName>();
	if (Rooms.IsEmpty() || Rooms.Num() >= ABFMatchState::GetRooms().Num())
	{
		return nullptr;
	}
	if (ABFWall* Current = Cast<ABFWall>(Job.Get()); Current && !(Current->IsBarricade() && !Current->IsGone()) && Current->CanInteract(Operator))
	{
		return Current;
	}
	ABFWall* Best = nullptr;
	double BestDistance = UE_BIG_NUMBER;
	for (TActorIterator<ABFWall> It(GetWorld()); It; ++It)
	{
		ABFWall* Wall = *It;
		// a wall between the objective and the rest of the house: one side in it, the other not
		const bool bFront = Rooms.Contains(Wall->RoomFront);
		const bool bBack = Rooms.Contains(Wall->RoomBack);
		if (bFront == bBack || Skipped.Contains(Wall) || (Wall->IsBarricade() && !Wall->IsGone()) || !Wall->CanInteract(Operator))
		{
			continue;
		}
		bool bTaken = false;
		for (TActorIterator<ABFBotController> Other(GetWorld()); Other && !bTaken; ++Other)
		{
			bTaken = *Other != this && Other->Job.Get() == Wall;
		}
		const double Distance = FVector::Dist(WallPlace(Wall), Operator->GetActorLocation());
		if (!bTaken && Distance < BestDistance)
		{
			Best = Wall;
			BestDistance = Distance;
		}
	}
	return Best;
}

bool ABFBotController::PlayObjective(ABFCharacter* Operator, const FVector& Eye, const FRotator& View, float DeltaSeconds)
{
	ABFMatchState* Match = ABFMatchState::Get(this);
	const ABFPlayerState* Who = GetPlayerState<ABFPlayerState>();
	if (!bPlaysObjective || !Match || !Who || Match->GetPhase() == EBFPhase::Free)
	{
		return false;
	}
	if (Match->GetRules().IsDeathmatch())
	{
		return false; // no objective: hunting along the routes
	}
	const EBFPhase Phase = Match->GetPhase();
	const float ActionSeconds = Match->GetRules().ActionSeconds;
	ABFDefuser* Defuser = Match->GetDefuser();
	const bool bPlanted = Phase == EBFPhase::Planted && Defuser && Defuser->GetState() == EBFDefuserState::Planted;
	TArray<FVector> Places;

	if (Who->GetSide() == EBFSide::Defense)
	{
		if (bPlanted && GoAndWork(Operator, Eye, Defuser->GetActorLocation(), 110.f, Defuser, DeltaSeconds))
		{
			return true; // everybody to the device: the first one there switches it off
		}
		const bool bEarly = Phase == EBFPhase::Droning || (Phase == EBFPhase::Action && Match->GetTimeLeft() > ActionSeconds - 20.f);
		if (bEarly)
		{
			if (ABFWall* Wall = ChooseWall(Operator); Wall && GoAndWork(Operator, Eye, WallPlace(Wall), 26.f, Wall, DeltaSeconds))
			{
				return true;
			}
		}
		Job = nullptr;
		// the hostage taken away: after them
		const ABFHostage* Hostage = Match->GetHostage();
		if (Hostage && Hostage->IsAlive() && Hostage->GetEscort() && Phase == EBFPhase::Action)
		{
			Places.Add(Hostage->GetActorLocation());
			return Guard(Operator, Places, 160.f, View, DeltaSeconds);
		}
		// a corner from which the ways to the objective are seen
		PlanPosts(Operator);
		if (HoldPosts(Operator, Eye, View, DeltaSeconds))
		{
			return true;
		}
		// the objective: its bombs, the hostage or the middle of the room, and the room it came in from
		Places = ObjectivePlaces();
		Places.Add(Home);
		return Guard(Operator, Places, 90.f, View, DeltaSeconds);
	}

	if (bPlanted)
	{
		Job = nullptr;
		Places.Add(Defuser->GetActorLocation()); // around it, at a few steps
		return Guard(Operator, Places, 230.f, View, DeltaSeconds);
	}
	if (Phase != EBFPhase::Action)
	{
		return false;
	}
	const bool bToSite = Match->GetTimeLeft() < ActionSeconds - PlantDelay;
	if (ABFHostage* Hostage = Match->GetHostage(); Hostage && Hostage->IsAlive())
	{
		// with the hostage: out of the house, the way it came in
		if (Hostage->GetEscort() == Operator)
		{
			Job = nullptr;
			if (!WalkTowards(Operator, Home, 60.f, DeltaSeconds))
			{
				Scan(View, DeltaSeconds);
			}
			return true;
		}
		if (!bToSite)
		{
			return false;
		}
		// the nearest attacker standing goes to take them; the others cover them
		bool bNearest = !Hostage->GetEscort();
		for (TActorIterator<ABFCharacter> It(GetWorld()); It && bNearest; ++It)
		{
			bNearest = *It == Operator || It->IsDown() || It->GetSide() != EBFSide::Attack
				|| FVector::Dist(It->GetActorLocation(), Hostage->GetActorLocation()) >= FVector::Dist(Operator->GetActorLocation(), Hostage->GetActorLocation());
		}
		if (bNearest && !Skipped.Contains(Hostage) && GoAndWork(Operator, Eye, Hostage->GetActorLocation(), 120.f, Hostage, DeltaSeconds))
		{
			return true;
		}
		Places.Add(Hostage->GetActorLocation());
		return Guard(Operator, Places, 240.f, View, DeltaSeconds);
	}
	if (Match->GetRules().Objective == EBFObjective::Area)
	{
		if (!bToSite)
		{
			return false;
		}
		// into the room, spread over it, and stay there
		Places = ObjectivePlaces();
		return Guard(Operator, Places, 110.f, View, DeltaSeconds);
	}
	if (Who->CarriesDefuser())
	{
		if (!bToSite)
		{
			return false; // its route first
		}
		ABFBomb* Nearest = nullptr;
		for (ABFBomb* Bomb : Match->GetSiteBombs())
		{
			if (Bomb->CanInteract(Operator) && !Skipped.Contains(Bomb)
				&& (!Nearest || FVector::Dist(Bomb->GetActorLocation(), Eye) < FVector::Dist(Nearest->GetActorLocation(), Eye)))
			{
				Nearest = Bomb;
			}
		}
		if (!Nearest)
		{
			Skipped.Reset(); // both given up: from the beginning, there is nothing better to do with it
		}
		return Nearest && GoAndWork(Operator, Eye, Nearest->GetActorLocation(), 105.f, Nearest, DeltaSeconds);
	}
	if (Defuser && Defuser->GetState() == EBFDefuserState::Dropped)
	{
		// the nearest attacker picks it up, walking over it
		const FVector Where = Defuser->GetActorLocation();
		bool bNearest = true;
		for (TActorIterator<ABFCharacter> It(GetWorld()); It && bNearest; ++It)
		{
			bNearest = *It == Operator || It->IsDown() || It->GetSide() != EBFSide::Attack
				|| FVector::Dist(It->GetActorLocation(), Where) >= FVector::Dist(Operator->GetActorLocation(), Where);
		}
		if (bNearest)
		{
			if (!WalkTowards(Operator, Where, 40.f, DeltaSeconds))
			{
				Scan(View, DeltaSeconds);
			}
			return true;
		}
	}
	if (!bToSite)
	{
		return false;
	}
	// the defuser is on its way: to the site as well, to cover it
	for (const ABFBomb* Bomb : Match->GetSiteBombs())
	{
		Places.Add(Bomb->GetActorLocation());
	}
	return Guard(Operator, Places, 260.f, View, DeltaSeconds);
}

bool ABFBotController::Identify(AActor* Found, EBFSide Side, float& Time, float Needed, float DeltaSeconds)
{
	Time = Found ? Time + DeltaSeconds : 0.f;
	if (!Found || Time < Needed)
	{
		return false;
	}
	Time = 0.f;
	if (ABFMatchState* Match = ABFMatchState::Get(this))
	{
		Match->Mark(Found, Side);
	}
	const APawn* Seen = Cast<APawn>(Found);
	if (ABFPlayerController* Person = Seen ? Cast<ABFPlayerController>(Seen->GetController()) : nullptr)
	{
		Person->Client_Identified();
	}
	return true;
}

void ABFBotController::DriveDrone(ABFDrone* Drone, float DeltaSeconds)
{
	const EBFSide Side = BFVision::SideOf(Drone);
	const FTransform Eye = Drone->GetEyeTransform();
	ScanPause -= DeltaSeconds;
	AActor* Found = ScanPause <= 0.f ? BFVision::FindEnemy(GetWorld(), Eye, Side, 32.f, 1500.f, Drone, true, false) : nullptr;
	if (Identify(Found, Side, ScanTime, 1.3f, DeltaSeconds))
	{
		ScanPause = FMath::FRandRange(6.f, 10.f);
	}
	if (Found)
	{
		// it stops and keeps the enemy in the middle while it reports the position
		const FVector Middle = Found->GetActorLocation() + FVector(0.f, 0.f, Found->GetSimpleCollisionHalfHeight() * 0.3f);
		TurnTo((Middle - Eye.GetLocation()).Rotation(), 120.f, DeltaSeconds);
		return;
	}
	const FVector Way = FollowRoute(Drone->GetActorLocation(), 18.f, DeltaSeconds);
	LookPhase += DeltaSeconds;
	if (Way.IsNearlyZero())
	{
		const float Turn = FMath::Sin(LookPhase * 0.5f) < 0.f ? -60.f : 60.f;
		TurnTo(FRotator(8.f, GetControlRotation().Yaw + Turn * DeltaSeconds, 0.f), 70.f, DeltaSeconds);
		return;
	}
	const FRotator Ahead = Way.Rotation();
	TurnTo(FRotator(4.f, Ahead.Yaw, 0.f), 190.f, DeltaSeconds);
	if (FMath::Abs(FRotator::NormalizeAxis(Ahead.Yaw - GetControlRotation().Yaw)) < 40.f)
	{
		Drone->AddMovementInput(Way, 0.85f);
	}
}

// ---------------------------------------------------------------------------------------------
// cameras
// ---------------------------------------------------------------------------------------------
void ABFBotController::StopWatching()
{
	if (ABFSecurityCamera* Camera = Watched.Get())
	{
		Camera->AddWatcher(-1);
	}
	Watched = nullptr;
}

void ABFBotController::WatchCameras(float DeltaSeconds)
{
	// one defender for all of them, and only while there is somebody to look for and no fight to look after
	const ABFPlayerState* Who = GetPlayerState<ABFPlayerState>();
	const ABFMatchState* Match = ABFMatchState::Get(this);
	if (!Who || Who->GetSide() != EBFSide::Defense || !Match || Match->GetPhase() != EBFPhase::Action || Enemy.IsValid())
	{
		StopWatching();
		return;
	}
	for (TActorIterator<ABFBotController> It(GetWorld()); It; ++It)
	{
		const ABFCharacter* Other = Cast<ABFCharacter>(It->GetPawn());
		if (*It != this && It->Watched.IsValid() && Other && !Other->IsDown())
		{
			return;
		}
	}

	WatchLeft -= DeltaSeconds;
	ABFSecurityCamera* Camera = Watched.Get();
	if (!Camera || Camera->IsBroken() || WatchLeft <= 0.f)
	{
		StopWatching();
		TArray<ABFSecurityCamera*> Working;
		for (TActorIterator<ABFSecurityCamera> It(GetWorld()); It; ++It)
		{
			if (!It->IsBroken())
			{
				Working.Add(*It);
			}
		}
		if (Working.IsEmpty())
		{
			return;
		}
		Working.Sort([](const ABFSecurityCamera& A, const ABFSecurityCamera& B) { return A.Order < B.Order; });
		Camera = Working[NextCamera++ % Working.Num()];
		Camera->AddWatcher(1);
		Watched = Camera;
		WatchLeft = FMath::FRandRange(8.f, 13.f);
		WatchPhase = 0.f;
		WatchScan = 0.f;
	}

	WatchPause -= DeltaSeconds;
	const FTransform Eye = Camera->GetEyeTransform();
	AActor* Found = WatchPause <= 0.f ? BFVision::FindEnemy(GetWorld(), Eye, EBFSide::Defense, 30.f, 3000.f, Camera, true, false) : nullptr;
	if (Identify(Found, EBFSide::Defense, WatchScan, 1.4f, DeltaSeconds))
	{
		WatchPause = FMath::FRandRange(5.f, 8.f);
		NoteIdentified(Found->GetActorLocation());
	}
	if (Found)
	{
		// the camera follows them
		const FRotator Off = (Found->GetActorLocation() - Eye.GetLocation()).Rotation() - Eye.Rotator();
		const float Step = 45.f * DeltaSeconds;
		Camera->Turn(FMath::Clamp(static_cast<float>(FRotator::NormalizeAxis(Off.Yaw)), -Step, Step), FMath::Clamp(static_cast<float>(FRotator::NormalizeAxis(Off.Pitch)), -Step, Step));
		WatchLeft = FMath::Max(WatchLeft, 2.f);
		return;
	}
	WatchPhase += DeltaSeconds;
	Camera->Turn(FMath::Cos(WatchPhase * 0.8f) * 22.f * DeltaSeconds, 0.f); // slowly from one side to the other
}
