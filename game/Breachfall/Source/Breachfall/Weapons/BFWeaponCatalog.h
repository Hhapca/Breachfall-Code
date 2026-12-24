#pragma once

#include "CoreMinimal.h"

/**
 * Tuning of one weapon, read from Content/Data/armi.json. Distances are kept in metres as in the JSON;
 * helper methods convert them to centimetres and fractions for the game code.
 */
struct BREACHFALL_API FBFWeaponData
{
	FName Name;
	FString Type;
	FString Caliber;
	float RoundsPerMinute = 690.f;
	float Damage = 36.f;
	int32 MagazineSize = 30;
	int32 ReserveSize = 120;
	float ReloadSeconds = 2.2f;
	float RecoilUp = 0.46f;
	float RecoilSide = 0.2f;
	float FalloffStartM = 25.f;
	float FalloffEndM = 45.f;
	float MinDamagePercent = 60.f;
	FString Notes;
	FString Status;
	TArray<FName> Operators;
	/** Fires as long as the trigger is held; otherwise one shot for each pull ("automatica" in the JSON). */
	bool bAutomatic = true;
	/** Bullets that leave with each shot ("pallini" in the JSON): one, or the pellets of a shotgun. */
	int32 Pellets = 1;
	/** How far from the middle a bullet can go standing still (degrees), at the hip and aiming. */
	float HipSpread = 2.1f;
	float AimSpread = 0.12f;
	/** Seconds to bring the sight in front of the eye, and to have the weapon up again after a sprint. */
	float AimSeconds = 0.38f;
	float RaiseSeconds = 0.22f;
	/** The voice of the shot: lower for the heavy ones, higher for the small ones. */
	float ShotPitch = 1.f;
	/** What is left of the damage after each thing a bullet goes through, and how thick that may be (1: a rifle). */
	float PassForce = 0.7f;
	float PassDepth = 1.f;

	bool IsPistol() const { return Type.Equals(TEXT("pistola"), ESearchCase::IgnoreCase); }
	/** Fills what the JSON does not say (automatic, pellets, spread, sound) from the type of the weapon. */
	void SetTypeDefaults();
	float GetFalloffStartCm() const { return FalloffStartM * 100.f; }
	float GetFalloffEndCm() const { return FalloffEndM * 100.f; }
	float GetMinDamageFactor() const { return MinDamagePercent / 100.f; }
};

/**
 * Reads the weapon catalogue from Content/Data/armi.json. If the file is missing or invalid, the game does not
 * stop: it logs a warning and falls back to the current in-game values of ZEFIRO.
 */
namespace BFWeaponCatalog
{
	/** Path to Content/Data/armi.json. */
	BREACHFALL_API FString DefaultPath();

	/** Current in-game values of ZEFIRO, used as a safe fallback. */
	BREACHFALL_API FBFWeaponData DefaultZefiro();

	/** Loads weapons from a JSON file; returns false and fills OutWeapons with ZEFIRO if the file cannot be used. */
	BREACHFALL_API bool LoadFromFile(const FString& FilePath, TArray<FBFWeaponData>& OutWeapons);

	/** Cached list loaded from DefaultPath(). */
	BREACHFALL_API const TArray<FBFWeaponData>& All();

	/** True if loading DefaultPath() failed and the catalogue fell back to ZEFIRO. */
	BREACHFALL_API bool UsedFallback();

	/** Looks up a weapon by name (case-insensitive) in All(). */
	BREACHFALL_API const FBFWeaponData* Find(FName Name);

	/** Looks up a weapon by name (case-insensitive) in the given list. */
	BREACHFALL_API const FBFWeaponData* FindIn(const TArray<FBFWeaponData>& Weapons, FName Name);

	/** Weapons assigned to an operator call sign (case-insensitive); if the default file failed, returns ZEFIRO. */
	BREACHFALL_API TArray<FBFWeaponData> ForOperator(FName Callsign);

	/** The main weapons an operator chooses from before the round ("RECLUTA 2" is a recruit); never empty. */
	BREACHFALL_API TArray<FBFWeaponData> Primaries(FName Callsign);

	/** The pistol of an operator; None if there is none. */
	BREACHFALL_API FName Pistol(FName Callsign);

	/** Weapons assigned to an operator call sign (case-insensitive) in the given list. */
	BREACHFALL_API TArray<FBFWeaponData> ForOperatorIn(const TArray<FBFWeaponData>& Weapons, FName Callsign, bool bFallbackIfEmpty = false);
}
