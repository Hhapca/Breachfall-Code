#pragma once

#include "CoreMinimal.h"
#include "GameFramework/SaveGame.h"
#include "BFCareer.generated.h"

/** A rank: eight of them, named after the strength of the wind, each with five divisions of 100 points (V to I). */
struct BREACHFALL_API FBFRank
{
	/** 0 (BAVA) to 7 (URAGANO). */
	int32 Tier = 0;
	/** 5 to 1; 0 for the highest rank, which has none. */
	int32 Division = 5;
	/** Points where this division starts, and where the next one does (or -1). */
	int32 Floor = 0;
	int32 Next = 100;

	FText GetName() const;
	/** "VENTO III". */
	FText GetFullName() const;
	/** 0 to 1 through the division. */
	float GetProgress(int32 Points) const;
};

/** A ranked match in the player's history. */
USTRUCT()
struct FBFCareerMatch
{
	GENERATED_BODY()

	UPROPERTY() bool bWon = false;
	UPROPERTY() bool bAbandoned = false;
	UPROPERTY() int32 MyRounds = 0;
	UPROPERTY() int32 TheirRounds = 0;
	UPROPERTY() int32 Change = 0;
	UPROPERTY() int32 PointsAfter = 0;
	UPROPERTY() int32 Kills = 0;
	UPROPERTY() int32 Deaths = 0;
	UPROPERTY() FDateTime When;
};

/**
 * The player's ranked career, kept on this computer (SaveGame "Carriera"): points, rank, the placement matches, wins and
 * losses, the last matches. Only ranked matches count. A new season (every three months, from December 2026) brings
 * the points half way back towards the start and five new placement matches.
 *
 * Points: a win is worth about 28, a defeat costs about 24; the margin of rounds adds or takes a few; in the placement
 * matches everything counts double. The first defeat that would take the player under their rank leaves them at its
 * bottom instead (the shield); the next one does not. Leaving a ranked match before its end is a defeat.
 */
UCLASS()
class BREACHFALL_API UBFCareer : public USaveGame
{
	GENERATED_BODY()

public:
	static constexpr int32 StartPoints = 1000;
	static constexpr int32 PlacementMatches = 5;
	static constexpr int32 PointsPerTier = 500;
	static constexpr int32 TierCount = 8;

	/** The career on this computer (a new one when there is none), already moved to the current season. */
	static UBFCareer* Load();
	void Save();
	static const TCHAR* SlotName() { return TEXT("Carriera"); }

	static FBFRank RankOf(int32 Points);
	static FText TierName(int32 Tier);
	/** The current season: 1 from December 2026, one more every three months. */
	static int32 CurrentSeason(const FDateTime& Now = FDateTime::Now());

	bool IsPlaced() const { return Placement >= PlacementMatches; }
	FBFRank GetRank() const { return RankOf(Points); }
	/** How good the bots are against this player: 0.2 (beginners) to 1. */
	float GetBotSkill() const;
	/** The enemies where nobody chooses the level: they start easy going and follow the player, round after round. */
	float GetCasualSkill() const { return FMath::Clamp(CasualSkill, 0.1f, 0.95f); }
	void NoteCasualRound(bool bWon, int32 InKills, int32 InDeaths);
	/** The points a match would be worth (before the shield). */
	int32 PointsFor(bool bWon, int32 MyRounds, int32 TheirRounds) const;

	/** Records a ranked match and saves. Returns the points gained or lost. */
	int32 Record(bool bWon, bool bAbandoned, int32 MyRounds, int32 TheirRounds, int32 InKills, int32 InDeaths, int32 InAssists);

	UPROPERTY() int32 Points = StartPoints;
	UPROPERTY() float CasualSkill = 0.35f;
	UPROPERTY() int32 BestPoints = StartPoints;
	UPROPERTY() int32 Placement = 0;
	UPROPERTY() int32 Season = 0;
	UPROPERTY() bool bShieldUsed = false;
	UPROPERTY() int32 Wins = 0;
	UPROPERTY() int32 Losses = 0;
	UPROPERTY() int32 Abandons = 0;
	UPROPERTY() int32 Kills = 0;
	UPROPERTY() int32 Deaths = 0;
	UPROPERTY() int32 Assists = 0;
	UPROPERTY() int32 RoundsWon = 0;
	UPROPERTY() int32 RoundsLost = 0;
	/** The last ten, the newest first. */
	UPROPERTY() TArray<FBFCareerMatch> Recent;

	/** A new season: the points half way back to the start, five placement matches again. */
	void MoveToSeason(int32 NewSeason);

	/** False in the tests: a career that is never written over the player's. */
	bool bKeepOnDisk = true;
};
