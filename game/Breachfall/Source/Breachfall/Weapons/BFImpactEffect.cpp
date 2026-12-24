#include "Weapons/BFImpactEffect.h"

#include "Audio/BFSoundLibrary.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/DecalComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Gadgets/BFGadgetLibrary.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInterface.h"

ABFImpactEffect::ABFImpactEffect()
{
	PrimaryActorTick.bCanEverTick = true;
	SetReplicates(false);
	auto Make = [this](const TCHAR* Name)
	{
		UInstancedStaticMeshComponent* Part = CreateDefaultSubobject<UInstancedStaticMeshComponent>(Name);
		Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Part->SetGenerateOverlapEvents(false);
		Part->SetCastShadow(false);
		Part->SetCanEverAffectNavigation(false);
		Part->bAffectDistanceFieldLighting = false;
		Part->bAffectDynamicIndirectLighting = false;
		Part->NumCustomDataFloats = 4; // colour and opacity (or heat)
		return Part;
	};
	Solids = Make(TEXT("Solids"));
	SetRootComponent(Solids);
	Hot = Make(TEXT("Hot"));
	Hot->SetupAttachment(Solids);
	Puffs = Make(TEXT("Puffs"));
	Puffs->SetupAttachment(Solids);
	Loose = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Loose"));
	Loose->SetupAttachment(Solids);
	Loose->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Loose->SetGenerateOverlapEvents(false);
	Loose->SetCastShadow(false); // a casing is too small for its shadow to be seen, and moving shadows cost
	Loose->SetVisibility(false);
}

ABFImpactEffect* ABFImpactEffect::Make(UWorld* World, const FVector& Location)
{
	const UBFGadgetLibrary* Library = UBFGadgetLibrary::Get();
	if (!World || !World->IsGameWorld() || World->GetNetMode() == NM_DedicatedServer || !Library || !Library->Quad || !Library->Chip)
	{
		return nullptr;
	}
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	ABFImpactEffect* Effect = World->SpawnActor<ABFImpactEffect>(Location, FRotator::ZeroRotator, Params);
	if (Effect)
	{
		Effect->Solids->SetStaticMesh(Library->Chip);
		Effect->Hot->SetStaticMesh(Library->Chip);
		Effect->Hot->SetMaterial(0, Library->SparkMaterial);
		Effect->Puffs->SetStaticMesh(Library->Quad);
		Effect->Puffs->SetMaterial(0, Library->DustMaterial);

		FHitResult Floor;
		FCollisionQueryParams Query(SCENE_QUERY_STAT(BFImpactFloor), false);
		if (World->LineTraceSingleByChannel(Floor, Location + FVector(0.f, 0.f, 1.f), Location - FVector(0.f, 0.f, 400.f), ECC_Visibility, Query))
		{
			Effect->FloorZ = static_cast<float>(Floor.ImpactPoint.Z);
		}
	}
	return Effect;
}

EBFImpact ABFImpactEffect::KindOf(FName Surface)
{
	static const TMap<FName, EBFImpact> Kinds = {
		{ TEXT("Wood"), EBFImpact::Wood }, { TEXT("Metal"), EBFImpact::Sparks }, { TEXT("Glass"), EBFImpact::Glass },
		{ TEXT("Grass"), EBFImpact::Grass }, { TEXT("Asphalt"), EBFImpact::Sparks }, { TEXT("Brick"), EBFImpact::Brick } };
	const EBFImpact* Found = Kinds.Find(Surface);
	return Found ? *Found : EBFImpact::Dust;
}

void ABFImpactEffect::SpawnBurst(UWorld* World, const FVector& Location, const FVector& Normal, EBFImpact Kind)
{
	ABFImpactEffect* Effect = Make(World, Location);
	if (!Effect)
	{
		return;
	}
	struct FRecipe
	{
		int32 Crumbs, Sparks, Puffs;
		FLinearColor Crumb, Puff;
		float CrumbSize, PuffSize, PuffOpacity, Speed;
	};
	const FRecipe Recipe = [Kind]() -> FRecipe
	{
		switch (Kind)
		{
		case EBFImpact::Sparks: return { 3, 14, 2, FLinearColor(0.10f, 0.10f, 0.10f), FLinearColor(0.30f, 0.30f, 0.30f), 0.5f, 7.f, 0.40f, 330.f };
		case EBFImpact::Brick: return { 14, 0, 5, FLinearColor(0.44f, 0.16f, 0.08f), FLinearColor(0.56f, 0.43f, 0.33f), 0.9f, 12.f, 0.90f, 240.f };
		case EBFImpact::Wood: return { 12, 0, 4, FLinearColor(0.32f, 0.17f, 0.07f), FLinearColor(0.56f, 0.45f, 0.32f), 1.0f, 8.f, 0.50f, 210.f };
		case EBFImpact::Grass: return { 12, 0, 3, FLinearColor(0.10f, 0.11f, 0.03f), FLinearColor(0.20f, 0.15f, 0.09f), 0.9f, 11.f, 0.70f, 260.f };
		case EBFImpact::Glass: return { 10, 0, 1, FLinearColor(0.60f, 0.72f, 0.74f), FLinearColor(0.75f, 0.80f, 0.82f), 0.7f, 6.f, 0.28f, 230.f };
		case EBFImpact::Electric: return { 7, 22, 3, FLinearColor(0.03f, 0.03f, 0.035f), FLinearColor(0.12f, 0.12f, 0.13f), 0.8f, 10.f, 0.70f, 290.f };
		case EBFImpact::Cloth: return { 5, 0, 3, FLinearColor(0.10f, 0.09f, 0.07f), FLinearColor(0.20f, 0.17f, 0.14f), 0.5f, 8.f, 0.50f, 130.f };
		default: return { 12, 0, 7, FLinearColor(0.62f, 0.55f, 0.45f), FLinearColor(0.80f, 0.75f, 0.67f), 0.9f, 12.f, 1.f, 240.f };
		}
	}();

	for (int32 Index = 0; Index < Recipe.Crumbs; ++Index)
	{
		FBit Bit;
		Bit.Location = Location + Normal * 1.f;
		Bit.Velocity = FMath::VRandCone(Normal, 0.95f) * Recipe.Speed * FMath::FRandRange(0.3f, 1.1f);
		Bit.Rotation = FRotator(FMath::FRandRange(-180.f, 180.f), FMath::FRandRange(-180.f, 180.f), 0.f);
		Bit.Spin = FRotator(FMath::FRandRange(-900.f, 900.f), FMath::FRandRange(-900.f, 900.f), 0.f);
		const float Size = Recipe.CrumbSize * FMath::FRandRange(0.4f, 1.3f);
		// splinters of wood are long, crumbs are not
		Bit.Scale = Kind == EBFImpact::Wood ? FVector(Size * 2.6f, Size * 0.5f, Size * 0.4f) : FVector(Size, Size * FMath::FRandRange(0.5f, 1.f), Size * FMath::FRandRange(0.4f, 0.9f));
		Bit.Color = Recipe.Crumb * FMath::FRandRange(0.7f, 1.15f);
		Bit.Life = FMath::FRandRange(1.1f, 2.2f);
		Bit.bBounce = true;
		Effect->Add(Bit);
	}
	for (int32 Index = 0; Index < Recipe.Sparks; ++Index)
	{
		FBit Bit;
		Bit.Location = Location + Normal * 0.6f;
		Bit.Velocity = FMath::VRandCone(Normal, 1.15f) * FMath::FRandRange(140.f, 620.f);
		const float Thick = FMath::FRandRange(0.10f, 0.20f);
		Bit.Scale = FVector(1.f, Thick, Thick);
		Bit.Color = Kind == EBFImpact::Electric && Index % 3 == 0 ? FLinearColor(0.35f, 0.65f, 1.f) : FLinearColor(1.f, 0.55f, 0.18f);
		Bit.Life = FMath::FRandRange(0.16f, 0.5f);
		Bit.Drag = 1.6f;
		Bit.bStreak = true;
		Bit.bBounce = true;
		Effect->Add(Bit);
	}
	for (int32 Index = 0; Index < Recipe.Puffs; ++Index)
	{
		// half of the dust is blown straight out of the hole and opens like a plume, half hangs around it
		const bool bPlume = Index % 2 == 1;
		FBit Bit;
		Bit.Location = Location + Normal * FMath::FRandRange(1.f, 4.f);
		Bit.Velocity = FMath::VRandCone(Normal, bPlume ? 0.25f : 0.6f) * (bPlume ? FMath::FRandRange(150.f, 330.f) : FMath::FRandRange(20.f, 80.f));
		const float Size = Recipe.PuffSize * (bPlume ? FMath::FRandRange(0.35f, 0.6f) : FMath::FRandRange(0.6f, 1.1f));
		Bit.Scale = FVector(Size);
		Bit.Growth = bPlume ? FMath::FRandRange(2.6f, 4.2f) : FMath::FRandRange(1.2f, 2.2f);
		Bit.Rotation.Roll = FMath::FRandRange(0.f, 360.f);
		Bit.Color = Recipe.Puff;
		Bit.Color.A = Recipe.PuffOpacity * (bPlume ? 0.75f : 1.f);
		Bit.Life = bPlume ? FMath::FRandRange(0.5f, 1.f) : FMath::FRandRange(1.1f, 2.2f);
		Bit.Gravity = -12.f;
		Bit.Drag = 4.2f;
		Bit.bPuff = true;
		Effect->Add(Bit);
	}
	Effect->Draw();
}

void ABFImpactEffect::SpawnBlast(UWorld* World, const FVector& Location, const FVector& Way, float Size)
{
	ABFImpactEffect* Effect = Make(World, Location);
	if (!Effect)
	{
		return;
	}
	const FVector Out = Way.IsNearlyZero() ? FVector::UpVector : Way.GetSafeNormal();
	auto Around = [&Location, Size](float Reach) { return Location + FMath::VRand() * Reach * Size * FMath::FRand(); };
	for (int32 Index = 0; Index < 170; ++Index)
	{
		// pieces of board and plaster, a few as large as a hand
		FBit Bit;
		const bool bLarge = Index % 9 == 0;
		const float Side = (bLarge ? FMath::FRandRange(4.f, 9.f) : FMath::FRandRange(0.6f, 2.8f)) * FMath::Sqrt(Size);
		Bit.Location = Around(45.f);
		Bit.Velocity = FMath::VRandCone(Out, 0.75f) * FMath::FRandRange(180.f, bLarge ? 760.f : 1250.f) + FVector(0.f, 0.f, FMath::FRandRange(0.f, 190.f));
		Bit.Rotation = FRotator(FMath::FRandRange(-180.f, 180.f), FMath::FRandRange(-180.f, 180.f), 0.f);
		Bit.Spin = FRotator(FMath::FRandRange(-900.f, 900.f), FMath::FRandRange(-900.f, 900.f), FMath::FRandRange(-500.f, 500.f));
		Bit.Scale = FVector(Side, Side * FMath::FRandRange(0.4f, 1.f), Side * FMath::FRandRange(0.12f, 0.4f));
		Bit.Color = (Index % 4 == 0 ? FLinearColor(0.30f, 0.17f, 0.08f) : FLinearColor(0.66f, 0.63f, 0.58f)) * FMath::FRandRange(0.6f, 1.1f);
		Bit.Life = FMath::FRandRange(2.2f, 5.f);
		Bit.Drag = 0.5f;
		Bit.bBounce = true;
		Effect->Add(Bit);
	}
	for (int32 Index = 0; Index < 130; ++Index)
	{
		FBit Bit;
		Bit.Location = Around(25.f);
		Bit.Velocity = FMath::VRandCone(Out, 1.0f) * FMath::FRandRange(300.f, 2100.f);
		const float Thick = FMath::FRandRange(0.16f, 0.42f);
		Bit.Scale = FVector(1.f, Thick, Thick);
		Bit.Color = FLinearColor(1.f, FMath::FRandRange(0.38f, 0.66f), 0.16f);
		Bit.Life = FMath::FRandRange(0.25f, 1.5f);
		Bit.Drag = 1.5f;
		Bit.bStreak = true;
		Bit.bBounce = true;
		Effect->Add(Bit);
	}
	for (int32 Index = 0; Index < 46; ++Index)
	{
		// the front of the cloud runs ahead and stops, the rest hangs in the room
		const bool bFront = Index % 3 == 0;
		FBit Bit;
		Bit.Location = Around(50.f);
		Bit.Velocity = FMath::VRandCone(Out, bFront ? 0.5f : 1.2f) * FMath::FRandRange(bFront ? 500.f : 90.f, bFront ? 1300.f : 420.f);
		Bit.Scale = FVector(FMath::FRandRange(26.f, 58.f) * Size);
		Bit.Growth = FMath::FRandRange(1.6f, 3.4f);
		Bit.Rotation.Roll = FMath::FRandRange(0.f, 360.f);
		const float Grey = FMath::FRandRange(0.42f, 0.72f);
		Bit.Color = FLinearColor(Grey, Grey * 0.95f, Grey * 0.88f, bFront ? 0.55f : 0.8f);
		Bit.Life = FMath::FRandRange(1.6f, 4.5f);
		Bit.Gravity = -9.f;
		Bit.Drag = 3.4f;
		Bit.bPuff = true;
		Effect->Add(Bit);
	}
	Effect->Draw();
}

void ABFImpactEffect::SpawnTracer(UWorld* World, const FVector& From, const FVector& To)
{
	const FVector Along = To - From;
	const float Length = static_cast<float>(Along.Size());
	ABFImpactEffect* Effect = Length > 250.f ? Make(World, From) : nullptr;
	if (!Effect)
	{
		return;
	}
	if (const UBFGadgetLibrary* Library = UBFGadgetLibrary::Get(); Library->TracerMaterial)
	{
		Effect->Hot->SetMaterial(0, Library->TracerMaterial);
	}
	FBit Bit;
	const float Streak = FMath::Min(Length * 0.5f, 420.f);
	Bit.Location = From + Along * (0.5f * FMath::FRandRange(0.5f, 1.2f));
	Bit.Rotation = Along.Rotation();
	Bit.Scale = FVector(Streak, 0.35f, 0.35f);
	Bit.Color = FLinearColor(1.f, 0.72f, 0.38f);
	Bit.Life = 0.05f;
	Bit.Gravity = 0.f;
	Bit.Velocity = FVector::ZeroVector;
	Bit.bStreak = true;
	Effect->Add(Bit);
	Effect->Draw();
}

void ABFImpactEffect::SpawnCasing(UWorld* World, const FTransform& Where, const FVector& Velocity)
{
	if (const UBFGadgetLibrary* Library = UBFGadgetLibrary::Get())
	{
		SpawnFalling(World, Library->Casing, Where, Velocity, 3.5f, UBFSoundLibrary::Pick(Library->Casings), false);
	}
}

void ABFImpactEffect::SpawnFalling(UWorld* World, UStaticMesh* Mesh, const FTransform& Where, const FVector& Velocity, float Seconds,
	USoundBase* FloorSound, bool bLieOnSide)
{
	ABFImpactEffect* Effect = Mesh ? Make(World, Where.GetLocation()) : nullptr;
	if (!Effect)
	{
		return;
	}
	Effect->Loose->SetStaticMesh(Mesh);
	Effect->Loose->SetVisibility(true);
	Effect->FloorSound = FloorSound;
	FBit Bit;
	Bit.Location = Where.GetLocation();
	Bit.Rotation = Where.Rotator();
	Bit.Velocity = Velocity;
	// a light case tumbles, a magazine hardly turns
	Bit.Spin = bLieOnSide ? FRotator(FMath::FRandRange(-60.f, 60.f), FMath::FRandRange(-60.f, 60.f), 160.f) : FRotator(FMath::FRandRange(-1400.f, 1400.f), FMath::FRandRange(-700.f, 700.f), 0.f);
	Bit.RestRoll = bLieOnSide ? 90.f : 0.f;
	Bit.Scale = FVector(1.f);
	Bit.Color = FLinearColor::White;
	Bit.Life = Seconds;
	Bit.bBounce = true;
	Bit.bLoose = true;
	Bit.Bounces = -1; // one bounce more than a crumb
	Effect->Add(Bit);
	Effect->Draw();
}

void ABFImpactEffect::BulletHit(UWorld* World, const FVector& Location, const FVector& Normal, FName Surface, UPrimitiveComponent* On)
{
	const EBFImpact Kind = KindOf(Surface);
	SpawnBurst(World, Location, Normal, Kind);
	if (const UBFSoundLibrary* Sounds = UBFSoundLibrary::Get())
	{
		if (const FBFSurfaceSounds* Entry = Sounds->FindSurfaceByName(Surface))
		{
			UBFSoundLibrary::PlayAt(World, UBFSoundLibrary::Pick(Entry->Impacts), Location, 0.6f, FMath::FRandRange(1.05f, 1.3f));
		}
	}
	const UBFGadgetLibrary* Library = UBFGadgetLibrary::Get();
	if (!Library || Library->BulletHoles.IsEmpty() || !On || Kind == EBFImpact::Glass || Kind == EBFImpact::Grass)
	{
		return;
	}
	// 0: plaster and concrete; 1: wood; 2: metal; 3: brick
	const int32 Which = FMath::Min(Kind == EBFImpact::Wood ? 1 : Kind == EBFImpact::Sparks ? 2 : Kind == EBFImpact::Brick ? 3 : 0, Library->BulletHoles.Num() - 1);
	const float Size = (Which == 1 ? 2.8f : Which == 2 ? 2.2f : 4.6f) * FMath::FRandRange(0.85f, 1.15f);
	FRotator Into = (-Normal).Rotation();
	// wood splits along its grain, which in doors and frames runs up and down
	Into.Roll = Which == 1 ? 90.f + FMath::FRandRange(-5.f, 5.f) : FMath::FRandRange(0.f, 360.f);
	if (UDecalComponent* Hole = UGameplayStatics::SpawnDecalAttached(Library->BulletHoles[Which], FVector(2.5f, Size, Size), On, NAME_None, Location, Into, EAttachLocation::KeepWorldPosition, 45.f))
	{
		Hole->SetFadeScreenSize(0.0015f);
		Hole->SetFadeOut(42.f, 3.f, false);
	}
}

void ABFImpactEffect::WarmUp(UWorld* World)
{
	const UBFGadgetLibrary* Library = UBFGadgetLibrary::Get();
	if (!Library || !World || !World->IsGameWorld() || World->GetNetMode() == NM_DedicatedServer)
	{
		return;
	}
	const FVector Below(0.f, 0.f, -5000.f);
	SpawnBurst(World, Below, FVector::UpVector, EBFImpact::Electric); // crumbs, sparks and dust together
	SpawnTracer(World, Below, Below + FVector(1000.f, 0.f, 0.f));
	SpawnCasing(World, FTransform(Below), FVector::ZeroVector);
	for (UMaterialInterface* Hole : Library->BulletHoles)
	{
		UGameplayStatics::SpawnDecalAtLocation(World, Hole, FVector(5.f), Below, FRotator::ZeroRotator, 3.f);
	}
}

void ABFImpactEffect::Add(FBit Bit)
{
	Bits.Add(MoveTemp(Bit));
}

void ABFImpactEffect::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	for (FBit& Bit : Bits)
	{
		Bit.Age += DeltaSeconds;
		Bit.Velocity *= FMath::Max(0.f, 1.f - Bit.Drag * DeltaSeconds);
		Bit.Velocity.Z -= Bit.Gravity * DeltaSeconds;
		Bit.Location += Bit.Velocity * DeltaSeconds;
		Bit.Rotation += Bit.Spin * DeltaSeconds;
		if (Bit.bBounce && Bit.Location.Z < FloorZ + 0.4f && Bit.Velocity.Z < 0.f)
		{
			Bit.Location.Z = FloorZ + 0.4f;
			if (FloorSound)
			{
				UBFGadgetLibrary::PlayQuietAt(this, FloorSound, Bit.Location, 0.45f);
				FloorSound = nullptr;
			}
			if (++Bit.Bounces > 1 || FMath::Abs(Bit.Velocity.Z) < 25.f)
			{
				Bit.Velocity = FVector::ZeroVector;
				Bit.Spin = FRotator::ZeroRotator;
				Bit.Gravity = 0.f;
				Bit.bBounce = false;
				Bit.Rotation = FRotator(0.f, Bit.Rotation.Yaw, Bit.RestRoll);
			}
			else
			{
				Bit.Velocity = FVector(Bit.Velocity.X * 0.45f, Bit.Velocity.Y * 0.45f, -Bit.Velocity.Z * 0.32f);
				Bit.Spin *= 0.5f;
			}
		}
	}
	Bits.RemoveAll([](const FBit& Bit) { return Bit.Age >= Bit.Life; });
	if (Bits.IsEmpty())
	{
		Destroy();
		return;
	}
	Draw();
}

void ABFImpactEffect::Draw()
{
	FVector Eye = GetActorLocation() + FVector(100.f, 0.f, 0.f);
	if (const APlayerController* Player = GetWorld()->GetFirstPlayerController(); Player && Player->PlayerCameraManager)
	{
		Eye = Player->PlayerCameraManager->GetCameraLocation();
	}
	for (UInstancedStaticMeshComponent* Part : { Solids.Get(), Hot.Get(), Puffs.Get() })
	{
		if (Part->GetInstanceCount() > 0) // an empty one has nothing to send to the graphics card again
		{
			Part->ClearInstances();
		}
	}
	for (const FBit& Bit : Bits)
	{
		const float Left = 1.f - FMath::Clamp(Bit.Age / Bit.Life, 0.f, 1.f);
		if (Bit.bLoose)
		{
			Loose->SetWorldTransform(FTransform(Bit.Rotation, Bit.Location, Bit.Scale * FMath::Min(1.f, Left * 12.f)));
			continue;
		}
		FVector Scale = Bit.Scale * (1.f + Bit.Growth * (1.f - Left * Left));
		FRotator Rotation = Bit.Rotation;
		float Opacity = Bit.Color.A;
		UInstancedStaticMeshComponent* Part = Solids;
		if (Bit.bPuff)
		{
			// always facing the eye; it appears at once and fades slowly
			const float Spin = Bit.Rotation.Roll;
			Rotation = (Eye - Bit.Location).Rotation();
			Rotation.Roll = Spin;
			Opacity *= Left * FMath::Sqrt(Left);
			Part = Puffs;
		}
		else if (Bit.bStreak)
		{
			if (!Bit.Velocity.IsNearlyZero())
			{
				Rotation = Bit.Velocity.Rotation();
				Scale.X = FMath::Clamp(static_cast<float>(Bit.Velocity.Size()) * 0.013f, 0.3f, 6.f);
			}
			Opacity = Left;
			Part = Hot;
		}
		else
		{
			Scale *= FMath::Min(1.f, Left * 5.f); // crumbs vanish by shrinking in the last moment
		}
		const int32 Index = Part->AddInstance(FTransform(Rotation, Bit.Location, Scale), true);
		Part->SetCustomDataValue(Index, 0, Bit.Color.R);
		Part->SetCustomDataValue(Index, 1, Bit.Color.G);
		Part->SetCustomDataValue(Index, 2, Bit.Color.B);
		Part->SetCustomDataValue(Index, 3, Opacity, true);
	}
}
