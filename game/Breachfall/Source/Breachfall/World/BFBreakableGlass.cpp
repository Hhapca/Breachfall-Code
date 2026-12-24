#include "World/BFBreakableGlass.h"

#include "Audio/BFSoundLibrary.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/CollisionProfile.h"
#include "Engine/DamageEvents.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Gadgets/BFGadgetLibrary.h"
#include "Materials/MaterialInterface.h"
#include "Net/UnrealNetwork.h"
#include "TimerManager.h"
#include "UObject/ConstructorHelpers.h"

ABFBreakableGlass::ABFBreakableGlass()
{
	PrimaryActorTick.bCanEverTick = false;
	bReplicates = true;

	static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeMesh(TEXT("/Engine/BasicShapes/Cube.Cube"));
	ShardMesh = CubeMesh.Object;

	Pane = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Pane"));
	RootComponent = Pane;
	Pane->SetStaticMesh(CubeMesh.Object);
	Pane->SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName);
	Pane->SetCanEverAffectNavigation(false);
	Pane->SetCastShadow(false); // clear glass: let the sun through
	Pane->bAffectDistanceFieldLighting = false;

	Teeth = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Teeth"));
	Teeth->SetupAttachment(Pane);
	Teeth->SetUsingAbsoluteScale(true);
	Teeth->SetCollisionProfileName(UCollisionProfile::NoCollision_ProfileName);
	Teeth->SetCanEverAffectNavigation(false);
	Teeth->SetCastShadow(false);
	Teeth->bAffectDistanceFieldLighting = false;
	Teeth->SetVisibility(false);
}

void ABFBreakableGlass::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	Pane->SetRelativeScale3D(FVector(Thickness, Width, Height) / 100.f);
	if (GlassMaterial)
	{
		Pane->SetMaterial(0, GlassMaterial);
	}
}

void ABFBreakableGlass::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ABFBreakableGlass, bBroken);
	DOREPLIFETIME(ABFBreakableGlass, BreakPoint);
	DOREPLIFETIME(ABFBreakableGlass, BreakDirection);
}

float ABFBreakableGlass::TakeDamage(float DamageAmount, FDamageEvent const& DamageEvent, AController* EventInstigator, AActor* DamageCauser)
{
	const float Applied = Super::TakeDamage(DamageAmount, DamageEvent, EventInstigator, DamageCauser);
	if (DamageAmount <= 0.f || bBroken || !HasAuthority())
	{
		return Applied;
	}

	FVector Point = GetActorLocation();
	FVector Direction = GetActorForwardVector();
	if (DamageEvent.IsOfType(FPointDamageEvent::ClassID))
	{
		const FPointDamageEvent& PointEvent = static_cast<const FPointDamageEvent&>(DamageEvent);
		Point = PointEvent.HitInfo.bBlockingHit ? FVector(PointEvent.HitInfo.ImpactPoint) : Point;
		Direction = PointEvent.ShotDirection;
	}
	else if (DamageCauser)
	{
		Direction = (GetActorLocation() - DamageCauser->GetActorLocation()).GetSafeNormal();
	}
	Break(Point, Direction);
	return DamageAmount;
}

void ABFBreakableGlass::Break(const FVector& ImpactPoint, const FVector& Direction)
{
	if (bBroken)
	{
		return;
	}
	bBroken = true;
	BreakPoint = ImpactPoint;
	BreakDirection = Direction.IsNearlyZero() ? GetActorForwardVector() : Direction.GetSafeNormal();
	if (HasAuthority())
	{
		ForceNetUpdate();
	}
	Shatter();
}

void ABFBreakableGlass::OnRep_Broken()
{
	if (bBroken)
	{
		Shatter();
	}
	else
	{
		Mend();
	}
}

void ABFBreakableGlass::Reset()
{
	Super::Reset();
	if (HasAuthority())
	{
		bBroken = false;
		ForceNetUpdate();
	}
	Mend();
}

void ABFBreakableGlass::Mend()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(SettleTimer);
		World->GetTimerManager().ClearTimer(DebrisTimer);
	}
	for (UStaticMeshComponent* Shard : Shards)
	{
		if (Shard)
		{
			Shard->DestroyComponent();
		}
	}
	Shards.Reset();
	Pane->SetVisibility(true);
	Pane->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	Teeth->SetVisibility(false);
}

void ABFBreakableGlass::Shatter()
{
	if (Shards.Num() > 0)
	{
		return; // already shattered on this machine
	}
	Pane->SetVisibility(false);
	Pane->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	UWorld* World = GetWorld();
	if (!World || !ShardMesh)
	{
		return;
	}
	const UBFGadgetLibrary* Gadgets = UBFGadgetLibrary::Get();
	if (Gadgets && Gadgets->GlassTeeth.Num() > 0)
	{
		// one of the drawings, turned over or not: which one depends on the place, so that it is the same for everybody
		const FVector Where = GetActorLocation();
		const int32 Pick = FMath::Abs(FMath::RoundToInt32(Where.X * 0.1) * 7 + FMath::RoundToInt32(Where.Y * 0.1) * 13 + FMath::RoundToInt32(Where.Z * 0.1) * 5);
		Teeth->SetStaticMesh(Gadgets->GlassTeeth[Pick % Gadgets->GlassTeeth.Num()]);
		if (UMaterialInterface* Look = Gadgets->GlassBroken ? Gadgets->GlassBroken.Get() : GlassMaterial.Get())
		{
			Teeth->SetMaterial(0, Look);
		}
		// drawn 100 x 100 from its lower edge; the scale of the pane does not reach it, its place does
		Teeth->SetRelativeRotation(FRotator(0.f, (Pick / 3) % 2 ? 180.f : 0.f, 0.f));
		Teeth->SetRelativeLocation(FVector(0.f, 0.f, -50.f));
		Teeth->SetWorldScale3D(FVector(Thickness / 0.6f, Width / 100.f, Height / 100.f));
		Teeth->SetVisibility(true);
	}

	// jittered grid over the pane: every cell becomes one shard of irregular size and angle
	const int32 Count = FMath::Clamp(ShardCount, 4, 64);
	const int32 Cols = FMath::Max(2, FMath::RoundToInt(FMath::Sqrt(Count * Width / FMath::Max(Height, 1.f))));
	const int32 Rows = FMath::Max(2, FMath::DivideAndRoundUp(Count, Cols));
	const float CellW = Width / Cols;
	const float CellH = Height / Rows;
	const FTransform PaneTransform = GetActorTransform();
	const FVector Push = FVector(BreakDirection);

	for (int32 Row = 0; Row < Rows && Shards.Num() < Count; ++Row)
	{
		for (int32 Col = 0; Col < Cols && Shards.Num() < Count; ++Col)
		{
			const FVector Local(0.f,
				-Width * 0.5f + (Col + 0.5f) * CellW + FMath::FRandRange(-0.2f, 0.2f) * CellW,
				-Height * 0.5f + (Row + 0.5f) * CellH + FMath::FRandRange(-0.2f, 0.2f) * CellH);
			const FVector Size(Thickness, CellW * FMath::FRandRange(0.45f, 0.95f), CellH * FMath::FRandRange(0.45f, 0.95f));
			const FRotator LocalRotation(0.f, 0.f, FMath::FRandRange(-180.f, 180.f));

			UStaticMeshComponent* Shard = NewObject<UStaticMeshComponent>(this);
			UStaticMesh* Drawn = Gadgets && Gadgets->GlassPieces.Num() > 0 ? Gadgets->GlassPieces[(Row * Cols + Col) % Gadgets->GlassPieces.Num()].Get() : nullptr;
			Shard->SetStaticMesh(Drawn ? Drawn : ShardMesh.Get());
			if (UMaterialInterface* Look = Gadgets && Gadgets->GlassBroken ? Gadgets->GlassBroken.Get() : GlassMaterial.Get())
			{
				Shard->SetMaterial(0, Look);
			}
			Shard->SetMobility(EComponentMobility::Movable);
			Shard->SetCastShadow(false);
			Shard->bAffectDistanceFieldLighting = false;
			Shard->SetCanEverAffectNavigation(false);
			Shard->SetCollisionProfileName(UCollisionProfile::PhysicsActor_ProfileName);
			Shard->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
			Shard->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
			Shard->SetCollisionResponseToChannel(ECC_Visibility, ECR_Ignore);
			// the drawn pieces are about 11 x 11 cm, the plain ones a cube of a metre; the scale of the pane is not theirs
			const FVector Scale = Drawn ? FVector(Thickness / 0.6f, Size.Y / 11.0, Size.Z / 11.0) : Size / 100.0;
			Shard->SetWorldTransform(FTransform(LocalRotation, Local, Scale) * FTransform(PaneTransform.GetRotation(), PaneTransform.GetLocation()));
			Shard->RegisterComponent();
			Shard->SetSimulatePhysics(true);
			// glass is 2.5 g/cm3: a 10 x 10 x 0.6 cm shard weighs 150 g
			Shard->SetMassOverrideInKg(NAME_None, FMath::Max(0.02f, Size.X * Size.Y * Size.Z * 0.0025f), true);

			// stronger push near the impact point, some scatter, and a spin
			const float Distance = FVector::Dist(Shard->GetComponentLocation(), FVector(BreakPoint));
			const float Strength = FMath::Lerp(320.f, 90.f, FMath::Clamp(Distance / 120.f, 0.f, 1.f));
			Shard->AddImpulse(Push * Strength + FMath::VRand() * 55.f + FVector(0.f, 0.f, -40.f), NAME_None, true);
			Shard->AddAngularImpulseInDegrees(FMath::VRand() * 360.f, NAME_None, true);
			Shards.Add(Shard);
		}
	}

	if (const UBFSoundLibrary* Library = UBFSoundLibrary::Get())
	{
		UBFSoundLibrary::PlayAt(this, UBFSoundLibrary::Pick(Library->GlassBreak), FVector(BreakPoint), 1.f, FMath::FRandRange(0.92f, 1.06f));
		TWeakObjectPtr<ABFBreakableGlass> WeakThis(this);
		World->GetTimerManager().SetTimer(DebrisTimer, FTimerDelegate::CreateLambda([WeakThis]()
		{
			const UBFSoundLibrary* Lib = UBFSoundLibrary::Get();
			if (WeakThis.IsValid() && Lib)
			{
				UBFSoundLibrary::PlayAt(WeakThis.Get(), UBFSoundLibrary::Pick(Lib->GlassDebris),
					WeakThis->GetActorLocation() - FVector(0.f, 0.f, WeakThis->Height * 0.5f), 0.7f, FMath::FRandRange(0.95f, 1.05f));
			}
		}), 0.35f, false);
	}
	World->GetTimerManager().SetTimer(SettleTimer, this, &ABFBreakableGlass::SettleShards, FMath::Max(ShardSettleTime, 1.f), false);
}

void ABFBreakableGlass::SettleShards()
{
	// freeze the debris where it fell: no physics cost for the rest of the round
	for (UStaticMeshComponent* Shard : Shards)
	{
		if (Shard)
		{
			Shard->SetSimulatePhysics(false);
			Shard->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		}
	}
}
