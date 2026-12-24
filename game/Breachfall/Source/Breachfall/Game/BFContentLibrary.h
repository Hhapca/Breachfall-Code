#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "BFContentLibrary.generated.h"

class UPhysicalMaterial;

/** Helpers for the content scripts (tools/unreal/*.py), also usable from Blueprints. */
UCLASS()
class BREACHFALL_API UBFContentLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/** Sets a physical material's surface type from its project name ("Wood"); false when the name is unknown. */
	UFUNCTION(BlueprintCallable, Category = "Breachfall|Content")
	static bool SetSurfaceTypeByName(UPhysicalMaterial* Material, FName Surface);

	/** Project name of a physical material's surface type ("Default" when unset). */
	UFUNCTION(BlueprintPure, Category = "Breachfall|Content")
	static FName GetSurfaceName(const UPhysicalMaterial* Material);
};
