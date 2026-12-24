#pragma once

#include "CoreMinimal.h"
#include "Game/BFMatchTypes.h"
#include "GameFramework/PlayerController.h"
#include "BFPlayerController.generated.h"

class SBFHud;
class SBFPauseMenu;
class SBFPickScreen;
class UBFCommsTool;
class UBFObservationTool;
class UBFWatchTool;

UCLASS()
class BREACHFALL_API ABFPlayerController : public APlayerController
{
	GENERATED_BODY()

public:
	ABFPlayerController();

	virtual void SetupInputComponent() override;

	/** The screen on drones and cameras. */
	UBFObservationTool* GetObservationTool() const { return ObservationTool; }

	/** The places and the phrases for the comrades. */
	UBFCommsTool* GetCommsTool() const { return CommsTool; }
	/** What is seen once out of the game: how it happened, then the comrades. */
	UBFWatchTool* GetWatchTool() const { return WatchTool; }

	/** Shows a short message on the mission display. */
	void ShowNotice(const FText& Text, EBFNotice Tone);
	const FText& GetNotice() const { return Notice; }
	EBFNotice GetNoticeTone() const { return NoticeTone; }
	/** Seconds since the last message appeared. */
	float GetNoticeAge() const;

	/** A message of the match for this player only (the objective found, the defuser down...), with its sound. */
	UFUNCTION(Client, Reliable)
	void Client_Notice(const FText& Text, EBFNotice Tone);

	// ---- the choices before a round (the pick screen calls these) ----
	void PickOperator(FName Callsign);
	/** One of the main weapons of the operator. */
	void PickWeapon(int32 Weapon);
	void PickSite(int32 Site);
	void PickEntry(int32 Entry);
	void PickCarrier();
	void PickReady();
	/** The ban phase: the team's vote (None: no ban); bLock confirms it. */
	void PickBan(FName Callsign, bool bLock);
	bool IsPickScreenOpen() const { return PickScreen.IsValid(); }

	/** TAB held: the table of the match. */
	bool IsScoreboardOpen() const { return bScoreboard; }

	/** The ranked points of this match, once it is over (bCareerRecorded). */
	bool HasCareerResult() const { return bCareerRecorded; }
	int32 GetCareerBefore() const { return CareerBefore; }
	int32 GetCareerChange() const { return CareerChange; }
	bool WasPlacement() const { return bCareerPlacement; }
	/** Placement matches played after this one (out of UBFCareer::PlacementMatches). */
	int32 GetCareerPlacement() const { return CareerPlacement; }

	/** A drone or a camera of the enemy has identified this player. */
	UFUNCTION(Client, Reliable)
	void Client_Identified();
	/** Seconds since that happened (very large when it never did). */
	float GetIdentifiedAge() const;

	/** Enter, once the mission is over. */
	void ConfirmPlayAgain();

	/** Opens or closes the pause menu (Esc / P). Pauses the game only when playing alone. */
	void TogglePauseMenu();
	bool IsPauseMenuOpen() const { return PauseMenu.IsValid(); }

	/** Console and automated screenshots: "BFPauseMenu 1" opens the pause menu, "BFPauseMenu 0" closes it. */
	UFUNCTION(Exec)
	void BFPauseMenu(int32 bOpen);

	/** Console and automated screenshots: puts the operator at a place of the map (cm), looking in a direction (degrees). */
	UFUNCTION(Exec)
	void BFGoTo(float X, float Y, float Yaw, float Pitch);

	/** Like BFGoTo, with the height too: for a drone, that has to get onto the floor of the house. */
	UFUNCTION(Exec)
	void BFPlace(float X, float Y, float Z, float Yaw, float Pitch);

	/** Console and automated screenshots: the choices of the round. "BFPick 1" picks the second operator, "BFPick -1" says ready. */
	UFUNCTION(Exec)
	void BFPick(int32 Operator);

	/** Console and automated screenshots: "BFScoreboard 1" shows the table of the match, "BFScoreboard 0" hides it. */
	UFUNCTION(Exec)
	void BFScoreboard(int32 bShow);

	/** For the pictures: "BFWeapon TUONO" puts that weapon in the hands of the player's operator. */
	UFUNCTION(Exec)
	void BFWeapon(const FString& Weapon);
	UFUNCTION(Server, Reliable)
	void Server_Weapon(FName Weapon);

	/** For the pictures: points out what the player looks at; says a phrase of the wheel; holds the wheel open; and
	 *  "BFOut" has the nearest enemy take the player out, replay and all. */
	UFUNCTION(Exec)
	void BFPing();
	UFUNCTION(Exec)
	void BFSay(int32 Phrase = 0);
	UFUNCTION(Exec)
	void BFWheel(int32 bOpen = 1);
	UFUNCTION(Exec)
	void BFOut();
	UFUNCTION(Server, Reliable)
	void Server_Out();

	/** Leaves this many seconds to the phase of the mission. */
	UFUNCTION(Exec)
	void BFClock(float Seconds);

	/** "BFBots 0" stops the bots where they are, "BFBots 1" lets them go on. */
	UFUNCTION(Exec)
	void BFBots(int32 bMove);

	/** Hurts the drone or the camera on the screen, otherwise the player's operator: to look at sparks and display. */
	UFUNCTION(Exec)
	void BFHurt(float Damage);

	/** A charge on the wall in front of the camera: Radius is half the width of the opening (cm), Hard 1 cuts steel too. */
	UFUNCTION(Exec)
	void BFBlast(float Radius = 45.f, int32 Hard = 0);
	UFUNCTION(Server, Reliable)
	void Server_Blast(FVector_NetQuantize Start, FVector_NetQuantizeNormal Direction, float Radius, bool bHard);
	/** For the pictures, on the panel in front of the camera (a barricade also when it is not up): 0 whole again, 1 boards up or steel on
	 * this side, 2 a blow, 3 it gives way, 4 the boards or the steel half way, stopped at Amount (0 to 1), 5 breaks the glass. */
	UFUNCTION(Exec)
	void BFPanel(int32 What = 1, float Amount = 0.5f);
	UFUNCTION(Server, Reliable)
	void Server_Panel(FVector_NetQuantize Start, FVector_NetQuantizeNormal Direction, int32 What, float Amount);
	/** "BFDown" puts the player's operator on the floor; "BFDown 1" the nearest comrade, "BFDown 2" the nearest enemy,
	 * "BFDown 3" the nearest comrade, brought in front of the player first (for pictures of the help). */
	UFUNCTION(Exec)
	void BFDown(int32 Who = 0);
	/** Gets the player's operator up from the floor at once ("BFRevive 1": the nearest comrade). */
	UFUNCTION(Exec)
	void BFRevive(int32 Who = 0);
	/** An armour plate on the player's operator ("BFPlate 1": on the nearest comrade). */
	UFUNCTION(Exec)
	void BFPlate(int32 Who = 0);
	/** What: 0 to the floor, 1 up again, 2 a plate. */
	UFUNCTION(Server, Reliable)
	void Server_Life(int32 What, int32 Who);
	/** For the pictures: "BFSend 1 x y z" moves the nearest comrade standing there, "BFSend 2 x y z" the nearest enemy. */
	UFUNCTION(Exec)
	void BFSend(int32 Who, float X, float Y, float Z);
	UFUNCTION(Server, Reliable)
	void Server_Send(int32 Who, FVector Destination);
	/** Holds the trigger for that many seconds, for the pictures. */
	UFUNCTION(Exec)
	void BFFire(float Seconds = 1.f);
	UFUNCTION(Server, Reliable)
	void Server_Fire(float Seconds);

	/** Map loaded by "Torna alla base". */
	UPROPERTY(EditDefaultsOnly, Category = "Menu")
	FString LobbyMap = TEXT("/Game/Maps/L_Lobby");

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void PlayerTick(float DeltaTime) override;

private:
	UFUNCTION(Server, Reliable)
	void Server_PlayAgain();
	UFUNCTION(Server, Reliable)
	void Server_PickOperator(FName Callsign);
	UFUNCTION(Server, Reliable)
	void Server_PickWeapon(int32 Weapon);
	UFUNCTION(Server, Reliable)
	void Server_PickSite(int32 Site);
	UFUNCTION(Server, Reliable)
	void Server_PickEntry(int32 Entry);
	UFUNCTION(Server, Reliable)
	void Server_PickCarrier();
	UFUNCTION(Server, Reliable)
	void Server_PickReady();
	UFUNCTION(Server, Reliable)
	void Server_PickBan(FName Callsign, bool bLock);

	/** Opens the pick screen while the round is being prepared, closes it after. */
	void UpdatePickScreen();
	void OpenPickScreen();
	void ClosePickScreen();
	/** Writes a ranked match into the career on this computer: at its end, or when the player leaves it (a defeat). */
	void RecordCareer(bool bAbandoned);

	UPROPERTY(VisibleAnywhere, Category = "Breachfall")
	TObjectPtr<UBFObservationTool> ObservationTool;
	UPROPERTY(VisibleAnywhere, Category = "Breachfall")
	TObjectPtr<UBFCommsTool> CommsTool;
	UPROPERTY(VisibleAnywhere, Category = "Breachfall")
	TObjectPtr<UBFWatchTool> WatchTool;

	FText Notice;
	EBFNotice NoticeTone = EBFNotice::Info;
	double NoticeTime = -1000.0;
	double IdentifiedTime = -1000.0;

	void OpenPauseMenu();
	void ClosePauseMenu();
	void ReturnToBase();
	void QuitToDesktop();

	TSharedPtr<SBFHud> Hud;
	TSharedPtr<SBFPauseMenu> PauseMenu;
	TSharedPtr<SBFPickScreen> PickScreen;

	bool bScoreboard = false;
	bool bScoreboardForced = false;
	bool bCareerRecorded = false;
	bool bCareerPlacement = false;
	int32 CareerBefore = 0;
	int32 CareerChange = 0;
	int32 CareerPlacement = 0;
};
