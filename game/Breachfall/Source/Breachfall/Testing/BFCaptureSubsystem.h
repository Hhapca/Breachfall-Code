#pragma once

#include "CoreMinimal.h"
#include "Containers/Ticker.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "BFCaptureSubsystem.generated.h"

class ACameraActor;

/**
 * Automated visual test: when the game is started with -BFCaptureDir=<folder>, it waits until
 * shaders, assets and distance fields have finished building, then saves one PNG for every
 * CameraActor tagged "BFShot" (second tag = file name), writes capture.json and, with
 * -BFCaptureExit, quits. -BFPlayerShots="30_partita=BFGoTo 0 0 90 0;31_pausa=BFPauseMenu 1" adds pictures
 * taken from the player's eyes with the interface, each after a console command (BFClick and BFKey give real
 * clicks and keys; "32_sparo@0.05=BFMouse left down" takes the picture that many seconds after the command);
 * -BFOnlyPlayerShots leaves out the cameras.
 * Used by tools/screenshot.ps1 so every milestone has visual proof.
 */
UCLASS()
class BREACHFALL_API UBFCaptureSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	/** Shaders, assets or distance fields are still being built: what is on the screen is not yet what it will be. */
	static bool IsEngineBusy();

private:
	enum class EStage : uint8 { WaitWorld, WaitBuild, Position, Settle, Save, Finish, Done };

	bool Tick(float DeltaSeconds);
	void GatherShots();
	void WriteManifest() const;

	FTSTicker::FDelegateHandle TickHandle;
	EStage Stage = EStage::WaitWorld;

	FString CaptureDir;
	bool bExitWhenDone = false;
	float SettleSeconds = 5.f;
	float TimeoutSeconds = 1200.f;

	float Elapsed = 0.f;
	float StageTime = 0.f;
	float QuietTime = 0.f;
	/** How long the current shot has waited for a face on screen to finish a blink. */
	float BlinkWait = 0.f;
	int32 FramesInStage = 0;
	int32 ShotIndex = 0;

	/**
	 * One photograph. Camera tags after the name are options:
	 *   "UI"          the picture includes the interface (menus, name plates)
	 *   "Exec=<cmd>"  console command run before the picture, e.g. "Exec=BFMenuSettings 1"
	 */
	struct FShot
	{
		TWeakObjectPtr<ACameraActor> Camera;
		FString Name;
		FString File;
		FString Exec;
		/** Seconds after the command; below zero: when everything has settled. */
		float Moment = -1.f;
		bool bShowUI = false;
		bool bSaved = false;
		/** Frames drawn while it settled, and how long they took: how heavy the view is. */
		int32 Frames = 0;
		float Seconds = 0.f;
	};
	TArray<FShot> Shots;
};
