#pragma once

#include "Components/ActorComponent.h"
#include "CoreMinimal.h"
#include "Game/BFMatchTypes.h"
#include "BFCommsTool.generated.h"

class ABFPlayerController;

/**
 * How a player talks to the team without a microphone: a place or an enemy pointed out with one key, and the wheel of
 * the ready phrases. It works on foot and through drones and cameras, also for whoever is out of the game. The server
 * looks along the player's own view, so nobody can point out what they are not looking at, and nobody can flood the team.
 */
UCLASS()
class BREACHFALL_API UBFCommsTool : public UActorComponent
{
	GENERATED_BODY()

public:
	UBFCommsTool();
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	// ---- what the keys do ----
	void RequestPing() { Server_Ping(); }
	void RequestSay(int32 Phrase);
	void OpenWheel();
	/** The key let go: says what is chosen, if anything. */
	void CloseWheel(bool bSay = true);
	/** The mouse while the wheel is open (to the right, downwards). */
	void MoveWheel(const FVector2D& Mouse);
	void TurnPage();

	bool IsWheelOpen() const { return bWheel; }
	int32 GetPage() const { return Page; }
	/** The place of the wheel under the pointer, or INDEX_NONE in the middle. */
	int32 GetPlace() const;
	const FVector2D& GetPointer() const { return Pointer; }

	// ---- server ----
	/** Points out what the player is looking at. False when there is nothing, or it is too soon. */
	bool Ping();
	bool Say(int32 Phrase);
	/** Where the player looks from: the device, or the operator on their feet. */
	bool GetEye(FTransform& Out, AActor*& OutFrom) const;

	static constexpr float PingEvery = 0.4f;
	/** At most this many phrases in this many seconds. */
	static constexpr int32 MostPhrases = 4;
	static constexpr float PhrasesIn = 8.f;
	static constexpr float PingRange = 8000.f;

protected:
	UFUNCTION(Server, Reliable) void Server_Ping();
	UFUNCTION(Server, Reliable) void Server_Say(uint8 Phrase);

private:
	ABFPlayerController* GetPlayer() const;
	bool CanTalk(EBFSide& OutSide, FName& OutWho) const;
	/** The point or the enemy along the view, told to the side with a phrase (INDEX_NONE: without). */
	bool PointOut(int32 Phrase);

	bool bWheel = false;
	int32 Page = 0;
	/** Where the pointer is on the wheel: at most 1 from the middle, Y downwards. */
	FVector2D Pointer = FVector2D::ZeroVector;
	/** The newest message this machine has played the sound of. */
	double Heard = -1.0;

	double LastPing = -100.0;
	TArray<double> Said;
};
