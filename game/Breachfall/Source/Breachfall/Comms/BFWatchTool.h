#pragma once

#include "Comms/BFReplay.h"
#include "Components/ActorComponent.h"
#include "CoreMinimal.h"
#include "BFWatchTool.generated.h"

class ABFCharacter;
class ABFPlayerController;

/**
 * What a player sees once their operator is out of the game: first how it happened, through the eyes of who did it, then
 * the comrades still in the fight, one at a time, through theirs. The drones and the cameras (UBFObservationTool) come
 * before it whenever they are open. The server decides who is watched; the replay is played on the player's machine, with
 * a stand-in in the place of their own body, which in the meantime lies where it fell.
 */
UCLASS()
class BREACHFALL_API UBFWatchTool : public UActorComponent
{
	GENERATED_BODY()

public:
	UBFWatchTool();
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	/** The comrade whose eyes the player is looking through, or null. */
	ABFCharacter* GetWatched() const { return Watched; }
	bool IsReplaying() const { return bPlaying; }
	const FBFReplayClip& GetClip() const { return Clip; }
	/** 0 to 1. */
	float GetReplayAlpha() const { return Clip.GetLength() > 0.f ? FMath::Clamp(PlayTime / Clip.GetLength(), 0.f, 1.f) : 0.f; }
	/** The comrades who can be watched now. */
	TArray<ABFCharacter*> GetMates() const;

	/** The keys of whoever is out: the next (+1) or previous (-1) comrade, and past the replay. */
	void RequestStep(int32 Direction);
	void RequestSkip();

	// ---- server ----
	void Step(int32 Direction);
	void Skip();
	/** The player has opened a drone or a camera: nothing else is on the screen. */
	void GiveWay();

	/** Without a replay to show, the player looks at their own fall for this long. */
	static constexpr float FallSeconds = 2.2f;
	/** After the one being watched goes out as well. */
	static constexpr float LingerSeconds = 1.4f;

protected:
	UFUNCTION(Server, Reliable) void Server_Step(int32 Direction);
	UFUNCTION(Server, Reliable) void Server_Skip();
	UFUNCTION(Client, Reliable) void Client_Play(const FBFReplayClip& NewClip);
	UFUNCTION(Client, Reliable) void Client_Stop();
	UFUNCTION() void OnRep_Watched(ABFCharacter* Before);

private:
	ABFPlayerController* GetPlayer() const;
	/** Server: who is out watches; whoever is not has their own eyes back. */
	void Decide(float DeltaTime);
	void Watch(ABFCharacter* Mate);
	void EndReplay();

	// ---- the player's machine ----
	void StartPlaying();
	void KeepPlaying(float DeltaTime);
	void StopPlaying();
	/** The arms of a comrade are made the first time they are watched. */
	void ShowArms(ABFCharacter* Of, bool bShow) const;
	void CutPicture() const;

	UPROPERTY(ReplicatedUsing = OnRep_Watched)
	TObjectPtr<ABFCharacter> Watched;

	/** Server. */
	float OutTime = 0.f;
	float GoneTime = 0.f;
	float ReplayLeft = 0.f;
	bool bSeenReplay = false;
	bool bWatching = false;

	/** The player's machine (on the same machine as the server when playing alone). */
	UPROPERTY(Transient) FBFReplayClip Clip;
	UPROPERTY(Transient) TObjectPtr<ABFCharacter> StandIn;
	TArray<TWeakObjectPtr<AActor>> Hidden;
	bool bPlaying = false;
	bool bStandInFell = false;
	float PlayTime = 0.f;
};
