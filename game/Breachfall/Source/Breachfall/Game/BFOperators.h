#pragma once

#include "CoreMinimal.h"
#include "Game/BFMatchTypes.h"

/**
 * An operator of the squad: the side they play on and their build. The armour and the speed go from 1 to 3 and always
 * add up to 4: whoever carries more protection moves more slowly.
 */
struct BREACHFALL_API FBFOperatorInfo
{
	FName Callsign;
	EBFSide Side = EBFSide::None;
	int32 Armor = 2;
	int32 Speed = 2;
	/** The recruit: no ability of their own, and as many of a team as like can play one. */
	bool bRecruit = false;
};

/** The squad, in one place: the match, the bots, the menu and the choice screen read it from here. */
namespace BFOperators
{
	/** Everybody, the attackers first, in the order of the choice screen; each side ends with its recruit. */
	BREACHFALL_API const TArray<FBFOperatorInfo>& All();
	/** By call sign; "RECLUTA 2" finds the recruit. */
	BREACHFALL_API const FBFOperatorInfo* Find(FName Callsign);
	/** The cards of a side's choice: its operators, then the recruit. */
	BREACHFALL_API TArray<FName> OfSide(EBFSide Side);
	/** The operators of a side with a face and a uniform of their own, without the recruit. */
	BREACHFALL_API TArray<FName> Specialists(EBFSide Side);

	/** "RECLUTA": the card of the choice. In the match each recruit of a team has a number: "RECLUTA 2". */
	BREACHFALL_API FName Recruit();
	BREACHFALL_API FName RecruitCalled(int32 Number);
	BREACHFALL_API bool IsRecruit(FName Callsign);
	/** "RECLUTA 2" gives 2; anybody else 0. */
	BREACHFALL_API int32 RecruitNumber(FName Callsign);
	/** The card an operator was chosen from: "RECLUTA 2" gives "RECLUTA", the others themselves. */
	BREACHFALL_API FName Base(FName Callsign);
	/** Whose face and uniform an operator wears: their own; a recruit those of the side's operators, by turns. */
	BREACHFALL_API FName BodyOf(FName Callsign, EBFSide Side);

	/** Health of a build: light 100, medium 110, heavy 125. */
	BREACHFALL_API float HealthOf(int32 Armor);
	/** How much of the full speed a build keeps: light all of it, medium 90%, heavy 75%. */
	BREACHFALL_API float SpeedScaleOf(int32 Speed);

	/** The same for an operator by call sign (an unknown one is medium). */
	BREACHFALL_API float HealthOf(FName Callsign);
	BREACHFALL_API float SpeedScaleOf(FName Callsign);
}
