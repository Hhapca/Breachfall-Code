#include "World/BFLightSwitch.h"

#include "Audio/BFSoundLibrary.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/CollisionProfile.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Net/UnrealNetwork.h"
#include "UObject/ConstructorHelpers.h"
#include "World/BFLamp.h"

#define LOCTEXT_NAMESPACE "BFLightSwitch"

ABFLightSwitch::ABFLightSwitch()
{
	PrimaryActorTick.bCanEverTick = false;
	bReplicates = true;

	static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeMesh(TEXT("/Game/Meshes/SM_BF_Blocco.SM_BF_Blocco")); // the cube as Nanite

	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;

	Plate = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Plate"));
	Plate->SetupAttachment(Root);
	Plate->SetStaticMesh(CubeMesh.Object);
	Plate->SetRelativeLocation(FVector(0.45f, 0.f, 0.f));
	Plate->SetRelativeScale3D(FVector(0.009f, 0.08f, 0.12f)); // 0.9 x 8 x 12 cm
	Plate->SetCollisionProfileName(UCollisionProfile::NoCollision_ProfileName);
	Plate->SetCanEverAffectNavigation(false);
	Plate->SetCastShadow(false);

	Rocker = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Rocker"));
	Rocker->SetupAttachment(Root);
	Rocker->SetStaticMesh(CubeMesh.Object);
	Rocker->SetRelativeLocation(FVector(1.25f, 0.f, 0.f));
	Rocker->SetRelativeScale3D(FVector(0.008f, 0.026f, 0.048f));
	Rocker->SetCollisionProfileName(UCollisionProfile::NoCollision_ProfileName);
	Rocker->SetMobility(EComponentMobility::Movable);
	Rocker->SetCanEverAffectNavigation(false);
	Rocker->SetCastShadow(false);

	// only the visibility channel (what the interaction trace uses) sees the hitbox
	Hitbox = CreateDefaultSubobject<UBoxComponent>(TEXT("Hitbox"));
	Hitbox->SetupAttachment(Root);
	Hitbox->SetBoxExtent(FVector(4.f, 8.f, 11.f));
	Hitbox->SetRelativeLocation(FVector(3.f, 0.f, 0.f));
	Hitbox->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Hitbox->SetCollisionResponseToAllChannels(ECR_Ignore);
	Hitbox->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	Hitbox->SetCanEverAffectNavigation(false);
}

void ABFLightSwitch::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	if (PlateMaterial)
	{
		Plate->SetMaterial(0, PlateMaterial);
		Rocker->SetMaterial(0, PlateMaterial);
	}
	ApplyVisual();
}

void ABFLightSwitch::Reset()
{
	Super::Reset();
	if (!HasAuthority())
	{
		return;
	}
	bOn = bInitialOn;
	for (ABFLamp* Lamp : Lamps)
	{
		if (Lamp)
		{
			Lamp->SetLightOn(bOn);
		}
	}
	ApplyVisual();
	ForceNetUpdate();
}

void ABFLightSwitch::BeginPlay()
{
	Super::BeginPlay();
	bInitialOn = bOn;
	if (HasAuthority())
	{
		for (ABFLamp* Lamp : Lamps)
		{
			if (Lamp)
			{
				Lamp->SetLightOn(bOn);
			}
		}
	}
	ApplyVisual();
}

void ABFLightSwitch::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ABFLightSwitch, bOn);
}

FText ABFLightSwitch::GetInteractPrompt(const ACharacter* User) const
{
	return bOn ? LOCTEXT("Off", "Spegni luce") : LOCTEXT("On", "Accendi luce");
}

void ABFLightSwitch::Interact(ACharacter* User)
{
	if (!HasAuthority())
	{
		return;
	}
	bOn = !bOn;
	for (ABFLamp* Lamp : Lamps)
	{
		if (Lamp)
		{
			Lamp->SetLightOn(bOn);
		}
	}
	ForceNetUpdate();
	OnRep_On();
}

void ABFLightSwitch::OnRep_On()
{
	ApplyVisual();
	// no click for the initial state a late-joining client receives
	const UWorld* World = GetWorld();
	if (World && World->GetTimeSeconds() > 1.0)
	{
		if (const UBFSoundLibrary* Library = UBFSoundLibrary::Get())
		{
			UBFSoundLibrary::PlayAt(this, UBFSoundLibrary::Pick(bOn ? Library->SwitchOn : Library->SwitchOff),
				GetActorLocation(), 0.8f, FMath::FRandRange(0.97f, 1.03f));
		}
	}
}

void ABFLightSwitch::ApplyVisual()
{
	// rocker pressed at the top when on, at the bottom when off
	Rocker->SetRelativeRotation(FRotator(bOn ? 9.f : -9.f, 0.f, 0.f));
}

#undef LOCTEXT_NAMESPACE
