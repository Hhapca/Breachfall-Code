#pragma once

#include "Camera/CameraActor.h"
#include "Containers/Ticker.h"
#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "BFFilmSubsystem.generated.h"

class ABFCharacter;
class ABFDrone;
class ABFSecurityCamera;
class ABFWall;
class FJsonObject;
class UInstancedStaticMeshComponent;
class ULocalLightComponent;
class USoundBase;

/**
 * The film camera: when the game is started with -BFFilm=<script.json> -BFFilmOut=<folder> it plays the takes of the script
 * one after the other and writes every frame of them (PNG), however long a frame takes: the clock of the game goes on by
 * the same step each time, so the picture is as smooth as the script asks on any computer. A take says where the camera
 * goes, who is on the set (seen, only as a shadow, or not at all), where they run, whom they aim at and when they shoot or
 * fall (the operators are the game's, with its bullets, its flashes and its falls: only their mind is the script), which walls blow up and when, the light, the snow.
 * There is no loudspeaker in slow motion: the sounds the game would play are written to sounds.csv, with where and when,
 * and the editor of the film puts them back (tools/trailer).
 *   -BFFilmTakes=a01,b02   only the takes whose name begins like that
 *   -BFFilmEvery=12        a rehearsal: only one picture in twelve is kept
 */
UCLASS()
class BREACHFALL_API UBFFilmSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	/** Notes a sound the game plays while a film is being taken; nothing otherwise. Falloff: how far it is heard (cm). */
	static void NoteSound(const USoundBase* Sound, const FVector& Location, float Volume, float Pitch, float Falloff);

private:
	enum class EStage : uint8 { WaitWorld, WaitBuild, WaitPhase, Settle, Roll, Finish, Done };

	/** A line of numbers at a time: the first is the time. */
	struct FTrack
	{
		TArray<TArray<double>> Keys;
		bool bLinear = false;
		bool IsEmpty() const { return Keys.IsEmpty(); }
		/** The values at a time, smooth through the keys (without the time). */
		TArray<double> At(double Time) const;
	};
	struct FCue
	{
		double Time = 0.0;
		FString Command;
	};
	struct FPlayer
	{
		TWeakObjectPtr<ABFCharacter> Operator;
		TSharedPtr<FJsonObject> Part;
		/** What they have to look at: [t, who of the cast] or [t, x, y, z]; the last one whose time has come counts. */
		TArray<TArray<double>> Eyes;
		/** Where they go: [t, x, y]. */
		FTrack Path;
	};
	struct FRise
	{
		TWeakObjectPtr<ABFWall> Wall;
		FVector Toward = FVector::ZeroVector;
		double Start = 0.0;
		double Seconds = 1.0;
	};
	struct FGlow
	{
		TWeakObjectPtr<ULocalLightComponent> Light;
		float Strength = 0.f;
		double Start = 0.0;
		double End = 1.0e9;
		float Strobe = 0.f;
		/** A flash dies away by this rate; 0: a lamp. */
		float Fade = 0.f;
	};
	struct FPan
	{
		TWeakObjectPtr<ABFSecurityCamera> Eye;
		float Right = 0.f;
		float Up = 0.f;
		double End = 0.0;
	};
	struct FFlake
	{
		FVector Place = FVector::ZeroVector;
		FVector Drift = FVector::ZeroVector;
		float Size = 1.f;
		float Phase = 0.f;
	};

	bool Tick(float DeltaSeconds);
	void SetUpTake();
	void ClearTake();
	void ApplyFrame(double Time);
	void RunCue(const FString& Command, double Time);
	void MoveCast(double Time);
	void MoveDrone(double Time);
	void MoveCamera(double Time);
	void MoveFlakes();
	void Dress(ABFCharacter* Operator, const FString& How) const;
	void Stow(ABFCharacter* Operator) const;
	/** The direction an actor of the film has to look in now; false: nobody told them. */
	bool WhereToLook(const FPlayer& Each, FRotator& Out) const;
	void Direct(const TArray<FString>& Part);
	void ApplyLook(const FJsonObject& Look);
	ABFWall* FindPanel(const FVector& Where, bool bBoards) const;
	void AddFlash(const FVector& Where, float Candelas, const FLinearColor& Color, float Radius, float Fade, double Time);
	void ThrowPieces(const FVector& Where, const FVector& Way, float Size, int32 Count);
	void OnPicture(int32 Width, int32 Height, const TArray<FColor>& Colors);
	void Say(const FString& Line);
	static FTrack ReadTrack(const FJsonObject& From, const TCHAR* Name);
	static TArray<double> ReadNumbers(const FJsonObject& From, const TCHAR* Name);

	FTSTicker::FDelegateHandle TickHandle;
	FDelegateHandle PictureHandle;
	EStage Stage = EStage::WaitWorld;
	FString OutDir;
	TArray<TSharedPtr<FJsonObject>> Takes;
	int32 TakeIndex = INDEX_NONE;
	TSharedPtr<FJsonObject> Take;
	FString TakeName;
	int32 Every = 1;
	double Step = 1.0 / 60.0;
	double StageTime = 0.0;
	double QuietSince = 0.0;
	int32 Frame = 0;
	int32 Frames = 0;
	/** The seconds that have passed for whoever is in the picture: fewer than those of the film in slow motion. */
	double Clock = 0.0;
	/** The number of the picture asked for, -1 when none is. */
	int32 Wanted = INDEX_NONE;
	bool bWithInterface = false;

	FTrack CameraKeys;
	FTrack FollowKeys;
	FTrack DronePath;
	FTrack Speed;
	FTrack Focus;
	FTrack Exposure;
	TArray<FCue> Cues;
	int32 NextCue = 0;
	TArray<FPlayer> Crew;
	TArray<FRise> Rises;
	TArray<FGlow> Glows;
	TArray<FPan> Pans;
	TArray<FFlake> Flakes;
	FVector FlakeBox = FVector::ZeroVector;
	float Hand = 0.f;
	float Jolt = 0.f;
	FRotator FollowYaw = FRotator::ZeroRotator;
	bool bFollowing = false;

	UPROPERTY(Transient) TObjectPtr<ACameraActor> Camera;
	UPROPERTY(Transient) TObjectPtr<ABFDrone> Drone;
	UPROPERTY(Transient) TObjectPtr<UInstancedStaticMeshComponent> Snow;
	UPROPERTY(Transient) TArray<TObjectPtr<AActor>> Props;
	/** What a take has changed in the light of the level: put back at its end. */
	TArray<TFunction<void()>> Undo;
	FString SoundLog;
	FString ViewLog;
	TSharedPtr<FThreadSafeCounter> Writing;
	static UBFFilmSubsystem* Rolling;
};
