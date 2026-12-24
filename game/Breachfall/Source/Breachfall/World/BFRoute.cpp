#include "World/BFRoute.h"

#include "Components/SceneComponent.h"
#include "EngineUtils.h"

ABFRoute::ABFRoute()
{
	PrimaryActorTick.bCanEverTick = false;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
}

const ABFRoute* ABFRoute::Find(const UWorld* World, EBFSide Side, int32 Number, bool bForDrone)
{
	// its own route, or else one of the side's in turn: five players share the routes of two
	TArray<const ABFRoute*> Others;
	for (TActorIterator<ABFRoute> It(World); It; ++It)
	{
		if (It->Side == Side && It->bForDrone == bForDrone && !It->Points.IsEmpty())
		{
			if (It->Number == Number)
			{
				return *It;
			}
			Others.Add(*It);
		}
	}
	Others.Sort([](const ABFRoute& A, const ABFRoute& B) { return A.Number < B.Number; });
	return Others.IsEmpty() ? nullptr : Others[FMath::Abs(Number) % Others.Num()];
}
