#pragma once

#include "CoreMinimal.h"

/** How a bot takes a fight: it is drawn for each operator at every round, so that they are not all alike. */
enum class EBFBotTemper : uint8
{
	Steady,
	/** Goes after whoever slips away, presses on. */
	Bold,
	/** Holds an angle, takes cover early. */
	Careful
};

/**
 * What a level of skill means, in numbers. The bots do not cheat: at every level they have to notice somebody, bring the
 * weapon up, settle the aim, and they are fooled by a target that changes direction. The level only says how well.
 */
struct BREACHFALL_API FBFBotSkill
{
	/** Seconds to notice somebody ten metres away in the middle of the view (more at the edges, farther, crouching). */
	float NoticeSeconds = 0.35f;
	/** Seconds from there to the first shot: an operator, a drone. */
	float ReactionSeconds = 0.4f;
	float DroneSeconds = 2.4f;
	/** Aim error (degrees) at the first shot and once settled, and the time it takes to settle. */
	float FirstError = 3.f;
	float LastError = 0.9f;
	float SettleSeconds = 0.9f;
	/** How late it notices that a target has changed direction (seconds): it is the reward for not standing still. */
	float FooledSeconds = 0.22f;
	/** Fastest turn (degrees a second). */
	float TurnSpeed = 280.f;
	/** Seconds between two bursts. */
	float PauseSeconds = 0.6f;
	/** Of ZEFIRO, whose bullet is worth 36 to a player; the other weapons in proportion. */
	float BulletDamage = 22.f;
	float HeadDamage = 60.f;
	/** How many of a side shoot at the same person at the same time. */
	int32 MostShooters = 2;
	/** How likely it is to move in a fight, and to look for cover when it is in trouble (0 to 1). */
	float Footwork = 0.6f;
	/** How far from the truth it places a noise (cm). */
	float NoiseError = 180.f;

	static FBFBotSkill Of(float Skill);
	/** How much longer noticing takes: how far off the middle of the view (0 to 1 of the eye's cone), how far (cm), how
	 *  still and low the target is, whether the bot expects somebody. */
	static float NoticeFactor(float OffCentre, float Distance, float Speed, bool bLow, bool bAlert);
};
