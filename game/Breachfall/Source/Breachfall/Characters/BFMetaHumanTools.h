// Breachfall - editor helpers for the assembled MetaHuman operators.

#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"

#include "BFMetaHumanTools.generated.h"

class USkeletalMesh;

/** Helpers the Python build scripts (tools/unreal/build_squad.py) call on the assembled MetaHumans. */
UCLASS()
class BREACHFALL_API UBFMetaHumanTools : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/**
	 * Puts every part of a MetaHuman face mesh back on its own material slot.
	 *
	 * The Optimized assembly writes a per-LOD material map that, on LOD 0, leaves out the teeth and saliva
	 * sections, so every later part takes the slot meant for another one: the eyeballs were drawn with the
	 * eye shell and eyelash materials (almost invisible: the eyes looked empty or closed), the teeth with
	 * the eye material, the eyelashes hidden and the eye corner cartilage drawn with skin.
	 *
	 * On a LOD with every part (LOD 0) each section is recognised by its place in the MetaHuman part order
	 * (head, teeth, saliva, eyeLeft, eyeRight, eyeshell, eyelashes, eyeEdge, cartilage: the assembly gives
	 * each section that place as its own material index) and checked against the bones it follows; head
	 * sections keep the slot they have, and the saliva, which has no slot of its own in the Optimized
	 * assembly, goes on the hidden one (M_Hide). The lower LODs drop parts and number the rest, and their
	 * map is right as assembled: there the function only checks that the eyeballs use the eye materials.
	 *
	 * With bApply the map is rewritten and the mesh marked dirty (editor only): the caller saves it.
	 * Returns one line per LOD: what changed, or why a section was left alone.
	 */
	UFUNCTION(BlueprintCallable, Category = "Breachfall|Characters")
	static TArray<FString> FixFaceMaterialMap(USkeletalMesh* FaceMesh, bool bApply);
};
