#pragma once

#include "CoreMinimal.h"
#include "Engine/EngineTypes.h"

DECLARE_LOG_CATEGORY_EXTERN(LogBreachfall, Log, All);

namespace BFCollision
{
	/** What bullets hit: walls, furniture, glass and, unlike the Visibility channel, operators, drones and cameras. */
	constexpr ECollisionChannel Projectile = ECC_GameTraceChannel1;
}
