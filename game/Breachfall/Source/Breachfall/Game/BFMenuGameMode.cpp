#include "Game/BFMenuGameMode.h"

#include "GameFramework/HUD.h"
#include "Player/BFMenuPlayerController.h"

ABFMenuGameMode::ABFMenuGameMode()
{
	DefaultPawnClass = nullptr;
	PlayerControllerClass = ABFMenuPlayerController::StaticClass();
	HUDClass = AHUD::StaticClass();
	bStartPlayersAsSpectators = false;
}

bool ABFMenuGameMode::PlayerCanRestart_Implementation(APlayerController* Player)
{
	// nobody walks around in the lobby: never spawn a pawn
	return false;
}
