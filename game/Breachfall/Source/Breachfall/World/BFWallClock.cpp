#include "World/BFWallClock.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"

ABFWallClock::ABFWallClock()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickInterval = 0.1f;

	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;

	auto MakeMesh = [this](const TCHAR* Name, USceneComponent* Parent)
	{
		UStaticMeshComponent* Mesh = CreateDefaultSubobject<UStaticMeshComponent>(Name);
		Mesh->SetupAttachment(Parent);
		Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Mesh->SetCanEverAffectNavigation(false);
		return Mesh;
	};
	auto MakePivot = [this](const TCHAR* Name)
	{
		USceneComponent* Pivot = CreateDefaultSubobject<USceneComponent>(Name);
		Pivot->SetupAttachment(Root);
		Pivot->SetMobility(EComponentMobility::Movable);
		return Pivot;
	};

	Body = MakeMesh(TEXT("Body"), Root);
	Body->SetCollisionProfileName(TEXT("BlockAll"));
	HourPivot = MakePivot(TEXT("HourPivot"));
	MinutePivot = MakePivot(TEXT("MinutePivot"));
	SecondPivot = MakePivot(TEXT("SecondPivot"));
	HourHand = MakeMesh(TEXT("HourHand"), HourPivot);
	MinuteHand = MakeMesh(TEXT("MinuteHand"), MinutePivot);
	SecondHand = MakeMesh(TEXT("SecondHand"), SecondPivot);
	for (UStaticMeshComponent* Hand : { HourHand.Get(), MinuteHand.Get(), SecondHand.Get() })
	{
		Hand->SetMobility(EComponentMobility::Movable);
		Hand->SetCastShadow(true);
		Hand->bAffectDistanceFieldLighting = false; // see BFOperatorBody: it moves all the time
		Hand->bAffectDynamicIndirectLighting = false;
	}
}

FVector ABFWallClock::HandAnglesFor(const FDateTime& Time)
{
	const int32 Hour = Time.GetHour() % 12;
	const int32 Minute = Time.GetMinute();
	const int32 Second = Time.GetSecond();
	return FVector(Hour * 30.0 + Minute * 0.5 + Second / 120.0, Minute * 6.0 + Second * 0.1, Second * 6.0);
}

void ABFWallClock::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);

	Body->SetStaticMesh(BodyMesh);
	HourHand->SetStaticMesh(HourMesh);
	MinuteHand->SetStaticMesh(MinuteMesh);
	SecondHand->SetStaticMesh(SecondMesh);

	Body->SetRelativeScale3D(FVector(MeshScale));
	for (USceneComponent* Pivot : { HourPivot.Get(), MinutePivot.Get(), SecondPivot.Get() })
	{
		Pivot->SetRelativeLocation(DialCenter * MeshScale);
		Pivot->SetRelativeScale3D(FVector(MeshScale));
	}
	for (UStaticMeshComponent* Hand : { HourHand.Get(), MinuteHand.Get(), SecondHand.Get() })
	{
		Hand->SetRelativeLocation(-DialCenter);
	}
	LastSecond = -1;
	ApplyTime(FDateTime::Now());
}

void ABFWallClock::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const FDateTime Now = FDateTime::Now();
	if (Now.GetSecond() != LastSecond)
	{
		ApplyTime(Now);
	}
}

void ABFWallClock::ApplyTime(const FDateTime& Time)
{
	LastSecond = Time.GetSecond();
	const FVector Angles = HandAnglesFor(Time) - ModelHandAngles;
	// seen from the front (+Y), a negative pitch turns a hand clockwise
	HourPivot->SetRelativeRotation(FRotator(-Angles.X, 0.f, 0.f));
	MinutePivot->SetRelativeRotation(FRotator(-Angles.Y, 0.f, 0.f));
	SecondPivot->SetRelativeRotation(FRotator(-Angles.Z, 0.f, 0.f));
}
