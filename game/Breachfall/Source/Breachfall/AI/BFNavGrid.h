#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "BFNavGrid.generated.h"

/**
 * The bots' map of where an operator can walk. The ground is split in columns of 20 cm; each one is looked at the first
 * time a way crosses it, from the sky down, and remembers every floor a person can stand on: the cellar, the room above
 * it, the gallery, the roof. Stairs are ramps that join them. Doors count as free, since a bot opens them; a wall counts
 * as it is now, and a wall blown open has its columns looked at again. FindPath gives the shortest way (A*, kept away from
 * the walls where there is room), with the corners cut where the line is free.
 */
UCLASS()
class BREACHFALL_API UBFNavGrid : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	static UBFNavGrid* Get(const UObject* WorldContext);

	/** A way from one place to another, as points to walk to: the last one is To, or the free place nearest to it. */
	bool FindPath(const FVector& From, const FVector& To, TArray<FVector>& OutPath);
	/** Whether an operator can stand at a place (its height: the feet, or anything up to the chest). */
	bool IsFree(const FVector& Where);
	/** Something has changed in this box (a wall blown open, a new round): its columns are looked at again. */
	void Invalidate(const FBox& Box);
	/** Forgets everything, the size of the map included. */
	void Reset();
	/** Looks at columns nobody has asked for yet, for about so many milliseconds, those of the house first: no search has
	 *  to do it in the middle of a fight. True once the whole map is known. */
	bool Warm(float Milliseconds);
	/** What the map knows of a place, and what is in the way there: for the tests. */
	FString Describe(const FVector& Where);
	/** Places where a person can stand that it knows of, and the columns looked at so far. */
	int32 GetPlaceCount() const { return Cells.Num(); }
	int32 GetKnownCount() const { return Known; }
	int32 GetColumnCount() const { return Columns.Num(); }

	/** The side of a column (cm). */
	static constexpr float CellSize = 20.f;
	/** The step a person climbs without jumping (cm), a little below the movement component's. */
	static constexpr float MaxStep = 40.f;

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	/** A place to stand. */
	struct FCell
	{
		float Z = 0.f;
		int32 Column = INDEX_NONE;
		/** How many of the eight columns around it have no place to step to; -1: not counted yet. */
		int8 Crowd = -1;
	};
	/** Its places are Cells[First .. First + Count), from the highest down. */
	struct FColumn
	{
		int32 First = INDEX_NONE;
		uint8 Count = 0;
		uint8 Room = 0;
		bool bKnown = false;
	};
	/** What the last search knew of a place. */
	struct FVisit
	{
		float Cost = 0.f;
		int32 Parent = INDEX_NONE;
		uint32 Seen = 0;
		uint32 Closed = 0;
	};

	bool Prepare();
	int32 ColumnOf(const FVector& Where) const;
	FVector2D MiddleOf(int32 Column) const;
	FVector PlaceOf(int32 Cell) const;
	const FColumn& Look(int32 Column);
	/** The floors of a column, from the highest down. It only asks the scene: many can run at once. */
	struct FProbe
	{
		float Floors[8];
		int32 Count = 0;
	};
	void Probe(int32 Column, FProbe& Out) const;
	const FColumn& Keep(int32 Column, const FProbe& Seen);
	/** The place of a column one can step to from a height; INDEX_NONE when there is none. */
	int32 StepTo(float Z, int32 Column);
	/** The place of a column meant by a point: the floor under the feet or the body there. */
	int32 PlaceAt(int32 Column, float Z, bool bLevel = false);
	/** The place nearest to a point, ring by ring; INDEX_NONE if there is none within that many rings. */
	int32 NearestFree(const FVector& Where, int32 Rings);
	int32 NearestFree(const FVector& Where, int32 Rings, bool bLevel, bool bReached);
	/** The way keeps off the walls where it can. */
	int32 Crowding(int32 Cell);
	bool IsLineFree(int32 From, int32 To);
	/** A whole body passes along that line (from floor to floor) without touching a corner. */
	bool IsRoomy(const FVector& From, const FVector& To);
	void CollectIgnored();
	/** The doors standing open now: their leaves are in the way, and one walks around them. */
	void CollectLeaves();
	bool IsLeafAt(int32 Cell) const;
	struct FLeaf
	{
		FVector2D Hinge;
		FVector2D End;
		double Floor;
	};
	TArray<FLeaf> Leaves;
	/** The columns a leaf may touch, marked for the length of a search. */
	TArray<uint8> LeafMarks;
	TArray<int32> LeafColumns;
	/** Measures the map from a few far corners of it, for about until a time: how far each place is from them tells a
	 *  search which way to go, on which storey and by which stairs. True when done. */
	bool Survey(double End);
	/** At least so far (in columns) from a place to the goal of the search, by those measures. */
	float FarFrom(int32 Cell, int32 Goal) const;
	/** The survey has got there: not a hollow behind a sofa or under a flight of stairs. */
	bool IsReached(int32 Cell) const;
	FVisit& Visit(int32 Cell);

	FVector2D Origin = FVector2D::ZeroVector;
	int32 SizeX = 0;
	int32 SizeY = 0;
	float Top = 1200.f;
	float Bottom = -400.f;
	TArray<FColumn> Columns;
	TArray<FCell> Cells;
	TArray<FVisit> Visits;
	uint32 Search = 0;
	int32 Known = 0;
	int32 WarmPass = 0;
	int32 WarmNext = 0;
	struct FOpen
	{
		int32 Cell;
		float Score;
	};
	/** For each corner, the cost from it to every place; the one being measured is the last. */
	TArray<TArray<float>> Corners;
	TArray<FOpen> Front;
	bool bSurveyed = false;
	bool bIgnoredKnown = false;
	/** Pawns and doors: not obstacles for the map. */
	TArray<const AActor*> Ignored;
};
