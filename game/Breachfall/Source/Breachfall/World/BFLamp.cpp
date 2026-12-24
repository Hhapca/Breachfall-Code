#include "World/BFLamp.h"

#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Net/UnrealNetwork.h"

ABFLamp::ABFLamp()
{
	PrimaryActorTick.bCanEverTick = false;
	bReplicates = true;

	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	Root->SetMobility(EComponentMobility::Movable);
	RootComponent = Root;

	Fixture = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Fixture"));
	Fixture->SetupAttachment(Root);
	Fixture->SetMobility(EComponentMobility::Movable);
	Fixture->SetCanEverAffectNavigation(false);
	Fixture->SetCastShadow(false); // the shade must not trap its own bulb's light

	Bulb = CreateDefaultSubobject<UPointLightComponent>(TEXT("Bulb"));
	Bulb->SetupAttachment(Root);
	Bulb->SetMobility(EComponentMobility::Movable);
	Bulb->SetCastShadows(true);
	Bulb->bUseInverseSquaredFalloff = true;
}

void ABFLamp::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);

	if (FixtureMesh)
	{
		Fixture->SetStaticMesh(FixtureMesh);
	}
	Fixture->SetRelativeScale3D(FVector(FixtureScale));

	Bulb->SetRelativeLocation(BulbOffset);
	Bulb->SetIntensityUnits(ELightUnits::Lumens);
	Bulb->SetIntensity(Lumens);
	Bulb->SetUseTemperature(true);
	Bulb->SetTemperature(ColorTemperature);
	Bulb->SetAttenuationRadius(Radius);
	Bulb->SetSourceRadius(3.f);      // the filament glass
	Bulb->SetSoftSourceRadius(10.f); // the diffusing shade: softer shadow edges
	Bulb->SetVolumetricScatteringIntensity(0.6f);

	ApplyState();
}

void ABFLamp::BeginPlay()
{
	Super::BeginPlay();
	ApplyState();
}

void ABFLamp::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ABFLamp, bOn);
}

void ABFLamp::SetLightOn(bool bNewOn)
{
	if (bOn == bNewOn)
	{
		return;
	}
	bOn = bNewOn;
	if (HasAuthority())
	{
		ForceNetUpdate();
	}
	ApplyState();
}

void ABFLamp::OnRep_On()
{
	ApplyState();
}

void ABFLamp::ApplyState()
{
	Bulb->SetVisibility(bOn);

	// the emissive shade is a per-instance dynamic material: created in game only, never saved in the map
	const UWorld* World = GetWorld();
	if (!World || !World->IsGameWorld() || !GlowMaterial || GlowSlot.IsNone() || !Fixture->GetStaticMesh())
	{
		return;
	}
	const int32 Slot = Fixture->GetMaterialIndex(GlowSlot);
	if (Slot == INDEX_NONE)
	{
		return;
	}
	if (!GlowInstance)
	{
		GlowInstance = UMaterialInstanceDynamic::Create(GlowMaterial, this);
		Fixture->SetMaterial(Slot, GlowInstance);
	}
	GlowInstance->SetScalarParameterValue(TEXT("Luminance"), bOn ? GlowLuminance : 0.f);
	GlowInstance->SetVectorParameterValue(TEXT("Color"), FLinearColor::MakeFromColorTemperature(ColorTemperature));
}
