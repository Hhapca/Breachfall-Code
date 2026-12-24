#pragma once

#include "CoreMinimal.h"
#include "Game/BFMatchTypes.h"
#include "Gadgets/BFDroneKit.h"

class ABFCharacter;
class ABFPlayerController;

/** An operator in the bar at the top of the display. */
struct FBFTeamCell
{
	FName Callsign;
	bool bPlayer = false;
	bool bOut = false;
	/** On the floor, waiting for a comrade. */
	bool bDowned = false;
	/** An enemy shows their badge only once they have been identified (or are out). */
	bool bKnown = true;
};

/** A comrade on the floor, waiting for help. */
struct FBFDownedMate
{
	FVector Location = FVector::ZeroVector;
	FName Callsign;
	/** The blood left: 1 just fallen, 0 out. */
	float Blood = 0.f;
	bool bHelped = false;
};

/** A line of the table of the match (TAB). */
struct FBFScoreRow
{
	FName Callsign;
	uint8 Team = 0;
	int32 Kills = 0;
	int32 Deaths = 0;
	int32 Assists = 0;
	bool bOut = false;
	bool bPlayer = false;
	bool bCarrier = false;
	bool bBot = true;
};

/** Something of the objective on the scene: a bomb of the site, the defuser on the floor. */
struct FBFObjectivePoint
{
	FVector Location = FVector::ZeroVector;
	/** "A", "B"; empty for the defuser. */
	FText Letter;
	/** In place of the letter: the hostage, the room of the area. */
	FName Symbol;
	bool bDefuser = false;
	/** The defuser is at work on it / is at work. */
	bool bHot = false;
};

/** A drone or a camera the player can look through, in the order of the keys. */
struct FBFDeviceCell
{
	FText Name;
	bool bOpen = false;
	bool bWorking = true;
};

/**
 * What the mission display says now, read from the match every frame. The display only draws it: in this way the
 * automated tests can check what the player is told without a screen.
 */
struct BREACHFALL_API FBFMissionView
{
	enum class EScreen : uint8
	{
		/** A cinematic camera or the pause menu is in front: nothing is drawn. */
		Nothing,
		Operator,
		/** Through a drone or a camera. */
		Device,
		/** How the player's operator went down, through the eyes of who did it. */
		Replay
	};

	EScreen Screen = EScreen::Nothing;

	// ---- the mission (false: the map was opened on its own, without sides and clock) ----
	bool bMission = false;
	EBFSide Side = EBFSide::None;
	EBFPhase Phase = EBFPhase::Free;
	float TimeLeft = 0.f;
	/** Seconds since the phase started on this display. */
	float PhaseAge = 0.f;
	TArray<FBFTeamCell> Team;
	TArray<FBFTeamCell> Enemies;
	TArray<FBFMark> Marks;
	float PhaseLength = 0.f;

	// ---- the match: rounds, score ----
	uint8 MyTeam = 0;
	/** The side of the player's team in the next round, and whether a team is one round from the match. */
	EBFSide NextSide = EBFSide::None;
	bool bMyMatchPoint = false;
	bool bTheirMatchPoint = false;
	/** The rules of the match; points at stake; a score kept (rounds won, or kills in a deathmatch). */
	FBFRules Rules;
	bool bRanked = false;
	bool bScored = false;
	/** Deathmatch: the seconds before the player is back in the fight (0: not waiting). */
	float ReturnLeft = 0.f;
	/** Area: how far the attackers have taken the room, and whether both sides are in it. */
	float AreaProgress = 0.f;
	bool bAreaContested = false;
	int32 Round = 0;
	bool bOvertime = false;
	int32 MyScore = 0;
	int32 TheirScore = 0;
	/** The rounds played, in order: won by the player's team, and on which side it was. */
	TArray<bool> RoundsWon;
	TArray<EBFSide> RoundSides;
	EBFRoundEnd RoundEnd = EBFRoundEnd::None;
	/** The player's team won the last round / the match. */
	bool bRoundWon = false;
	bool bMatchOver = false;
	bool bMatchWon = false;
	/** Kills of the match, newest last, with the server time they happened. */
	TArray<FBFFeedLine> Feed;
	double Now = 0.0;
	TArray<FBFScoreRow> Rows;

	// ---- the objective ----
	FText SiteName;
	/** The attack knows where the bombs are (the defence always does). */
	bool bSiteFound = false;
	bool bCarrier = false;
	int32 Reinforcements = 0;
	TArray<FBFObjectivePoint> Objectives;

	// ---- the work of the operator: the interaction key held ----
	float WorkProgress = 0.f;
	FText WorkText;
	bool bWorking = false;

	// ---- the player's operator (null while there is none, or while it is looking through a device) ----
	const ABFCharacter* Operator = nullptr;
	/** The player is out of the game. */
	bool bOut = false;
	/** Out of the game and looking through a comrade's eyes: Operator is the comrade. */
	bool bWatching = false;
	/** The comrades still in the fight, who can be watched. */
	int32 MatesLeft = 0;
	/** The replay: who, with what, from how far (metres), and how much of it has gone by (0 to 1). */
	FName ReplayKiller;
	FName ReplayWeapon;
	float ReplayDistance = 0.f;
	float ReplayAlpha = 0.f;

	// ---- the comrades' voices ----
	TArray<FBFPing> Pings;
	TArray<FBFCall> Calls;
	/** The player's operator is on the floor: the blood left (1 to 0) and its seconds, the hand on the wound, a comrade helping. */
	bool bDowned = false;
	float BloodLeft = 0.f;
	float BleedSeconds = 0.f;
	bool bPressing = false;
	bool bHelped = false;
	/** The comrades on the floor, to be helped up. */
	TArray<FBFDownedMate> DownedMates;

	// ---- drones and cameras ----
	TArray<EBFDroneState> Drones;
	int32 CamerasWorking = 0;
	int32 CamerasTotal = 0;
	TArray<FBFDeviceCell> Devices;
	/** The one the player is looking through, also after it has been destroyed. */
	FText OpenDevice;
	/** Through a drone: seconds of acceleration left, and until the three seconds are back. */
	float BoostReserve = 0.f;
	float BoostRecharge = 0.f;
	bool bBoosting = false;
	bool bDeviceIsDrone = false;
	bool bSignal = true;
	bool bCanLeaveDevice = false;

	/** Reads everything again. The enemies identified before stay known. */
	void Read(const ABFPlayerController* Player, float DeltaSeconds);

	bool HasDevices() const { return Devices.ContainsByPredicate([](const FBFDeviceCell& One) { return One.bWorking; }); }

	/** "1:00", "0:07": a second is shown until it is over. */
	static FText Clock(float Seconds);
	/** The announcement when a phase starts. */
	FText GetPhaseTitle() const;
	FText GetPhaseText() const;
	/** The announcement at the end of a round. */
	FText GetRoundTitle() const;
	FText GetRoundText() const;
	/** The announcement at the end: who won and why. */
	bool HasWon() const { return bWon; }
	FText GetEndTitle() const;
	FText GetEndText() const;
	/** "ROUND 3", "ROUND 7 · SUPPLEMENTARI". */
	FText GetRoundName() const;

private:
	TSet<FName> Known;
	const void* LastOpen = nullptr;
	bool bWon = false;
	bool bByTime = false;
};
