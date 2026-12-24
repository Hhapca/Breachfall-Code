#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "World/BFInteractable.h"
#include "BFWall.generated.h"

class UDynamicMeshComponent;
class UInstancedStaticMeshComponent;
class UMaterialInterface;
class UStaticMesh;
class UStaticMeshComponent;

namespace BFWallShape
{
	struct FBoard;
}

/** What a panel is: a partition, a stretch of floor between joists, a hatch in it, the boards over a door or a window. */
UENUM(BlueprintType)
enum class EBFPanel : uint8
{
	Wall,
	Floor,
	Hatch,
	Barricade
};

/** A reinforcement going up: seen by everybody while the key is held. */
USTRUCT()
struct FBFSteelRise
{
	GENERATED_BODY()

	UPROPERTY() bool bOn = false;
	UPROPERTY() int8 Side = 1;
	UPROPERTY() float Seconds = 4.5f;
	/** Server time when it started. */
	UPROPERTY() double Start = 0.0;
};

/** A hole in one layer of a wall: where (cm in the plane of the wall, from its lower left corner), how large, its outline. */
USTRUCT()
struct FBFWallHole
{
	GENERATED_BODY()

	UPROPERTY() FVector2f Centre = FVector2f::ZeroVector;
	UPROPERTY() float Radius = 2.f;
	/** Which layer: ABFWall::FrontSkin, BackSkin, BothSkins or SteelPlate. */
	UPROPERTY() uint8 Layer = 0;
	/** Seeds the jagged outline, so that it is the same on every machine. */
	UPROPERTY() uint16 Seed = 0;
	/** Which way the blow went along the local X (0: not known): there fly the pieces. */
	UPROPERTY() int8 Way = 0;
};

/**
 * A section of an interior wall that can be broken: two skins of plasterboard on wooden studs, with air between them.
 * Every hole is real: a bullet goes through both skins (a small hole where it enters, a larger one where it comes out)
 * and on with less force, a blow with the rifle opens a hole as large as a fist, a charge one a person can pass through.
 * Through the holes the studs and the inside of the skins can be seen, and light, bullets and eyes pass.
 *
 * The defence can reinforce it (the interaction key held for a few seconds, one of the reinforcements of the team): a steel
 * plate on the side of the defender, with bars, ribs and two props to the floor. A reinforced wall stops bullets and blows;
 * a normal charge only tears the plasterboard on the other side, and only a hard breach (gadgets of some attackers, to
 * come) cuts through the steel. Until those exist, a console command makes charges: BFBlast.
 *
 * How it looks (boards snapped one by one, plates, bolts, irons, splinters) is in BFWallShape.h and in the models of
 * UBFGadgetLibrary; none of it changes the rules.
 *
 * The same panel laid flat (the front up) is a floor: boards above, plaster below, and joists that no charge breaks, so
 * that one can see, shoot and drop things through the holes but not go down. A hatch has no joists: enough blows, pellets
 * or a charge and it is gone as a whole, unless the defence has put steel under it. And the boards of a barricade: put up
 * and taken down with the key held, three blows bring them down, bullets leave holes to look through. A panel that is gone
 * keeps its actor: a barricade not put up yet is just that.
 *
 * The section stands on its actor: X across the wall (the front skin at +Thickness/2), Y along it (centred), Z up from
 * the floor. Sections are up to about 1.5 m wide; the map puts them side by side. The outline of each layer is a 2D
 * polygon minus its holes (polygon booleans), triangulated again after each change; the collision follows the triangles.
 */
UCLASS()
class BREACHFALL_API ABFWall : public AActor, public IBFInteractable
{
	GENERATED_BODY()

public:
	ABFWall();

	static constexpr uint8 FrontSkin = 0;
	static constexpr uint8 BackSkin = 1;
	static constexpr uint8 BothSkins = 2;
	static constexpr uint8 SteelPlate = 3;
	static constexpr int32 MaxHoles = 320;
	/** Holes at least this large (cm) cut the studs and let the indirect light through. */
	static constexpr float LargeHole = 16.f;

	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void PostInitializeComponents() override;
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	/** A new round: whole again, without steel. */
	virtual void Reset() override;

	// IBFInteractable: the defence reinforces
	virtual FText GetInteractPrompt(const ACharacter* User) const override;
	virtual bool CanInteract(const ACharacter* User) const override;
	virtual void Interact(ACharacter* User) override;
	virtual float GetHoldSeconds(const ACharacter* User) const override;
	virtual FText GetHoldText(const ACharacter* User) const override;
	virtual void OnHoldStarted(ACharacter* User) override;
	virtual void OnHoldEnded(ACharacter* User, bool bDone) override;
	virtual float GetReach() const override { return Kind == EBFPanel::Hatch ? 235.f : 170.f; }

	/**
	 * Server: a bullet arrives (Hit from a trace that met this wall). Opens its holes and says whether it goes on, with
	 * less force, out of the other side at OutExit; false when the wall (its steel) stops it.
	 */
	bool Shot(const FHitResult& Hit, const FVector& Direction, FVector& OutExit, float Force = 36.f, bool bPellet = false);
	/** Server: a blow with the rifle at Point. */
	void Punch(const FVector& Point, const FVector& Direction);
	/** The boards or hatch still up that a blow from here meets first, holes or not: a foot does not go through the hole of the last one. */
	static ABFWall* FindBoardsAhead(const UWorld* World, const FVector& From, const FVector& Direction, float Range, FVector& OutPoint);
	/** Server: a charge on the wall at Point; Radius is half the width of the opening. A hard breach also cuts steel. */
	void Blast(const FVector& Point, float Radius, bool bHard);
	/** Server: a charge at Point opens every wall section it reaches. Returns how many. */
	static int32 BlastAround(UWorld* World, const FVector& Point, float Radius, bool bHard);
	/** Server: steel on the side of the wall where Toward is. */
	void Reinforce(const FVector& Toward);

	/** Server: the whole panel gives way (a hatch, a barricade); Direction: where the pieces go. */
	void BreakDown(const FVector& Direction);
	/** Server: the boards of a barricade go up, whole. */
	void PutUp();
	/** For the pictures: the boards or the steel on their way up, stopped at Alpha, on the side of Toward. */
	void ShowRise(const FVector& Toward, float Alpha);
	/** Server, at the start of a round: the barricades that begin up are up, or none is. */
	static void PrepareAll(UWorld* World, bool bBarricades);
	/** The barricade over an opening near a place, up or not; null when there is none. */
	static ABFWall* FindBarricade(const UWorld* World, const FVector& Where, float Reach);
	/** Nothing of it is there. */
	bool IsGone() const { return bGone; }
	bool IsBarricade() const { return Kind == EBFPanel::Barricade; }
	/** A floor or a hatch: it lies, its front up. */
	bool IsFlat() const { return Kind == EBFPanel::Floor || Kind == EBFPanel::Hatch; }
	FVector GetMiddle() const { return FromWall(FVector2f(Width * 0.5f, Height * 0.5f), 0.f); }
	/** A reinforcement is going up now: how far (0 to 1). */
	bool IsRising() const { return Rise.bOn; }
	float GetRiseAlpha() const;
	/** What is left of a hatch or of a barricade (0 to 100). */
	float GetStrength() const { return Strength; }

	bool IsReinforced() const { return bReinforced; }
	/** The side of the steel: +1 the front (+X), -1 the back. */
	int32 GetSteelSide() const { return SteelSide; }
	int32 GetHoleCount() const { return Holes.Num(); }
	/** Holes, charges or blows have taken a part of it: it cannot be reinforced any more. */
	bool IsDamaged() const;
	/** The wall can be seen, shot and walked through at this world point (both skins open, no steel). */
	bool IsOpenAt(const FVector& Point) const;
	/** The point is on the steel of a reinforcement. */
	bool IsSteelAt(const FVector& Point) const;
	/** The surface a bullet meets at Point, for its sound and dust. */
	FName GetSurfaceAt(const FVector& Point) const;
	/** Area (cm2) still there of a layer (FrontSkin, BackSkin, SteelPlate): for the tests and the rules. */
	float GetLayerArea(uint8 Layer) const;
	/** The mesh is up to date with the holes and the steel. */
	bool IsBuilt() const { return !bDirty; }
	/** Builds now what is pending (the tests use it; the game does it once a frame). */
	void BuildNow();

	/** The plane of the wall (cm from its lower left corner) and back; Across is the local X. */
	FVector2f ToWall(const FVector& World) const;
	FVector FromWall(const FVector2f& Point, float Across) const;

	UPROPERTY(EditAnywhere, Category = "Wall") EBFPanel Kind = EBFPanel::Wall;
	/** A barricade already up when a round with an objective starts (the windows). */
	UPROPERTY(EditAnywhere, Category = "Wall") bool bStartsUp = false;
	/** A barricade over a window: whoever is on a rope can burst in. */
	UPROPERTY(EditAnywhere, Category = "Wall") bool bWindow = false;
	UPROPERTY(EditAnywhere, Category = "Wall") float Width = 120.f;
	UPROPERTY(EditAnywhere, Category = "Wall") float Height = 290.f;
	UPROPERTY(EditAnywhere, Category = "Wall") float Thickness = 12.f;
	UPROPERTY(EditAnywhere, Category = "Wall") float SkinThickness = 1.5f;
	UPROPERTY(EditAnywhere, Category = "Wall") float StudSpacing = 40.f;
	/** Some walls cannot take a reinforcement (pipes, a window above...). */
	UPROPERTY(EditAnywhere, Category = "Wall") bool bCanReinforce = true;
	/** The rooms on the two sides (front: +X): the bots reinforce the walls of the site they defend. */
	UPROPERTY(EditAnywhere, Category = "Wall") FName RoomFront;
	UPROPERTY(EditAnywhere, Category = "Wall") FName RoomBack;
	UPROPERTY(EditAnywhere, Category = "Wall") TObjectPtr<UMaterialInterface> PaintFront;
	UPROPERTY(EditAnywhere, Category = "Wall") TObjectPtr<UMaterialInterface> PaintBack;
	/** The gypsum of the edges and the paper inside. */
	UPROPERTY(EditAnywhere, Category = "Wall") TObjectPtr<UMaterialInterface> CoreMaterial;
	UPROPERTY(EditAnywhere, Category = "Wall") TObjectPtr<UMaterialInterface> StudMaterial;
	UPROPERTY(EditAnywhere, Category = "Wall") TObjectPtr<UMaterialInterface> SteelMaterial;
	UPROPERTY(EditAnywhere, Category = "Wall") TObjectPtr<UMaterialInterface> FrameMaterial;
	/** Wood along the two faces: X skirting, Y middle of the rail, Z cornice (cm, 0 = none). No body: it only follows the wall. */
	UPROPERTY(EditAnywhere, Category = "Wall") FVector TrimFront = FVector::ZeroVector;
	UPROPERTY(EditAnywhere, Category = "Wall") FVector TrimBack = FVector::ZeroVector;
	/** Wood from floor to ceiling: upright slats of the same moulding, dark between them (tools/unreal/build_rifugio.py does the same on what cannot be broken). */
	UPROPERTY(EditAnywhere, Category = "Wall") bool bPanelledFront = false;
	UPROPERTY(EditAnywhere, Category = "Wall") bool bPanelledBack = false;
	/** A length of moulding along Y, out of the wall along X, foot at Z 0. */
	UPROPERTY(EditAnywhere, Category = "Wall") TObjectPtr<UStaticMesh> TrimMesh;
	UPROPERTY(EditAnywhere, Category = "Wall") TObjectPtr<UMaterialInterface> TrimMaterial;
	/** None: the one of the front. */
	UPROPERTY(EditAnywhere, Category = "Wall") TObjectPtr<UMaterialInterface> TrimBackMaterial;

	UPROPERTY(VisibleAnywhere, Category = "Wall") TObjectPtr<USceneComponent> Root;
	/** The plasterboard and the steel plate. */
	UPROPERTY(VisibleAnywhere, Category = "Wall") TObjectPtr<UDynamicMeshComponent> Skins;
	UPROPERTY(VisibleAnywhere, Category = "Wall") TObjectPtr<UInstancedStaticMeshComponent> Studs;
	/** The frame of the reinforcement: bars across, channels at the ends, ribs on the plate, props to the floor. */
	UPROPERTY(VisibleAnywhere, Category = "Wall") TObjectPtr<UInstancedStaticMeshComponent> Bars;
	UPROPERTY(VisibleAnywhere, Category = "Wall") TObjectPtr<UInstancedStaticMeshComponent> Ribs;
	UPROPERTY(VisibleAnywhere, Category = "Wall") TObjectPtr<UInstancedStaticMeshComponent> Props;
	UPROPERTY(VisibleAnywhere, Category = "Wall") TObjectPtr<UInstancedStaticMeshComponent> Trims;
	UPROPERTY(VisibleAnywhere, Category = "Wall") TObjectPtr<UInstancedStaticMeshComponent> TrimsBack;
	/** The plates of a reinforcement while they slide into place. */
	UPROPERTY(VisibleAnywhere, Category = "Wall") TObjectPtr<UInstancedStaticMeshComponent> Rising;
	/** Hidden blocks that stand for the wall in the indirect lighting (a generated mesh has no distance field). */
	UPROPERTY(VisibleAnywhere, Category = "Wall") TObjectPtr<UInstancedStaticMeshComponent> Proxy;

private:
	UFUNCTION()
	void OnRep_Holes();
	UFUNCTION()
	void OnRep_Steel();

	UFUNCTION()
	void OnRep_Gone();
	UFUNCTION()
	void OnRep_Rise();
	/** Server: a hatch or a barricade loses some of its strength; at the end it gives way. */
	void Weaken(float Amount, const FVector& Direction);
	/** The plates of a reinforcement where they are now, and their sound. */
	void BuildRise();
	/** Splinters and the crash of a panel that gives way; without the crash, the knocks of one put up. */
	void PlayGone(bool bBroken);

	/** Server: a hole in a layer at a point of the plane of the wall. Way: where the blow goes, along the local X. */
	void AddHole(const FVector2f& At, float Radius, uint8 Layer, int8 Way = 0);
	/** The boards of a barricade or of a hatch, the same on every machine. */
	TArray<BFWallShape::FBoard> GetBoards() const;
	/** Nails and angle irons of a barricade, the irons and the ledges of a hatch. */
	void BuildIrons();
	/** What hangs on the wall (actors with the tag BFHung) goes away with the plaster behind it, or when steel is put there; back with the wall. */
	void UpdateHung();
	/** Pieces of board that fly from the panel and stay on the floor for a while; only to be seen. */
	void Scatter(const TArray<FTransform>& Pieces, const FVector& Push);
	void SettlePieces();
	void ClearPieces();
	/** A plate of the steel: its foot at Foot along the local Z, leaning out by Lean degrees, hanging when turned. */
	void PlacePlate(UInstancedStaticMeshComponent* Into, float Out, float Foot, float Tall, float Lean, bool bTurned, float Side) const;
	/** A hole of this layer (or of both skins) is already open at this point. */
	bool IsOpenIn(uint8 Layer, const FVector2f& At) const;
	/** Builds the layers, the studs, the steel frame and the light blockers again from the holes. */
	void Rebuild();
	void BuildStuds();
	void BuildFrame();
	/** Skirting, rail and cornice, cut where the wall is open and taken off where the steel stands. */
	void BuildTrims();
	void BuildProxy();
	/** Dust and noise for the large holes that are new on this machine. */
	void ShowNewHoles();
	void MarkDirty();
	/** Materials, and the models of the reinforcement where they exist. */
	void Dress();
	/** The clank of the steel going up. */
	void PlaySteel();

	UPROPERTY(ReplicatedUsing = OnRep_Holes)
	TArray<FBFWallHole> Holes;
	UPROPERTY(ReplicatedUsing = OnRep_Steel)
	bool bReinforced = false;
	UPROPERTY(ReplicatedUsing = OnRep_Steel)
	int8 SteelSide = 1;

	UPROPERTY(ReplicatedUsing = OnRep_Gone)
	bool bGone = false;
	UPROPERTY(Replicated)
	FVector_NetQuantizeNormal GoneWay = FVector::ForwardVector;
	UPROPERTY(ReplicatedUsing = OnRep_Rise)
	FBFSteelRise Rise;
	/** Who holds the key. */
	TWeakObjectPtr<ACharacter> Riser;
	float Strength = 100.f;
	int32 RiseStage = -1;
	bool bGoneShown = false;

	bool bDirty = true;
	/** Large holes the studs and the light blockers were last built with (-1: never). */
	int32 LargeBuilt = -1;
	/** The steel frame was last built for this (and that many hard holes). */
	bool bFrameBuilt = false;
	int32 FrameHoles = -1;
	int32 TrimsBuilt = -1;
	int32 IronsBuilt = -1;
	struct FHung
	{
		TWeakObjectPtr<AActor> Actor;
		FBox2D Place{ ForceInit }; // on the plane of the wall
		int8 Side = 0;
		bool bAway = false;
	};
	TArray<FHung> Hung;
	bool bHungFound = false;
	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> Flown;
	FTimerHandle SettleTimer;
	int32 Shown = 0;
	bool bSteelShown = false;
	uint16 NextSeed = 1;
	float LayerArea[3] = { 0.f, 0.f, 0.f };
};
