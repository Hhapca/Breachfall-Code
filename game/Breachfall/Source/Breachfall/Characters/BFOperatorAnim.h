#pragma once

#include "Animation/AnimInstance.h"
#include "CoreMinimal.h"
#include "BFOperatorAnim.generated.h"

class UAnimSequence;

/** A clip in the cross-fade, from the oldest to the newest. */
USTRUCT()
struct FBFClipLayer
{
	GENERATED_BODY()

	UPROPERTY() TObjectPtr<UAnimSequence> Clip;
	float Time = 0.f;
	float Rate = 1.f;
	float Weight = 1.f;
	float FadeSeconds = 0.f;
	bool bLoop = true;
};

/**
 * Plays the operators' clips without a Blueprint: each new clip fades in over the ones before. On top of the clips it
 * looks up and down, crouches with the feet on the ground, and keeps the left hand on the handguard of the rifle. The
 * clips come from Epic's mannequin, whose arms are longer than the operators': without this the hand floats beside it.
 */
UCLASS(Transient)
class BREACHFALL_API UBFOperatorAnim : public UAnimInstance
{
	GENERATED_BODY()

public:
	/** Fades to a clip. The same clip again only changes its speed. */
	void Play(UAnimSequence* Clip, float FadeSeconds, float Rate = 1.f, bool bLoop = true, float StartTime = 0.f);
	const UAnimSequence* GetClip() const { return Layers.IsEmpty() ? nullptr : Layers.Last().Clip.Get(); }
	/** Seconds since the newest clip started. */
	float GetClipTime() const { return Layers.IsEmpty() ? 0.f : Layers.Last().Time; }

	/** The rifle in the frame of the right hand, and the left hand on it in the frame of the rifle. */
	static const FTransform& RifleInHand();
	static const FTransform& LeftHandOnRifle();

	/** Along a reload (0..1, 0 when there is none): the left hand in the frame of the rifle, whether the magazine is in
	 *  the rifle, whether the old or the new one is in the hand. The moments are those of build_gadgets.py. */
	static FTransform LeftHandAt(float Alpha);
	static bool IsMagazineIn(float Alpha) { return Alpha < 0.145f || Alpha >= 0.482f; }
	static bool IsMagazineInHand(float Alpha) { return !IsMagazineIn(Alpha) && (Alpha < 0.215f || Alpha > 0.30f); }

	/** Degrees, up. */
	float LookPitch = 0.f;
	/** 0 standing, 1 crouched. */
	float Crouch = 0.f;
	/** -1 left, +1 right. */
	float Lean = 0.f;
	/** 1: the left hand goes to its place on the rifle; 0: it does what the clip says. */
	float LeftHand = 1.f;
	/** That place, in the frame of the rifle. */
	FTransform LeftHandPlace = LeftHandOnRifle();

protected:
	virtual FAnimInstanceProxy* CreateAnimInstanceProxy() override;
	virtual void NativeUpdateAnimation(float DeltaSeconds) override;

private:
	friend struct FBFOperatorAnimProxy;

	UPROPERTY(Transient)
	TArray<FBFClipLayer> Layers;
};
