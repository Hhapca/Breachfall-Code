#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "BFReplay.generated.h"

class ABFCharacter;
class AController;

/** Two operators at one moment: the eyes of who shot, the body of who was hit. */
USTRUCT()
struct FBFReplayFrame
{
	GENERATED_BODY()

	UPROPERTY() FVector_NetQuantize10 Eye = FVector::ZeroVector;
	UPROPERTY() FVector_NetQuantize10 Body = FVector::ZeroVector;
	UPROPERTY() float EyePitch = 0.f;
	UPROPERTY() float EyeYaw = 0.f;
	UPROPERTY() float BodyPitch = 0.f;
	UPROPERTY() float BodyYaw = 0.f;
	/** Half the height of the body's capsule: standing, crouched, lying. */
	UPROPERTY() uint8 HalfHeight = 92;
	UPROPERTY() bool bShot = false;
	UPROPERTY() bool bAim = false;
	/** The body is on the floor. */
	UPROPERTY() bool bDown = false;
};

/** The last seconds of an operator, seen by who took them out. Sent only to the player who went down. */
USTRUCT()
struct FBFReplayClip
{
	GENERATED_BODY()

	UPROPERTY() TObjectPtr<ABFCharacter> Killer;
	UPROPERTY() TObjectPtr<ABFCharacter> Victim;
	UPROPERTY() TArray<FBFReplayFrame> Frames;
	UPROPERTY() FName Weapon;
	/** Metres between the two at the last shot. */
	UPROPERTY() float Distance = 0.f;

	float GetLength() const;
	/** Between two frames, smoothly; bShot when one was fired after Before. */
	FBFReplayFrame At(float Time, float Before) const;
	/** Of the one with the eyes, along the floor (cm/s). */
	float SpeedAt(float Time) const;
	bool IsUsable() const { return Killer && Victim && Killer != Victim && Frames.Num() >= 10; }
};

/**
 * Server: remembers the last seconds of every operator, so that whoever goes down can see how it happened from the
 * other side. Twenty frames a second for a few seconds: a few kilobytes in all.
 */
UCLASS()
class BREACHFALL_API UBFReplayRecorder : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	/** This operator has just gone down by the hand of By (null: nobody, and there is nothing to show). */
	void Prepare(ABFCharacter* Victim, const AController* By);
	/** Takes the clip of an operator, once it is ready (AfterSeconds past the hit). */
	bool TakeClip(ABFCharacter* Victim, FBFReplayClip& Out);
	/** A clip is on its way, or ready. */
	bool Has(const ABFCharacter* Victim) const;

	static constexpr float Step = 0.05f;
	static constexpr float BeforeSeconds = 3.6f;
	static constexpr float AfterSeconds = 0.9f;

private:
	struct FMoment
	{
		FVector Location;
		FVector Eye;
		FRotator View;
		float HalfHeight;
		int32 Magazine;
		FName Weapon;
		bool bShot;
		bool bAim;
		bool bDown;
	};
	struct FInstant
	{
		double Time;
		TMap<TWeakObjectPtr<ABFCharacter>, FMoment> Who;
	};
	struct FWaiting
	{
		TWeakObjectPtr<ABFCharacter> Victim;
		TWeakObjectPtr<ABFCharacter> Killer;
		double Time;
	};

	bool Build(const FWaiting& What, FBFReplayClip& Out) const;

	TArray<FInstant> Past;
	TArray<FWaiting> Waiting;
	/** Ready, until the player takes it. */
	UPROPERTY() TArray<FBFReplayClip> Clips;
	float Next = 0.f;
};
