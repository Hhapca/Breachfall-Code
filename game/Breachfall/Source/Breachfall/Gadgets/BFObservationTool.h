#pragma once

#include "Components/ActorComponent.h"
#include "CoreMinimal.h"
#include "Game/BFMatchTypes.h"
#include "BFObservationTool.generated.h"

class ABFCharacter;
class ABFDrone;
class ABFPlayerController;
class UBFDroneKit;
class UBFInputConfig;
class UEnhancedInputComponent;
struct FInputActionValue;

/**
 * The player's screen on the drones (attack) or the cameras (defence). It lives on the player controller, so it works
 * also before the operator is there and after they are down. It opens a device, moves to the next one, sends it the
 * keys, and identifies the enemy kept under the reticle for half a second. A drone is possessed; a camera only lends
 * its point of view. Meanwhile the operator stands still where the player left them.
 */
UCLASS()
class BREACHFALL_API UBFObservationTool : public UActorComponent
{
	GENERATED_BODY()

public:
	UBFObservationTool();

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	/** Binds the keys of drones and cameras on the controller's input component. */
	void BindKeys(UEnhancedInputComponent* Input);
	/** From now on the keyboard drives the device. */
	void TakeKeys();

	/** What can be opened now, in order: this player's working drones, or the cameras that still work. */
	TArray<AActor*> GetDevices() const;

	bool IsOpen() const { return Device != nullptr; }
	/** The operator the player left to look through the device. */
	ABFCharacter* GetOperator() const { return Operator; }
	AActor* GetDevice() const { return Device; }
	/** False when the device the player is looking through has been destroyed. */
	bool HasSignal() const;
	/** False only while there is no operator to go back to (the drone phase). */
	bool CanClose() const;

	/** Opens the last device used, or goes back to the operator. */
	void Toggle();
	/** Opens the next (+1) or the previous (-1) device. */
	void Step(int32 Direction);

	/** Server: opens a device of the player's side. False when it cannot be opened. */
	bool Open(AActor* NewDevice);
	/** Server: back to the operator, or to nothing when there is none. */
	void Close();
	/** Server: throws one of the carried drones where the operator is looking, without opening it. */
	ABFDrone* ThrowDrone();

	/** Throwing a drone: the operator who is out of the game cannot. */
	void RequestThrow();

	/** 0..1: how long the enemy under the reticle has been held. */
	float GetScan() const { return Scan; }
	AActor* GetScanTarget() const { return ScanTarget.Get(); }
	/** 1 right after an enemy was identified, fading to 0. */
	float GetIdentifiedAlpha() const { return IdentifiedAlpha; }
	/** Seconds since the picture changed: the screen flickers for a moment. */
	float GetSwitchAge() const { return SwitchAge; }

	/** Keeps the key to identify pressed. */
	void SetScanHeld(bool bHeld);

	static constexpr float ScanSeconds = 0.5f;
	static constexpr float ScanHalfAngle = 5.f;
	static constexpr float ScanRange = 3500.f;

protected:
	UFUNCTION(Server, Reliable) void Server_Open(AActor* NewDevice);
	UFUNCTION(Server, Reliable) void Server_Close();
	UFUNCTION(Server, Reliable) void Server_Throw();
	UFUNCTION(Server, Unreliable) void Server_Turn(float Right, float Up);
	UFUNCTION(Server, Reliable) void Server_Identify(AActor* Target);

private:
	void Input_Move(const FInputActionValue& Value);
	void Input_Look(const FInputActionValue& Value);
	void Input_Jump(const FInputActionValue& Value);
	void Input_BoostOn(const FInputActionValue& Value);
	void Input_BoostOff(const FInputActionValue& Value);
	void Input_ScanOn(const FInputActionValue& Value) { SetScanHeld(true); }
	void Input_ScanOff(const FInputActionValue& Value) { SetScanHeld(false); }
	void Input_Previous(const FInputActionValue& Value) { Step(-1); }
	void Input_Next(const FInputActionValue& Value) { Step(1); }
	void Input_Close(const FInputActionValue& Value);
	void Input_Pause(const FInputActionValue& Value);
	void Input_Confirm(const FInputActionValue& Value);
	void Input_Ping(const FInputActionValue& Value);
	void Input_WheelOn(const FInputActionValue& Value);
	void Input_WheelOff(const FInputActionValue& Value);
	void Input_Page(const FInputActionValue& Value);

	UFUNCTION()
	void OnRep_Device();

	ABFPlayerController* GetPlayer() const;
	UBFDroneKit* GetKit() const;
	EBFSide GetSide() const;
	/** Lets go of the current device without choosing where the player goes. */
	void Release();
	void PlayUI(int32 Which) const;

	UPROPERTY(ReplicatedUsing = OnRep_Device)
	TObjectPtr<AActor> Device;

	/** The operator the player left to look through the device. */
	UPROPERTY()
	TObjectPtr<ABFCharacter> Operator;

	UPROPERTY(Transient)
	TObjectPtr<UBFInputConfig> Keys;

	TWeakObjectPtr<AActor> LastDevice;
	TWeakObjectPtr<AActor> ScanTarget;
	FRotator OperatorView = FRotator::ZeroRotator;
	float Scan = 0.f;
	float IdentifiedAlpha = 0.f;
	float SwitchAge = 10.f;
	bool bScanHeld = false;
	/** After an identification the key has to be pressed again. */
	bool bScanSpent = false;
};
