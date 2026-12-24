#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "World/BFTypes.h"
#include "BFMapInfo.generated.h"

/** A room, or any named place, of a map: its outline seen from above and the heights it goes from and to. */
USTRUCT(BlueprintType)
struct FBFMapRoom
{
	GENERATED_BODY()

	/** The name the rules, the starts and the walls use ("BILIARDO"). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Room") FName Id;
	/** The name on the displays ("SALA BILIARDO"). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Room") FText Label;
	/** The corners in order; any shape without crossings. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Room") TArray<FVector2D> Outline;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Room") double MinZ = 0.0;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Room") double MaxZ = 300.0;
	/** Which storey, from the lowest (0). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Room") int32 Floor = 0;
	/** An area to take or a hostage to free can be here. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Room") bool bObjective = false;

	FBox2D GetBox() const { return FBox2D(Outline); }
};

/** Two rooms with a bomb each. */
USTRUCT(BlueprintType)
struct FBFMapSite
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Site") FName A;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Site") FName B;
};

/** Where the attackers arrive: its number is the one in the names of the starts (Start_Attack_E<n>_). */
USTRUCT(BlueprintType)
struct FBFMapEntry
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Entry") FText Label;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Entry") FVector2D Place = FVector2D::ZeroVector;
};

/** An opening for the drones at the foot of a wall: a point on the ground on each side of it. */
USTRUCT(BlueprintType)
struct FBFMapHole
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hole") FVector Outside = FVector::ZeroVector;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hole") FVector Inside = FVector::ZeroVector;
};

/**
 * What the game has to know of a map: its rooms on every storey, the sites of the bombs, the ways in, the walls of the
 * house. The script that builds a map places one. A map without it is the villa, whose plan is in the code.
 */
UCLASS()
class BREACHFALL_API ABFMapInfo : public AActor
{
	GENERATED_BODY()

public:
	ABFMapInfo();

	virtual void PostInitializeComponents() override;

	/** The one of the map being played; null in the villa and in the lobby. */
	static const ABFMapInfo* Current();
	/** A new match in this world: its map, or none. */
	static void Choose(const UWorld* World);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Map") FText Title;
	/** The names of the storeys, from the lowest. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Map") TArray<FText> Floors;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Map") TArray<FBFMapRoom> Rooms;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Map") TArray<FBFMapSite> Sites;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Map") TArray<FBFMapEntry> Entries;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Map") TArray<FBFMapHole> Holes;
	/** The outline of the house from above, with a step of ground around it: beyond it one is out of the house. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Map") TArray<FVector2D> House;

	const FBFMapRoom* FindRoom(FName Id) const;
	/** The room or place a point is in; null outside. */
	const FBFMapRoom* RoomAt(const FVector& Where) const;
	bool IsOutOfHouse(const FVector& Where) const;
	/** A point in the middle of a room, a step above its floor: inside it whatever its shape. */
	FVector MiddleOf(const FBFMapRoom& Room) const;
	/** The box around the house and around the house with the ways in, from above. */
	FBox2D GetPlanBox() const { return FBox2D(House); }
	FBox2D GetGroundsBox() const;

	/** A point inside a closed outline. */
	static bool IsInside(const TArray<FVector2D>& Outline, const FVector2D& Where);
};
