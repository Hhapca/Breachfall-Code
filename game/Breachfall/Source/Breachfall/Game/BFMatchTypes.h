#pragma once

#include "CoreMinimal.h"
#include "Engine/NetSerialization.h"
#include "BFMatchTypes.generated.h"

class AActor;

/** The two sides of a mission. None: the map was opened on its own, without a mission (tools, pictures). */
UENUM(BlueprintType)
enum class EBFSide : uint8
{
	None,
	Attack,
	Defense
};

/** The moments of a round, in order. Free: no mission, no clock. */
UENUM(BlueprintType)
enum class EBFPhase : uint8
{
	Free,
	/** Before the first round of a match with bans: each team bans an operator of the side the other team plays first. */
	Banning,
	/** Everybody chooses: operator; the defence the objective, the attack where to come in and who carries the defuser. */
	Picking,
	/** The defenders are in the house; of the attackers there are only the first drones. */
	Droning,
	/** The attackers have arrived. */
	Action,
	/** The defuser is on a bomb: the defenders have its fuse to switch it off. */
	Planted,
	/** A side has won the round: the result for a few seconds, then the next round. */
	RoundOver,
	/** The match is over. */
	Ended
};

/** The kinds of match of the menu. */
UENUM(BlueprintType)
enum class EBFMode : uint8
{
	/** One round, on the side and for the objective the player chose. */
	Quick,
	/** Rounds until a team has won, for points and ranks. */
	Ranked,
	/** The rules of the ranked, without points. */
	Unranked,
	/** Short rules: team deathmatch, one against one, three against three. */
	Arcade,
	/** Round after round against bots of the strength chosen, always on the same side. */
	Training,
	/** Every rule as the player wants it. */
	Custom
};

/** What a round is played for. */
UENUM(BlueprintType)
enum class EBFObjective : uint8
{
	/** Two bombs in two rooms side by side: the attack puts the defuser on one, the defence switches it off. */
	Bomb,
	/** A room to hold: the attack takes it with ten seconds inside and no defender there. */
	Area,
	/** A hostage held in a room: the attack wins by bringing them out of the house alive. */
	Hostage,
	/** No objective and no rounds: back in the fight a few seconds after being taken out, the first team to the kills wins. */
	Deathmatch
};

UENUM(BlueprintType)
enum class EBFResult : uint8
{
	None,
	AttackWins,
	DefenseWins
};

/** Why a round ended. */
UENUM(BlueprintType)
enum class EBFRoundEnd : uint8
{
	None,
	/** All the defenders are out. */
	DefendersOut,
	/** All the attackers are out before the defuser was planted. */
	AttackersOut,
	/** The time ran out without a defuser on a bomb. */
	TimeUp,
	/** The defuser finished its work. */
	DefuserDone,
	/** The defenders switched the defuser off. */
	DefuserStopped,
	/** The attackers held the room of the objective. */
	AreaSecured,
	/** The attackers brought the hostage out of the house. */
	HostageRescued,
	/** The hostage was killed: the side that did it loses the round. */
	HostageKilled,
	/** Deathmatch: a team reached the kills, or had more of them at the end of the time. */
	KillsReached
};

/** Tone of a short message on the mission display. */
UENUM(BlueprintType)
enum class EBFNotice : uint8
{
	Info,
	Good,
	Alert
};

namespace BFMatch
{
	/** The drone phase lasts exactly one minute. */
	constexpr float DronePhaseSeconds = 60.f;
	constexpr float ActionPhaseSeconds = 180.f;
	constexpr float PickSeconds = 25.f;
	/** The vote of the bans, before the first round. */
	constexpr float BanSeconds = 20.f;
	/** Holding the key to put the defuser on a bomb, and to switch it off. */
	constexpr float PlantSeconds = 7.f;
	constexpr float DisableSeconds = 7.f;
	/** The defuser's work, once it is on a bomb. */
	constexpr float FuseSeconds = 45.f;
	constexpr float RoundOverSeconds = 7.f;
	/** Holding the key to put up a reinforcement. */
	constexpr float ReinforceSeconds = 4.5f;
	/** Holding the key to put up the boards over a door or a window, and to take them down. */
	constexpr float BarricadeSeconds = 2.5f;
	constexpr float UnbarricadeSeconds = 1.5f;
	/** Reinforcements each defender brings: the team shares them. */
	constexpr int32 ReinforcementsPerDefender = 2;
	/** Operators in each team. The house is small and each side has two operators to choose from. */
	constexpr int32 TeamSize = 2;
	/** Rounds the first team must win; at 3-3 the overtime asks for two more than the others, at most nine rounds. */
	constexpr int32 RoundsToWin = 4;
	constexpr int32 MaxRounds = 9;
	/** Rounds played on one side before the teams change it; in overtime they change it every round. */
	constexpr int32 RoundsPerHalf = 3;

	BREACHFALL_API EBFSide Opponent(EBFSide Side);
	BREACHFALL_API FText SideName(EBFSide Side);
	BREACHFALL_API FText PhaseName(EBFPhase Phase);
	BREACHFALL_API FText EndName(EBFRoundEnd End);

	/** The side as it travels in the options of the map ("?Side=Attack"). */
	BREACHFALL_API EBFSide ParseSide(const FString& Option);
	BREACHFALL_API FString SideOption(EBFSide Side);

	/** The side of team 0 in a round (counted from 1), if it starts on FirstSide. */
	BREACHFALL_API EBFSide SideInRound(int32 Round, EBFSide FirstSide);
	/** A team with Mine rounds against Theirs has won the match: four with a lead of two, or five. */
	BREACHFALL_API bool HasWonMatch(int32 Mine, int32 Theirs);
	/** The round is in overtime. */
	BREACHFALL_API bool IsOvertime(int32 Round);

	/** "CLASSIFICATA", "AREA SICURA": the names on the displays. */
	BREACHFALL_API FText ModeName(EBFMode Mode);
	BREACHFALL_API FText ObjectiveName(EBFObjective Objective);
	/** The strength of the bots in four steps, from the weakest: "FACILI", "NORMALI", "DIFFICILI", "REALISTICI". */
	BREACHFALL_API float SkillOfLevel(int32 Level);
	BREACHFALL_API int32 LevelOfSkill(float Skill);
	BREACHFALL_API FText SkillName(int32 Level);
}

/**
 * The rules of a match: its kind, what the rounds are played for, how many operators, how many rounds and how long.
 * The menu writes them in the options of the map ("?Mode=Custom?Goal=Area?Team=3?Win=2"), the game mode reads them back
 * and the match state hands them to every display.
 */
USTRUCT(BlueprintType)
struct BREACHFALL_API FBFRules
{
	GENERATED_BODY()

	UPROPERTY() EBFMode Mode = EBFMode::Quick;
	UPROPERTY() EBFObjective Objective = EBFObjective::Bomb;
	/** The arcade rules these come from: 0 team deathmatch, 1 one against one, 2 three against three, 3 heads only. */
	UPROPERTY() uint8 ArcadeKind = 0;
	/** Operators in each team, 1 to 5. */
	UPROPERTY() uint8 TeamSize = 5;
	/** Rounds a team must win; 1: a single round; 0: rounds without an end (training). */
	UPROPERTY() uint8 RoundsToWin = 1;
	/** At a tie one round from the win, two rounds of lead are needed, or one win more (the ranked: at most nine). */
	UPROPERTY() bool bOvertime = false;
	/** Rounds on a side before the teams change it; 0: never. */
	UPROPERTY() uint8 RoundsPerHalf = 0;
	UPROPERTY() float PickSeconds = BFMatch::PickSeconds;
	/** 0: no drone phase, straight into the action. */
	UPROPERTY() float DroneSeconds = BFMatch::DronePhaseSeconds;
	UPROPERTY() float ActionSeconds = BFMatch::ActionPhaseSeconds;
	/** Bullets of one's own side hurt; after a comrade taken out they go back to whoever shot. */
	UPROPERTY() bool bFriendlyFire = false;
	/** The operator who won a round for a team cannot be played again by that team (one against one). */
	UPROPERTY() bool bAttrition = false;
	/** Before the first round each team bans an operator of each side. */
	UPROPERTY() bool bBans = false;
	/** Deathmatch: the kills that win, the seconds before coming back. */
	UPROPERTY() int32 KillsToWin = 0;
	UPROPERTY() float RespawnSeconds = 0.f;
	/** Only bullets to the head do harm (blasts as always). */
	UPROPERTY() bool bHeadshotsOnly = false;
	/** The strength of the bots, 0 to 1 (0.45 the usual one). */
	UPROPERTY() float BotSkill = 0.45f;

	/** The rounds a match lasts at most (0: no limit). */
	int32 GetMaxRounds() const;
	/** A team with Mine rounds against Theirs has won the match. */
	bool HasWon(int32 Mine, int32 Theirs) const;
	/** The side of team 0 in a round (counted from 1), if it starts on FirstSide. */
	EBFSide SideInRound(int32 Round, EBFSide FirstSide) const;
	bool IsOvertime(int32 Round) const;
	bool IsEndless() const { return RoundsToWin == 0; }
	bool IsDeathmatch() const { return Objective == EBFObjective::Deathmatch; }
	/** Points and ranks are at stake. */
	bool IsRanked() const { return Mode == EBFMode::Ranked; }
	/** Nobody chooses the strength of the bots: the enemies follow how the player is doing. */
	bool FollowsPlayer() const { return Mode == EBFMode::Quick || Mode == EBFMode::Unranked || Mode == EBFMode::Arcade; }

	/** "5 CONTRO 5 · VINCE CHI ARRIVA A 4": the rules in a line. */
	FText Describe() const;

	/** The rules each kind of match starts from. */
	static FBFRules For(EBFMode Mode);
	/** The rules of the arcade: 0 team deathmatch, 1 one against one, 2 three against three, 3 deathmatch with heads only. */
	static FBFRules Arcade(int32 Kind);
	/** The rules written in the options of a map, over those of their kind of match. */
	static FBFRules FromOptions(const FString& Options);
	/** The options that give these rules back (without the side and the choices). */
	FString ToOptions() const;
};

/** Where an enemy was when a drone or a camera identified it; only one side sees it. */
USTRUCT(BlueprintType)
struct FBFMark
{
	GENERATED_BODY()

	UPROPERTY() TObjectPtr<AActor> Target;
	/** Middle of the body at that moment: it stays there while the enemy walks away. */
	UPROPERTY() FVector_NetQuantize Location = FVector::ZeroVector;
	UPROPERTY() FText Name;
	UPROPERTY() EBFSide SeenBy = EBFSide::None;
	/** A drone or a camera, not an operator. */
	UPROPERTY() bool bMachine = false;
	/** Server time at which it fades. */
	UPROPERTY() double Until = 0.0;
};

/** A place pointed out to the comrades. */
USTRUCT(BlueprintType)
struct FBFPing
{
	GENERATED_BODY()

	UPROPERTY() FVector_NetQuantize Location = FVector::ZeroVector;
	UPROPERTY() EBFSide Side = EBFSide::None;
	UPROPERTY() FName By;
	/** The phrase of the wheel said with it, or NoPhrase. */
	UPROPERTY() uint8 Phrase = 255;
	/** Server time. */
	UPROPERTY() double Time = 0.0;

	static constexpr uint8 NoPhrase = 255;
};

/** Something an operator has said to the comrades with the wheel. */
USTRUCT(BlueprintType)
struct FBFCall
{
	GENERATED_BODY()

	UPROPERTY() EBFSide Side = EBFSide::None;
	UPROPERTY() FName By;
	UPROPERTY() uint8 Phrase = 0;
	/** Server time. */
	UPROPERTY() double Time = 0.0;
};

/** One round played: who won it and how. */
USTRUCT(BlueprintType)
struct FBFRoundRecord
{
	GENERATED_BODY()

	/** 0 or 1. */
	UPROPERTY() uint8 WinnerTeam = 0;
	UPROPERTY() EBFSide WinnerSide = EBFSide::None;
	UPROPERTY() EBFRoundEnd End = EBFRoundEnd::None;
};

/** A line of the kill feed. */
USTRUCT(BlueprintType)
struct FBFFeedLine
{
	GENERATED_BODY()

	/** None: nobody (a fall, the console). */
	UPROPERTY() FName Killer;
	UPROPERTY() FName Victim;
	UPROPERTY() uint8 KillerTeam = 0;
	UPROPERTY() uint8 VictimTeam = 0;
	UPROPERTY() bool bHead = false;
	/** A comrade's bullet. */
	UPROPERTY() bool bComrade = false;
	/** Server time. */
	UPROPERTY() double Time = 0.0;
};
