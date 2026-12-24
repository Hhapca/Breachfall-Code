#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "BFMenuPlayerController.generated.h"

class ABFLobbyOperator;
class SBFMainMenu;
class SBFMenuFilm;
class SBFPauseMenu;

/**
 * Player controller of the lobby: shows the main menu over the trailer (SBFMenuFilm), which hides the scene
 * and starts again when it ends. In the section OPERATORI the film leaves its place to the squad (every
 * ABFLobbyOperator in the map), seen from the camera close to the operator picked (tagged
 * "BFOperatorCamera_<SquadSlot>"). Opens the settings page and loads the mission map when the player deploys.
 */
UCLASS()
class BREACHFALL_API ABFMenuPlayerController : public APlayerController
{
	GENERATED_BODY()

public:
	ABFMenuPlayerController();

	/** Console and automated screenshots: "BFMenuSettings 1" opens the settings panel, "BFMenuSettings 0" closes it. */
	UFUNCTION(Exec)
	void BFMenuSettings(int32 bOpen);

	/** Console and automated screenshots: opens the settings on one option, counted from 0. */
	UFUNCTION(Exec)
	void BFMenuOption(int32 Index);

	/** Console and automated screenshots: opens a section of the main menu (0 GIOCA, 1 OPERATORI, then those to come). */
	UFUNCTION(Exec)
	void BFMenuTab(int32 Index);

	/** Console and automated screenshots: opens OPERATORI on one operator, by order in the squad. */
	UFUNCTION(Exec)
	void BFMenuOperator(int32 Index);

	bool IsMenuOpen() const { return Menu.IsValid(); }
	bool IsSettingsOpen() const { return Settings.IsValid(); }

	/** Map loaded when the menu does not say which. */
	UPROPERTY(EditDefaultsOnly, Category = "Lobby")
	FString DeployMap = TEXT("/Game/Maps/L_Rifugio");

protected:
	virtual void BeginPlay() override;
	virtual void PlayerTick(float DeltaTime) override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	AActor* FindCamera(FName Tag) const;

	/** Moves the view to the close camera of an operator of the squad, or back to the film (INDEX_NONE). */
	void FocusOperator(int32 Index);

	/** While the film hides the scene nothing of it is drawn, and the frames are no more than the film needs. */
	void SetSceneHidden(bool bHide);

	/** There is no film: the squad is what stands behind the menu. */
	bool IsSquadBehindMenu() const;
	void ShowMenu();
	void Deploy();
	void OpenSettings();
	void CloseSettings();
	void QuitToDesktop();
	void FocusTopWidget();

	/** The squad in the order of the menu. */
	TArray<TWeakObjectPtr<ABFLobbyOperator>> Squad;

	/** The operator the camera is close to, INDEX_NONE for none. */
	int32 Focused = INDEX_NONE;
	bool bSceneHidden = false;

	TSharedPtr<SBFMenuFilm> Film;
	TSharedPtr<SBFMainMenu> Menu;
	TSharedPtr<SBFPauseMenu> Settings;
};
