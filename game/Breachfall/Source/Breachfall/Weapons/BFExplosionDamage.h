#pragma once

#include "CoreMinimal.h"
#include "GameFramework/DamageType.h"
#include "BFExplosionDamage.generated.h"

/**
 * The blast of a charge or a grenade. Whoever it takes to zero health is out at once: no time on the floor, unless an
 * armour plate holds them there.
 */
UCLASS()
class BREACHFALL_API UBFExplosionDamage : public UDamageType
{
	GENERATED_BODY()
};
