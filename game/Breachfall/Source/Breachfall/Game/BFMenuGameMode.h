#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "BFMenuGameMode.generated.h"

/**
 * Game mode of the lobby map (L_Lobby): no pawn is spawned, the player only looks at the squad through
 * the lobby camera and uses the menu (ABFMenuPlayerController).
 */
UCLASS()
class BREACHFALL_API ABFMenuGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	ABFMenuGameMode();

	virtual bool PlayerCanRestart_Implementation(APlayerController* Player) override;
};
