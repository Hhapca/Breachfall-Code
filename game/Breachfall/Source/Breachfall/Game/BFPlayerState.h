#pragma once

#include "CoreMinimal.h"
#include "Game/BFMatchTypes.h"
#include "GameFramework/PlayerState.h"
#include "BFPlayerState.generated.h"

class UBFDroneKit;

/**
 * Who a player (or a bot) is in the match: team, the side and operator of this round, drones, what they chose before
 * the round and what they did in the match (eliminations, deaths, assists). It exists before the operator does, so an
 * attacker can already drive the first drone during the drone phase.
 */
UCLASS()
class BREACHFALL_API ABFPlayerState : public APlayerState
{
	GENERATED_BODY()

public:
	ABFPlayerState();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	EBFSide GetSide() const { return Side; }
	FName GetCallsign() const { return Callsign; }
	/** 0: the player's team; 1: the other one. */
	int32 GetTeam() const { return Team; }
	void SetTeam(int32 NewTeam) { Team = static_cast<uint8>(NewTeam); }

	/** Server: sets side and operator for a round. An attacker gets the two drones, a defender none. */
	void Enlist(EBFSide NewSide, FName NewCallsign);

	/** The operator is out of the game: crossed out on everybody's display. */
	bool IsOut() const { return bOut; }
	void SetOut() { bOut = true; }
	/** Deathmatch: back in the fight at this server time (0: not coming back). */
	void SetReturn(double Time) { bOut = Time <= 0.0 ? bOut : true; ReturnTime = Time; ForceNetUpdate(); }
	double GetReturnTime() const { return ReturnTime; }
	/** Server: in the fight again, with the same operator. */
	void SetIn() { bOut = false; ReturnTime = 0.0; ForceNetUpdate(); }

	// ---- before the round ----
	/** Server: changes the operator (only while choosing). */
	void Choose(FName NewCallsign);
	/** Which of the operator's main weapons they take (BFWeaponCatalog::Primaries). */
	int32 GetWeapon() const { return Weapon; }
	/** Server: remembered for the next rounds with the same operator. */
	void SetWeapon(int32 NewWeapon);
	/** Its name. */
	FName GetPrimary() const;
	/** The choice is made: it does not change any more. */
	bool IsLocked() const { return bLocked; }
	void SetLocked(bool bNew) { bLocked = bNew; }
	/** Attackers: the way in they chose (0, 1, 2). */
	int32 GetEntry() const { return Entry; }
	void SetEntry(int32 NewEntry) { Entry = static_cast<uint8>(NewEntry); }
	/** Attackers: this one carries the defuser. */
	bool CarriesDefuser() const { return bDefuser; }
	void SetCarriesDefuser(bool bNew) { bDefuser = bNew; }

	// ---- the match ----
	int32 GetKills() const { return Kills; }
	int32 GetDeaths() const { return Deaths; }
	int32 GetAssists() const { return Assists; }
	void AddKill() { ++Kills; }
	void AddDeath() { ++Deaths; }
	void AddAssist() { ++Assists; }
	/** Took out a comrade: from now on the damage they do to the team comes back to them. */
	bool HasReverseFire() const { return bReverseFire; }
	void SetReverseFire() { bReverseFire = true; }

	/** The two drones of an attacker (empty for a defender). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Breachfall")
	TObjectPtr<UBFDroneKit> Drones;

private:
	/** The weapon taken the last time with this operator; a bot takes any. */
	void RecallWeapon();

	/** By operator, the weapon last chosen in this match. */
	TMap<FName, uint8> Favourites;

	UPROPERTY(Replicated)
	uint8 Weapon = 0;

	UPROPERTY(Replicated)
	EBFSide Side = EBFSide::None;

	UPROPERTY(Replicated)
	FName Callsign;

	UPROPERTY(Replicated)
	uint8 Team = 0;

	UPROPERTY(Replicated)
	bool bOut = false;

	UPROPERTY(Replicated)
	double ReturnTime = 0.0;

	UPROPERTY(Replicated)
	bool bLocked = false;

	UPROPERTY(Replicated)
	uint8 Entry = 0;

	UPROPERTY(Replicated)
	bool bDefuser = false;

	UPROPERTY(Replicated)
	int32 Kills = 0;

	UPROPERTY(Replicated)
	int32 Deaths = 0;

	UPROPERTY(Replicated)
	int32 Assists = 0;

	UPROPERTY(Replicated)
	bool bReverseFire = false;
};
