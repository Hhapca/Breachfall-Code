#include "World/BFMapInfo.h"

#include "Components/SceneComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"

namespace
{
	TWeakObjectPtr<const ABFMapInfo> GCurrentMap;
}

ABFMapInfo::ABFMapInfo()
{
	PrimaryActorTick.bCanEverTick = false;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
}

void ABFMapInfo::PostInitializeComponents()
{
	Super::PostInitializeComponents();
	if (GetWorld() && GetWorld()->IsGameWorld())
	{
		GCurrentMap = this;
	}
}

const ABFMapInfo* ABFMapInfo::Current()
{
	return GCurrentMap.Get();
}

void ABFMapInfo::Choose(const UWorld* World)
{
	GCurrentMap = nullptr;
	if (World && World->IsGameWorld())
	{
		for (TActorIterator<ABFMapInfo> It(World); It; ++It)
		{
			GCurrentMap = *It;
			return;
		}
	}
}

bool ABFMapInfo::IsInside(const TArray<FVector2D>& Outline, const FVector2D& Where)
{
	bool bInside = false;
	for (int32 Index = 0, Last = Outline.Num() - 1; Index < Outline.Num(); Last = Index++)
	{
		const FVector2D& A = Outline[Index];
		const FVector2D& B = Outline[Last];
		if ((A.Y > Where.Y) != (B.Y > Where.Y) && Where.X < (B.X - A.X) * (Where.Y - A.Y) / (B.Y - A.Y) + A.X)
		{
			bInside = !bInside;
		}
	}
	return bInside;
}

const FBFMapRoom* ABFMapInfo::FindRoom(FName Id) const
{
	return Rooms.FindByPredicate([Id](const FBFMapRoom& Room) { return Room.Id == Id; });
}

const FBFMapRoom* ABFMapInfo::RoomAt(const FVector& Where) const
{
	// a hall two storeys high has a gallery inside its outline: the room with the nearest floor under the place
	const FBFMapRoom* Best = nullptr;
	for (const FBFMapRoom& Room : Rooms)
	{
		if (Where.Z >= Room.MinZ && Where.Z <= Room.MaxZ && (!Best || Room.MinZ > Best->MinZ) && IsInside(Room.Outline, FVector2D(Where)))
		{
			Best = &Room;
		}
	}
	return Best;
}

bool ABFMapInfo::IsOutOfHouse(const FVector& Where) const
{
	return !IsInside(House, FVector2D(Where));
}

FVector ABFMapInfo::MiddleOf(const FBFMapRoom& Room) const
{
	FVector2D Middle = Room.GetBox().GetCenter();
	if (!IsInside(Room.Outline, Middle))
	{
		// a room with an elbow: the middle of its corners' nearest side, pulled inside
		for (const FVector2D& Corner : Room.Outline)
		{
			const FVector2D Try = FMath::Lerp(Middle, Corner, 0.5);
			if (IsInside(Room.Outline, Try))
			{
				Middle = Try;
				break;
			}
		}
	}
	return FVector(Middle, Room.MinZ);
}

FBox2D ABFMapInfo::GetGroundsBox() const
{
	FBox2D Box = GetPlanBox();
	for (const FBFMapEntry& Entry : Entries)
	{
		Box += Entry.Place;
	}
	return Box;
}
