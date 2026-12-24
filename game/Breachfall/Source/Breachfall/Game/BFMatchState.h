#pragma once

#include "CoreMinimal.h"
#include "Game/BFMatchTypes.h"
#include "GameFramework/GameStateBase.h"
#include "BFMatchState.generated.h"

class ABFBomb;
class ABFDefuser;
class ABFHostage;

/**
 * What everybody knows about the match: the round and its phase with the clock, the score of the two teams and the
 * rounds played, the objective, the kill feed, and the enemies each side has identified. Written by the server
 * (ABFGameMode), read by the displays.
 *
 * The two teams keep their number for the whole match (team 0 is the player's); the side they play changes.
 */
UCLASS()
class BREACHFALL_API ABFMatchState : public AGameStateBase
{
	GENERATED_BODY()

public:
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	static ABFMatchState* Get(const UObject* WorldContext);

	EBFPhase GetPhase() const { return Phase; }
	/** How the last round ended (for the side that won it). */
	EBFResult GetResult() const { return Result; }
	EBFRoundEnd GetRoundEnd() const { return RoundEnd; }
	EBFMode GetMode() const { return Rules.Mode; }
	bool IsRanked() const { return Rules.IsRanked(); }
	const FBFRules& GetRules() const { return Rules; }
	/** The round being played, from 1. */
	int32 GetRound() const { return Round; }
	int32 GetScore(int32 Team) const { return Team == 0 ? Score0 : Score1; }
	const TArray<FBFRoundRecord>& GetHistory() const { return History; }
	/** The team that attacks in this round. */
	int32 GetAttackTeam() const { return AttackTeam; }
	EBFSide GetSideOfTeam(int32 Team) const;
	/** The team that won the match; -1 while it goes on. */
	int32 GetMatchWinner() const { return MatchWinner; }
	bool IsOvertime() const { return Rules.IsOvertime(Round); }

	/** Seconds left in the phase (0 when it has no clock). */
	float GetTimeLeft() const;
	/** Seconds the phase lasts in all. */
	float GetPhaseLength() const { return PhaseLength; }

	/** Server: starts a phase that lasts Seconds (0: no clock). */
	void StartPhase(EBFPhase NewPhase, float Seconds);
	/** Server: moves the end of the phase. */
	void SetTimeLeft(float Seconds);
	/** Server: the round is over; with bMatchOver the match ends with it. */
	void FinishRound(EBFSide Winner, EBFRoundEnd Why, bool bMatchOver);
	/** The round ended because the time was over, not because a side was out. */
	bool EndedByTime() const { return RoundEnd == EBFRoundEnd::TimeUp; }

	/** Server: a new round. */
	void BeginRound(int32 NewRound, int32 NewAttackTeam);
	void SetRules(const FBFRules& NewRules) { Rules = NewRules; }
	/** Server, deathmatch: a kill for a team (the score counts kills, not rounds). */
	void AddKillPoint(int32 Team);

	// ---- the objective ----
	/** The site the defenders chose: two bombs in two rooms side by side. INDEX_NONE while nobody has chosen. */
	int32 GetSite() const { return Site; }
	void SetSite(int32 NewSite) { Site = NewSite; }
	/** The two bombs of the site (A, B), found in the map by their room. */
	TArray<ABFBomb*> GetSiteBombs() const;
	/** The attackers have seen a bomb of the site: they know where to go. */
	bool IsSiteFound() const { return bSiteFound; }
	void SetSiteFound() { bSiteFound = true; }
	ABFDefuser* GetDefuser() const { return Defuser; }
	void SetDefuser(ABFDefuser* NewDefuser) { Defuser = NewDefuser; }
	/** Area: how far the attackers have taken the room (0..1), and whether a defender is in it with them. */
	float GetAreaProgress() const { return AreaProgress; }
	bool IsAreaContested() const { return bAreaContested; }
	void SetArea(float Progress, bool bContested) { AreaProgress = Progress; bAreaContested = bContested; }
	/** Hostage: the one of this round (none in the other objectives). */
	ABFHostage* GetHostage() const { return Hostage; }
	void SetHostage(ABFHostage* NewHostage) { Hostage = NewHostage; }
	/** Out of the house, a few steps past its walls: where the hostage is safe. */
	static bool IsOutOfHouse(const FVector& Where);
	virtual void PostInitializeComponents() override;
	/** Reinforcements the defenders still have. */
	int32 GetReinforcements() const { return Reinforcements; }
	void SetReinforcements(int32 Count) { Reinforcements = Count; }
	/** The team has won a round defending this site: it cannot choose it again until it has won on all of them. */
	bool IsSiteClosed(int32 Team, int32 Which) const;
	void CloseSite(int32 Team, int32 Which);

	// ---- operators out of the choice ----
	/** One against one: the team won a round with this operator and cannot play it again. */
	bool IsOperatorSpent(int32 Team, FName Callsign) const;
	void SpendOperator(int32 Team, FName Callsign);
	/** Banned before the first round: nobody plays it in this match. */
	bool IsOperatorBanned(FName Callsign) const;
	void BanOperator(FName Callsign) { Banned.AddUnique(Callsign); }
	const TArray<FName>& GetBanned() const { return Banned; }
	/** The vote of a team in the ban phase (None: no ban), and whether the team has confirmed it. */
	FName GetBanVote(int32 Team) const { return Team == 0 ? BanVote0 : BanVote1; }
	bool IsBanLocked(int32 Team) const { return (BanLocked & (1 << FMath::Clamp(Team, 0, 1))) != 0; }
	void SetBanVote(int32 Team, FName Callsign, bool bLock);
	/** The side a team bans from: the one the other team plays in the first round, the first it will face. */
	EBFSide GetBanSide(int32 Team) const { return GetSideOfTeam(1 - Team); }
	/** The team can play this operator: neither banned nor spent (a recruit always). */
	bool IsOperatorAvailable(int32 Team, FName Callsign) const;

	// ---- the kill feed ----
	void AddFeed(const FBFFeedLine& Line);
	const TArray<FBFFeedLine>& GetFeed() const { return Feed; }

	/** Server: the side sees this enemy's position for MarkSeconds (identifying it again moves the mark). */
	void Mark(AActor* Target, EBFSide SeenBy);
	void Unmark(const AActor* Target);
	void ClearMarks() { Marks.Reset(); }

	// ---- what the comrades say to each other ----
	/** Server: a place pointed out; each operator has one at a time. Phrase: INDEX_NONE for none. */
	void AddPing(EBFSide Side, FName By, const FVector& Where, int32 Phrase = INDEX_NONE);
	/** Server: a phrase of the wheel. */
	void AddCall(EBFSide Side, FName By, int32 Phrase);
	/** The ones a side can see now, oldest first. */
	TArray<FBFPing> GetPings(EBFSide Side) const;
	TArray<FBFCall> GetCalls(EBFSide Side) const;

	static constexpr float PingSeconds = 7.f;
	static constexpr float CallSeconds = 5.f;

	/** The marks a side can see now. */
	TArray<FBFMark> GetMarks(EBFSide Side) const;

	/** How long an identified enemy stays on the display. */
	static constexpr float MarkSeconds = 5.f;

	/** On every machine, when the phase changes. */
	FSimpleMulticastDelegate OnPhaseChanged;

	// The map: what its ABFMapInfo says, or else the villa.
	/** The sites: the rooms of their two bombs, A then B. */
	static TArray<TPair<FName, FName>> GetSites();
	/** "SOGGIORNO · STUDIO". */
	static FText SiteName(int32 Which);
	/** The name of a room on the displays ("CUCINA"). */
	static FText RoomName(FName Room);
	/** The rooms an area or a hostage can be in, and the space each takes (inside the walls, from the floor to the ceiling). */
	static TArray<FName> GetRooms();
	static FBox GetRoomBox(FName Room);
	/** The middle of a room, so high above its floor. */
	static FVector GetRoomMiddle(FName Room, float Above = 0.f);
	/** The room, or other place with a name, a point is in (None: outside them). */
	static FName RoomAt(const FVector& Where);

	/** What the defence can choose for this match's objective: the pairs of rooms of the bombs, or single rooms. */
	int32 GetObjectiveCount() const;
	FText GetObjectiveName(int32 Which) const;
	/** The rooms of this round's objective: the two of the bombs, the one of the area or of the hostage. */
	TArray<FName> GetObjectiveRooms() const;

private:
	UFUNCTION()
	void OnRep_Phase();

	UPROPERTY(ReplicatedUsing = OnRep_Phase)
	EBFPhase Phase = EBFPhase::Free;

	UPROPERTY(Replicated)
	FBFRules Rules;

	UPROPERTY(Replicated)
	TArray<FName> Spent0;

	UPROPERTY(Replicated)
	TArray<FName> Spent1;

	UPROPERTY(Replicated)
	TArray<FName> Banned;

	UPROPERTY(Replicated)
	FName BanVote0;

	UPROPERTY(Replicated)
	FName BanVote1;

	/** One bit a team. */
	UPROPERTY(Replicated)
	uint8 BanLocked = 0;

	UPROPERTY(Replicated)
	EBFResult Result = EBFResult::None;

	UPROPERTY(Replicated)
	EBFRoundEnd RoundEnd = EBFRoundEnd::None;

	/** Server time at which the phase ends; 0: no clock. */
	UPROPERTY(Replicated)
	double PhaseEnds = 0.0;

	UPROPERTY(Replicated)
	float PhaseLength = 0.f;

	UPROPERTY(Replicated)
	int32 Round = 0;

	UPROPERTY(Replicated)
	int32 Score0 = 0;

	UPROPERTY(Replicated)
	int32 Score1 = 0;

	UPROPERTY(Replicated)
	uint8 AttackTeam = 0;

	UPROPERTY(Replicated)
	int32 MatchWinner = -1;

	UPROPERTY(Replicated)
	TArray<FBFRoundRecord> History;

	UPROPERTY(Replicated)
	int32 Site = INDEX_NONE;

	UPROPERTY(Replicated)
	bool bSiteFound = false;

	UPROPERTY(Replicated)
	TObjectPtr<ABFDefuser> Defuser;

	UPROPERTY(Replicated)
	int32 Reinforcements = 0;

	/** Sites won in defence: bit (team * 8 + site). */
	UPROPERTY(Replicated)
	int32 ClosedSites = 0;

	UPROPERTY(Replicated)
	TArray<FBFFeedLine> Feed;

	UPROPERTY(Replicated)
	float AreaProgress = 0.f;

	UPROPERTY(Replicated)
	bool bAreaContested = false;

	UPROPERTY(Replicated)
	TObjectPtr<ABFHostage> Hostage;

	UPROPERTY(Replicated)
	TArray<FBFMark> Marks;

	UPROPERTY(Replicated)
	TArray<FBFPing> Pings;

	UPROPERTY(Replicated)
	TArray<FBFCall> Calls;
};
