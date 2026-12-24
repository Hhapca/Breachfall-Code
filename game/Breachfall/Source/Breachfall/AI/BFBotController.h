#pragma once

#include "CoreMinimal.h"
#include "AI/BFBotSkill.h"
#include "Game/BFMatchTypes.h"
#include "GameFramework/Controller.h"
#include "BFBotController.generated.h"

class ABFCharacter;
class ABFDrone;
class ABFRoute;
class ABFSecurityCamera;
class ABFWall;

/**
 * Drives an operator, or a drone during the drone phase, when there is no person for them. It walks its route, watches
 * the ways into a room, turns to what it hears (shots, and the steps of whoever does not walk slowly), and fights with
 * the limits of a person (FBFBotSkill): it has to notice somebody, bring the sight up and settle the aim, it is fooled
 * by who changes direction, and never shoots through a teammate. In a fight it moves from side to side between bursts,
 * crouches, falls back behind something to reload or when badly hurt, holds the angle where somebody has slipped away
 * and then, by temper, goes to look. Only some of a side shoot at the same person at once. With a drone it looks for the
 * enemy and identifies them. The first
 * defender also keeps an eye on the cameras, one at a time: the one with the red light on is the one that is watching.
 * It plays the round too: the defenders reinforce the walls of their site in the drones' minute, then hold the site;
 * the attacker with the defuser takes it to a bomb of the site after a while, the other follows; a dropped defuser is
 * picked up; a planted one is guarded by the attack and switched off by the defence. Operators walk along the ways of
 * the walking map (UBFNavGrid); drones keep to the straight lines of their routes.
 */
UCLASS()
class BREACHFALL_API ABFBotController : public AController
{
	GENERATED_BODY()

public:
	ABFBotController();

	virtual void PostInitializeComponents() override;
	virtual void OnPossess(APawn* InPawn) override;
	virtual void OnUnPossess() override;
	virtual void Tick(float DeltaSeconds) override;

	/** A drone or a camera of the enemy has just identified this operator: they look for it. */
	void NoteIdentified(const FVector& From);

	/** Everybody of the other side who is close enough hears a shot and turns to it. */
	static void HearShot(const UWorld* World, const FVector& Where, EBFSide Shooter);

	/** Whoever of the other side is near hears somebody who walks upright or runs; a wall in between muffles it. */
	static void HearStep(const UWorld* World, const FVector& Where, EBFSide Walker, float Volume);
	/** It has been hit from there; a bullet has gone past its head (0 to 1, how close). */
	void NoteHurt(const FVector& From);
	void NoteBullet(float Strength);

	/** The comrades close enough look where one of them has pointed, unless they have something better to look at. */
	static void HearCall(const UWorld* World, const FVector& Where, EBFSide Side);

	/** 0 to 1: how quick and how sure it is; a ranked match takes it from the player's rank. */
	void SetSkill(float NewSkill);
	float GetSkill() const { return Skill; }
	const FBFBotSkill& GetLevel() const { return Level; }
	/** Who it is fighting, if anybody; whether it is one of those shooting at them. */
	AActor* GetEnemy() const { return Enemy.Get(); }
	bool IsShooting() const { return bShooting; }
	bool IsFallingBack() const { return bToCover; }
	/** It has heard something and is looking that way. */
	bool IsListening() const { return CuriousLeft > 0.f; }
	EBFBotTemper Temper = EBFBotTemper::Steady;
	/** It is on its way in with the rope. */
	bool IsRoping() const { return RopeStep != ERopeStep::None; }
	/** The tests: this way in, now. */
	void TakeRopeWay(ABFWall* Goal);
	/** The wall, bomb or defuser it is busy with, if any. */
	AActor* GetJob() const { return Job.Get(); }
	/** What it is doing and what it waits for, in a line: for the tests. */
	FString Describe() const;
	/** Where it is walking to. */
	const FVector& GetPathGoal() const { return PathGoal; }

	/** Whether it plays the round (reinforces, plants, switches off) or only walks its route, as the map's tests want. */
	UPROPERTY(EditAnywhere, Category = "Bot") bool bPlaysObjective = true;
	/** Seconds of the action the attacker with the defuser spends on its route before it goes to the site. */
	UPROPERTY(EditAnywhere, Category = "Bot") float PlantAfter = 35.f;
	/** How many attackers in a hundred go in by a window or a hatch. */
	UPROPERTY(EditAnywhere, Category = "Bot") float RopeChance = 35.f;

	// ---- tuning ----
	/** Its pace (cm/s): on its round, near the enemy, with something urgent to do. */
	UPROPERTY(EditAnywhere, Category = "Bot") float RoundPace = 235.f;
	UPROPERTY(EditAnywhere, Category = "Bot") float QuietPace = 160.f;
	UPROPERTY(EditAnywhere, Category = "Bot") float HurriedPace = 400.f;
	/** Half of the cone it sees (degrees), and how far (cm). */
	UPROPERTY(EditAnywhere, Category = "Bot") float SightAngle = 58.f;
	UPROPERTY(EditAnywhere, Category = "Bot") float SightRange = 2600.f;

private:
	void DriveOperator(ABFCharacter* Operator, float DeltaSeconds);
	/** An enemy in sight: the aim, the bursts, the feet. */
	void Fight(ABFCharacter* Operator, AActor* Target, const FVector& Eye, float DeltaSeconds);
	void MoveInFight(ABFCharacter* Operator, const AActor* Target, float Distance, float DeltaSeconds);
	/** Where the aim goes now: at the target as it is understood, with the error of the moment. */
	FVector AimAt(const ABFCharacter* Operator, const AActor* Target, const FVector& Eye, float DeltaSeconds);
	/** Not everybody at once on the same person. */
	bool MayShootAt(const AActor* Target) const;
	/** The nearest place out of sight of somebody who stands there. */
	bool FindCover(const ABFCharacter* Operator, const FVector& Threat, FVector& OutPlace);
	/** On the way to cover, or behind it: true while that is what it does. */
	bool StayInCover(ABFCharacter* Operator, const FVector& Eye, float DeltaSeconds);
	/** After somebody who has slipped out of sight, or towards a noise. */
	bool Hunt(ABFCharacter* Operator, const FVector& Eye, const FRotator& View, float DeltaSeconds);
	/** Whether the round lets it leave what it is doing to go there. */
	bool MayHunt(const ABFCharacter* Operator, const FVector& Where) const;
	float PaceNow() const;
	static void Crouch(ABFCharacter* Operator, bool bDown);
	/** The work of the round; true when it has decided what the operator does this frame. */
	bool PlayObjective(ABFCharacter* Operator, const FVector& Eye, const FRotator& View, float DeltaSeconds);
	/** One frame on the way to a place along the walking map; false once there, or as close as the map lets it get. */
	bool WalkTowards(ABFCharacter* Operator, const FVector& Place, float Near, float DeltaSeconds);
	/** Walks to a place, then faces the target and holds the key on it; false when it gives that job up. */
	bool GoAndWork(ABFCharacter* Operator, const FVector& Eye, const FVector& Place, float Near, AActor* Target, float DeltaSeconds);
	/** Goes from one of these places to another, and looks around at each. */
	bool Guard(ABFCharacter* Operator, const TArray<FVector>& Places, float Near, const FRotator& View, float DeltaSeconds);
	/** The eyes go over the room while it stands. */
	void Scan(const FRotator& View, float DeltaSeconds);
	/** The wall of the site it reinforces next, not one another bot is on. */
	ABFWall* ChooseWall(const ABFCharacter* Operator);
	/** Where it stands to reinforce a wall: in front of it, on the side of the site. */
	FVector WallPlace(const ABFWall* Wall) const;
	/** Pressed against a comrade or a corner for a moment: a step back and aside, each their own, and then on. */
	FVector Loosen(const FVector& Way, float DeltaSeconds);
	FVector RoamGoal = FVector::ZeroVector;
	int32 RoamHole = INDEX_NONE;
	bool bRoaming = false;
	bool bRoamStraight = false;
	FVector LooseWay = FVector::ZeroVector;
	float LooseLeft = 0.f;
	float PressedTime = 0.f;
	/** The direction to walk in now on the way to a place. */
	FVector Steer(const FVector& From, const FVector& Goal);
	bool IsTeammateInLine(const ABFCharacter* Operator, const FVector& Eye, const FVector& Aim) const;
	void ApplySkill();
	void DriveDrone(ABFDrone* Drone, float DeltaSeconds);
	void WatchCameras(float DeltaSeconds);
	void StopWatching();
	/** Keeps an enemy in sight through a device; true once they have been identified. */
	bool Identify(AActor* Found, EBFSide Side, float& Time, float Needed, float DeltaSeconds);
	/** The direction to walk in to reach the current point of the route, or zero while waiting there. */
	/** On a map without routes: from room to room; a drone goes in by one of the openings made for it. */
	FVector Roam(const FVector& From, float Arrived, float DeltaSeconds);
	FVector FollowRoute(const FVector& From, float Arrived, float DeltaSeconds);
	void TurnTo(const FRotator& Wanted, float DegreesPerSecond, float DeltaSeconds);
	void LookForEnemies(float DeltaSeconds);
	/** Tells the comrades where an enemy has just been seen; not one voice over the other. */
	void CallOut(const AActor* Seen);
	/** An enemy on the floor in sight: finished off when nobody on their feet is there to fight. */
	AActor* FindDownedEnemy(const FVector& Eye, const FRotator& View) const;
	/** The nearest comrade on the floor it can still get to in time, or null. */
	ABFCharacter* FindMateToHelp(const ABFCharacter* Operator) const;
	// ---- in from outside: a window or a hatch, with the rope ----
	enum class ERopeStep : uint8 { None, ToWall, Climb, Roof, Leave, ToHatch };
	/** Whether this attacker goes in that way, decided once when the action starts. */
	void PlanRope(const ABFCharacter* Operator);
	FVector WhereNow() const;
	/** One frame of that plan; false when there is none. */
	bool FollowRope(ABFCharacter* Operator, const FVector& Eye, float DeltaSeconds);
	/** The same with a hatch between two storeys: to it by the stairs, through it from above. */
	bool FollowHatch(ABFCharacter* Operator, ABFWall* Hatch, const FVector& Eye, float DeltaSeconds);
	/** Standing on the floor or the roof of a hatch: to it, blows until it gives way, and down. */
	void OpenHatch(ABFCharacter* Operator, const ABFWall* Hatch, const FVector& Eye, float DeltaSeconds);
	ERopeStep RopeStep = ERopeStep::None;
	bool bRopeThought = false;
	/** The window (its boards) or the hatch, and the wall it climbs. */
	TWeakObjectPtr<ABFWall> RopeGoal;
	TWeakObjectPtr<class ABFRopeWall> RopeWall;
	float RopeTime = 0.f;
	float RopeWait = 0.f;
	/** Opens the door it has walked into, breaks down the boards, or takes them away if they are its own side's. */
	void OpenDoorAhead(ABFCharacter* Operator, const FVector& Way);

	UPROPERTY() TObjectPtr<const ABFRoute> Route;
	TWeakObjectPtr<AActor> Enemy;
	float Skill = 0.45f;
	FBFBotSkill Level;

	/** The way it walks now, and where to. */
	TArray<FVector> Path;
	int32 PathPoint = 0;
	FVector PathGoal = FVector(UE_BIG_NUMBER);
	double NextPath = 0.0;
	/** The round's work: what it is busy with, since when, and what it has given up. */
	TWeakObjectPtr<AActor> Job;
	float JobTime = 0.f;
	/** Seconds the work may take, the walk to it included: by how far it is. */
	float JobLimit = 35.f;
	TArray<TWeakObjectPtr<AActor>> Skipped;
	/** Where it came in (a defender: its room of the site), and the places it keeps watch from. */
	FVector Home = FVector::ZeroVector;
	/** Where the objective of the round is: its bombs, the hostage, the room of the area (inside it, spread). */
	TArray<FVector> ObjectivePlaces() const;
	int32 GuardIndex = 0;
	float GuardWait = 0.f;
	/** A corner to hold: where to stand, and the way in to keep the sight on. */
	struct FPost
	{
		FVector Place = FVector::ZeroVector;
		FVector Watch = FVector::ZeroVector;
	};
	/** Looks for one more place this defender holds in this round: at the side of a way the attackers can come by. One way
	 *  for each call, one bot for each frame. */
	void PlanPosts(const ABFCharacter* Operator);
	bool FindPost(const ABFCharacter* Operator, const TArray<FVector>& Steps, int32 Door, FPost& OutPost) const;
	/** At its posts, one after the other; false when it has none. */
	bool HoldPosts(ABFCharacter* Operator, const FVector& Eye, const FRotator& View, float DeltaSeconds);
	TArray<FPost> Posts;
	int32 PostsLooked = 0;
	bool bGlance = false;
	/** The sight is on the way in it holds: who comes through there is expected. */
	bool bWatching = false;
	/** This round's wait before the defuser goes to the site. */
	float PlantDelay = 35.f;

	int32 Point = 0;
	float WaitLeft = 0.f;
	float StuckTime = 0.f;
	FVector LastPlace = FVector::ZeroVector;

	float SightTimer = 0.f;
	float SeenTime = 0.f;
	float LostTime = 1000.f;
	double NextCall = 0.0;
	FVector LastKnown = FVector::ZeroVector;
	/** Something to look at for a moment: a noise, the drone that saw it. */
	FVector Curious = FVector::ZeroVector;
	float CuriousLeft = 0.f;

	/** Somebody it has half seen, and how much (1: noticed). */
	TWeakObjectPtr<AActor> Suspect;
	float Notice = 0.f;
	/** Seconds it stays on the watch after a fight, a wound or a shot. */
	float AlertLeft = 0.f;
	double NextNoise = 0.0;

	float BurstLeft = 0.f;
	float PauseLeft = 0.f;
	float NextPull = 0.f;
	bool bShooting = false;
	float ShootingAge = 0.f;
	/** The error of the aim now, and the one it drifts to. */
	FVector2D AimError = FVector2D::ZeroVector;
	FVector2D AimDrift = FVector2D::ZeroVector;
	float AimErrorTimer = 0.f;
	/** How long the aim has been settling: a wound or a bullet close by takes some of it away. */
	float SettledTime = 0.f;
	/** How it believes the target is moving. */
	FVector BelievedVelocity = FVector::ZeroVector;

	/** The feet in a fight: which way, until when. */
	FVector StepWay = FVector::ZeroVector;
	float StepLeft = 0.f;
	float CrouchLeft = 0.f;

	/** Falling back: where, how long to stay there, once for each fight. */
	bool bToCover = false;
	bool bCoverUsed = false;
	FVector Cover = FVector::ZeroVector;
	float CoverLeft = 0.f;
	float NextCover = 0.f;

	/** Holding the angle where somebody has gone out of sight; then going there. */
	float HoldLeft = 0.f;
	float HuntLeft = 0.f;
	FVector HuntPlace = FVector::ZeroVector;
	float LookAround = 0.f;
	float LookPhase = 0.f;
	float LookUntil = 0.f;
	float LookNext = 0.f;
	float ScanTime = 0.f;
	float ScanPause = 0.f;

	/** The camera it is looking through. */
	TWeakObjectPtr<ABFSecurityCamera> Watched;
	int32 NextCamera = 0;
	float WatchLeft = 0.f;
	float WatchPhase = 0.f;
	float WatchScan = 0.f;
	float WatchPause = 0.f;
};
