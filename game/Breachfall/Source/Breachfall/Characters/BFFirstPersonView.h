#pragma once

#include "Components/SceneComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "CoreMinimal.h"
#include "BFFirstPersonView.generated.h"

class UPointLightComponent;
class UStaticMesh;
class UStaticMeshComponent;
struct FMinimalViewInfo;

/**
 * The operator's uniform with only the forearms left: the upper arms shrink into the elbows, where a wide jacket would
 * come right in front of the eyes, and everything else to a point behind the shoulders. So the first person wears the
 * same sleeves and gloves as the body, without models of its own.
 */
UCLASS()
class UBFArmsMesh : public USkeletalMeshComponent
{
	GENERATED_BODY()

public:
	virtual void FinalizeBoneTransform() override;
	/** Hides everything but gloves and sleeves. */
	void ShowOnlyArms();

	/** The left hand in the frame of the rifle. */
	FTransform LeftHandPlace = FTransform::Identity;
	/** The left shoulder of who is looking, in the frame of the arms: the clip's own would bring the sleeve before the eyes. */
	FVector LeftShoulder = FVector::ZeroVector;
	/** Where the elbow hangs to, in the frame of the arms. */
	FVector ElbowWay = FVector(0.0, 0.0, -1.0);

private:
	void PlaceLeftArm(TArray<FTransform>& Bones) const;

	/** For each bone: the elbow it shrinks into, itself if it stays, or none if it goes behind the shoulders. */
	TArray<int32> Keeper;
	int32 ShoulderL = INDEX_NONE;
	int32 ShoulderR = INDEX_NONE;
	int32 ElbowL = INDEX_NONE;
	int32 HandL = INDEX_NONE;
	int32 HandR = INDEX_NONE;
	/** The left hand with its fingers; the left forearm without the hand. */
	TArray<int32> HandBones;
	TArray<int32> ForearmBones;
};

/**
 * The arms and the rifle in front of the player's eyes. They are placed from the finished view (Place, called by
 * ABFCharacter::CalcCamera), so they never lag behind the mouse; then come the things that make them alive: the weight
 * of the rifle that follows the view a little late, the steps, the lean, the recoil, the reload.
 */
UCLASS()
class BREACHFALL_API UBFFirstPersonView : public USceneComponent
{
	GENERATED_BODY()

public:
	UBFFirstPersonView();
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	void Dress(FName Callsign);
	void Hide();
	/** The arms and the rifle again, after the floor. */
	void Show();
	bool IsDressed() const { return Arms != nullptr; }
	bool IsShown() const { return IsComponentTickEnabled(); }
	/** The blow of a shot. While a replay is shown only the shots of the replay count. */
	void Shoot(bool bReplay);

	/** Puts arms and rifle in front of a view, and tells the view how to draw them. */
	void Place(float DeltaTime, FMinimalViewInfo& View);

	/** 0 at the hip, 1 with the sight in front of the eye: the crosshair fades with it. */
	float GetAimAlpha() const { return Aim; }

	// ---- tuning: the rifle in the view (cm: forwards, right, up) ----
	UPROPERTY(EditAnywhere, Category = "First person") FVector HipOffset = FVector(17.f, 9.5f, -21.5f);
	/** From the eye to the sight when aiming. */
	UPROPERTY(EditAnywhere, Category = "First person") float AimDistance = 17.f;
	UPROPERTY(EditAnywhere, Category = "First person") float HipFieldOfView = 66.f;
	UPROPERTY(EditAnywhere, Category = "First person") float AimFieldOfView = 50.f;
	/** How the rifle moves from the hip to change the magazine. */
	UPROPERTY(EditAnywhere, Category = "First person") FVector ReloadOffset = FVector(11.f, -1.f, 8.5f);
	UPROPERTY(EditAnywhere, Category = "First person") FRotator ReloadTurn = FRotator(19.f, -15.f, 32.f);
	/** The player's own left shoulder (forwards, right, up from the eyes): the sleeve comes from there. */
	UPROPERTY(EditAnywhere, Category = "First person") FVector ShoulderInView = FVector(-7.f, -19.f, -36.f);
	/** Drawn this much smaller and closer, so that the barrel does not go into the walls. */
	UPROPERTY(EditAnywhere, Category = "First person") float DepthScale = 0.5f;

private:
	void OnShot() { Shoot(false); }
	/** The eyes show a moment that has passed: what the operator does now is not to be seen. */
	bool IsReplaying() const;
	void StartReload();
	void StartSwap();
	UStaticMeshComponent* MakePart(const TCHAR* Name, UStaticMesh* Mesh, USceneComponent* Parent, FName Bone);

	UPROPERTY(Transient) TObjectPtr<UBFArmsMesh> Arms;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> Rifle;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> Magazine;
	/** The magazine in the left hand while reloading: first the old one, then the new one. */
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> HandMagazine;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> Flash;
	UPROPERTY(Transient) TObjectPtr<UPointLightComponent> FlashLight;

	/** The rifle in the frame of the arms, in the idle pose: what the view is lined up with. */
	FTransform RifleAtRest = FTransform::Identity;
	int32 FramesAtRest = 0;

	float Aim = 0.f;
	float Sprint = 0.f;
	float Low = 0.f;
	/** 1 while the magazine is being changed: the rifle comes up and shows its side. */
	float Reload = 0.f;
	float ReloadTime = -1.f;
	float FlashLeft = 0.f;
	/** A flash is always drawn for one frame, however long the frame is. */
	bool bNewFlash = false;
	FRotator LastView = FRotator::ZeroRotator;
	bool bHasLastView = false;
	/** Lag behind the view: degrees right, up. */
	FVector2D Sway = FVector2D::ZeroVector;
	FVector2D SwayVelocity = FVector2D::ZeroVector;
	float StepPhase = 0.f;
	float Breath = 0.f;
	/** Recoil springs: backwards (cm), up (degrees), side (degrees). */
	FVector Kick = FVector::ZeroVector;
	FVector KickVelocity = FVector::ZeroVector;
	float Fall = 0.f;
};
