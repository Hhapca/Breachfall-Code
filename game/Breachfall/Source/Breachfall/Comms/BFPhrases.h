#pragma once

#include "CoreMinimal.h"

/** Something an operator can say to the team with the wheel. */
struct FBFPhrase
{
	FName Id;
	FText Text;
	/** A symbol of Content/UI/Svg. */
	FName Symbol = TEXT("ico_info");
	/** It is about a place: the place being looked at is pointed out with it ("punto" in the JSON). */
	bool bPlace = false;
};

/**
 * The words of the game that are not fixed in the code: the phrases of the wheel, what is said to whoever goes out, the
 * advice of the waiting screens. From Content/Data/frasi.json; a few are built in, if the file is missing or broken.
 */
namespace BFPhrases
{
	/** How many are on the wheel at once. */
	constexpr int32 PerPage = 8;

	BREACHFALL_API const TArray<FBFPhrase>& Wheel();
	BREACHFALL_API const TArray<FText>& Tips();
	BREACHFALL_API const TArray<FText>& Consolations();

	BREACHFALL_API int32 Pages();
	/** The phrase in a place of the wheel (0 at the top, clockwise), or INDEX_NONE. */
	BREACHFALL_API int32 At(int32 Page, int32 Place);
	BREACHFALL_API int32 Find(FName Id);
	/** The built-in ones are in use. */
	BREACHFALL_API bool UsesFallback();

	struct FBook
	{
		TArray<FBFPhrase> Wheel;
		TArray<FText> Tips;
		TArray<FText> Consolations;
	};
	/** False when the text is not a list of phrases that can be used. */
	BREACHFALL_API bool Parse(const FString& Json, FBook& Out);
	/** One of a list, always the same for the same number. */
	BREACHFALL_API FText Pick(const TArray<FText>& From, int32 Number);
}
