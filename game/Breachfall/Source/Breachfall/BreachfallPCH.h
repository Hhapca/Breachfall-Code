#pragma once

// Small private precompiled header. The engine's shared editor PCH needs several GB of virtual
// memory per compiler process, which does not fit a 16 GB machine with a fixed 8 GB page file.
#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "GameFramework/Actor.h"
#include "GameFramework/Character.h"
