#include "Gadgets/BFSecurityCamera.h"

#include "Breachfall.h"
#include "Camera/CameraComponent.h"
#include "Camera/CameraTypes.h"
#include "Components/AudioComponent.h"
#include "Components/BoxComponent.h"
#include "Components/MaterialBillboardComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Gadgets/BFGadgetLibrary.h"
#include "Net/UnrealNetwork.h"
#include "Weapons/BFImpactEffect.h"

namespace BFCameraShape
{
	// the same numbers as tools/blender/make_gadgets.py
	const FVector Neck(11.f, 0.f, -5.f);
	const FVector Lens(13.6f, 0.f, 0.4f);
	const FVector Led(12.8f, 2.5f, -2.5f);
	const FVector ShellCentre(6.9f, 0.f, 0.3f);
	const FVector ShellHalf(8.6f, 4.8f, 4.5f);
}

ABFSecurityCamera::ABFSecurityCamera()
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = true;

	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);
	Mount = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mount"));
	Mount->SetupAttachment(Root);
	Mount->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Neck = CreateDefaultSubobject<USceneComponent>(TEXT("Neck"));
	Neck->SetupAttachment(Root);
	Neck->SetRelativeLocation(BFCameraShape::Neck);
	Head = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Head"));
	Head->SetupAttachment(Neck);
	Head->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Head->bAffectDistanceFieldLighting = false; // see BFOperatorBody: it moves all the time
	Head->bAffectDynamicIndirectLighting = false;

	Shell = CreateDefaultSubobject<UBoxComponent>(TEXT("Shell"));
	Shell->SetupAttachment(Neck);
	Shell->SetRelativeLocation(BFCameraShape::ShellCentre);
	Shell->InitBoxExtent(BFCameraShape::ShellHalf);
	Shell->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Shell->SetCollisionResponseToAllChannels(ECR_Ignore);
	Shell->SetCollisionResponseToChannel(BFCollision::Projectile, ECR_Block);
	Shell->SetGenerateOverlapEvents(false);

	Led = CreateDefaultSubobject<UPointLightComponent>(TEXT("Led"));
	Led->SetupAttachment(Neck);
	Led->SetRelativeLocation(BFCameraShape::Led + FVector(1.6f, 0.f, 0.f));
	Led->SetIntensityUnits(ELightUnits::Candelas);
	Led->SetIntensity(0.22f);
	Led->SetLightColor(FLinearColor(1.f, 0.02f, 0.01f));
	Led->SetAttenuationRadius(90.f);
	Led->SetCastShadows(false);
	Led->SetVisibility(false);
	Glow = CreateDefaultSubobject<UMaterialBillboardComponent>(TEXT("Glow"));
	Glow->SetupAttachment(Neck);
	Glow->SetRelativeLocation(BFCameraShape::Led + FVector(0.8f, 0.f, 0.f));
	Glow->SetCastShadow(false);
	Glow->SetOwnerNoSee(true); // not in the way of its own lens
	Glow->SetVisibility(false);

	Eye = CreateDefaultSubobject<UCameraComponent>(TEXT("Eye"));
	Eye->SetupAttachment(Neck);
	Eye->SetRelativeLocation(BFCameraShape::Lens);
	Eye->SetFieldOfView(88.f);
	// cheap security camera: almost no colour, hard contrast, grain, dark corners
	FPostProcessSettings& Look = Eye->PostProcessSettings;
	Look.bOverride_ColorSaturation = true;
	Look.ColorSaturation = FVector4(0.22f, 0.22f, 0.22f, 1.f);
	Look.bOverride_ColorContrast = true;
	Look.ColorContrast = FVector4(1.12f, 1.12f, 1.12f, 1.f);
	Look.bOverride_SceneColorTint = true;
	Look.SceneColorTint = FLinearColor(0.92f, 1.f, 1.03f);
	Look.bOverride_FilmGrainIntensity = true;
	Look.FilmGrainIntensity = 0.8f;
	Look.bOverride_VignetteIntensity = true;
	Look.VignetteIntensity = 0.85f;
	Look.bOverride_SceneFringeIntensity = true;
	Look.SceneFringeIntensity = 0.6f;
	// the sensor gets used to a dark room at once, an eye would need seconds
	Look.bOverride_AutoExposureSpeedUp = true;
	Look.AutoExposureSpeedUp = 20.f;
	Look.bOverride_AutoExposureSpeedDown = true;
	Look.AutoExposureSpeedDown = 20.f;
	Look.bOverride_MotionBlurAmount = true;
	Look.MotionBlurAmount = 0.1f;

	Servo = CreateDefaultSubobject<UAudioComponent>(TEXT("Servo"));
	Servo->SetupAttachment(Neck);
	Servo->bAutoActivate = false;
}

void ABFSecurityCamera::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ABFSecurityCamera, bBroken);
	DOREPLIFETIME(ABFSecurityCamera, Watchers);
	DOREPLIFETIME(ABFSecurityCamera, Aim);
}

void ABFSecurityCamera::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	if (const UBFGadgetLibrary* Library = UBFGadgetLibrary::Get())
	{
		Mount->SetStaticMesh(Library->CameraMount);
		Head->SetStaticMesh(Library->CameraHead);
	}
	Aim = RestAim;
	HeadAim = RestAim;
	ApplyHead();
}

void ABFSecurityCamera::BeginPlay()
{
	Super::BeginPlay();
	if (const UBFGadgetLibrary* Library = UBFGadgetLibrary::Get())
	{
		if (Library->CameraServo)
		{
			Servo->SetSound(Library->CameraServo);
			Servo->AttenuationSettings = UBFGadgetLibrary::QuietAttenuation();
			Servo->SetVolumeMultiplier(0.f);
		}
		FMaterialSpriteElement Halo;
		Halo.Material = Library->LedGlow;
		Halo.BaseSizeX = Halo.BaseSizeY = 5.f; // half of it, in cm: the material makes it wider with the distance
		Glow->SetElements({ Halo });
	}
	ShowLight();
}

void ABFSecurityCamera::ApplyHead()
{
	Neck->SetRelativeRotation(FRotator(HeadAim.Y, HeadAim.X, HeadRoll));
}

void ABFSecurityCamera::Turn(float Right, float Up)
{
	if (HasAuthority() && !bBroken)
	{
		Aim.X = FMath::Clamp(Aim.X + Right, -PanLimit, PanLimit);
		Aim.Y = FMath::Clamp(Aim.Y + Up, TiltMin, TiltMax);
	}
}

void ABFSecurityCamera::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	const FVector2D Before = HeadAim;
	// a small motor: quick, but it does not jump like the hand on the mouse
	HeadAim = FMath::Vector2DInterpTo(HeadAim, Aim, DeltaSeconds, bBroken ? 5.f : 16.f);
	HeadRoll = FMath::FInterpTo(HeadRoll, bBroken ? 17.f : 0.f, DeltaSeconds, 5.f);
	ApplyHead();

	if (Servo->Sound)
	{
		const float Speed = DeltaSeconds > UE_SMALL_NUMBER ? static_cast<float>((HeadAim - Before).Size()) / DeltaSeconds : 0.f;
		const float Volume = bBroken ? 0.f : FMath::Clamp(Speed / 60.f, 0.f, 1.f) * 0.35f;
		Servo->SetVolumeMultiplier(FMath::FInterpTo(Servo->VolumeMultiplier, Volume, DeltaSeconds, 12.f));
		if (Volume > 0.01f && !Servo->IsPlaying())
		{
			Servo->Play();
		}
		else if (Servo->IsPlaying() && Volume <= 0.f && Servo->VolumeMultiplier < 0.01f)
		{
			Servo->Stop();
		}
	}

	if (SparkTime > 0.f)
	{
		// the cut wires spit for a moment
		const float Was = SparkTime;
		SparkTime -= DeltaSeconds;
		if (FMath::FloorToInt32(Was / 0.45f) != FMath::FloorToInt32(FMath::Max(SparkTime, 0.f) / 0.45f))
		{
			ABFImpactEffect::SpawnBurst(GetWorld(), Neck->GetComponentLocation(), -FVector::UpVector, EBFImpact::Electric);
		}
	}
}

void ABFSecurityCamera::CalcCamera(float DeltaTime, FMinimalViewInfo& OutResult)
{
	Super::CalcCamera(DeltaTime, OutResult);
	OutResult.PerspectiveNearClipPlane = 2.f;
}

FTransform ABFSecurityCamera::GetEyeTransform() const
{
	return Eye->GetComponentTransform();
}

void ABFSecurityCamera::AddWatcher(int32 Change)
{
	if (HasAuthority())
	{
		Watchers = FMath::Max(0, Watchers + Change);
		ShowLight();
	}
}

void ABFSecurityCamera::OnRep_Watchers()
{
	ShowLight();
}

bool ABFSecurityCamera::IsLightOn() const
{
	return Led->GetVisibleFlag();
}

void ABFSecurityCamera::ShowLight()
{
	const bool bOn = IsWatched();
	Led->SetVisibility(bOn);
	Glow->SetVisibility(bOn);
	if (const UBFGadgetLibrary* Library = UBFGadgetLibrary::Get())
	{
		UMaterialInterface* Material = bOn ? Library->LedOn : Library->LedOff;
		if (Material && Head->GetStaticMesh())
		{
			Head->SetMaterialByName(TEXT("Led"), Material);
		}
	}
}

float ABFSecurityCamera::TakeDamage(float DamageAmount, const FDamageEvent& DamageEvent, AController* EventInstigator, AActor* DamageCauser)
{
	const float Damage = Super::TakeDamage(DamageAmount, DamageEvent, EventInstigator, DamageCauser);
	if (HasAuthority() && !bBroken && DamageAmount > 0.f)
	{
		Break();
	}
	return Damage;
}

void ABFSecurityCamera::Break()
{
	bBroken = true;
	Aim = FVector2D(HeadAim.X + 14.f, -62.f); // the head hangs from its cable
	OnRep_Broken();
	ForceNetUpdate();
}

void ABFSecurityCamera::Reset()
{
	Super::Reset();
	if (HasAuthority())
	{
		bBroken = false;
		Watchers = 0;
		Aim = RestAim;
		ForceNetUpdate();
	}
	HeadAim = RestAim;
	ApplyHead();
	Repair();
}

void ABFSecurityCamera::Repair()
{
	SparkTime = 0.f;
	Shell->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	const int32 Lens = Head->GetStaticMesh() ? Head->GetMaterialIndex(TEXT("Vetro")) : INDEX_NONE;
	if (Lens != INDEX_NONE)
	{
		Head->SetMaterial(Lens, nullptr); // back to the lens of the model
	}
	ShowLight();
}

void ABFSecurityCamera::OnRep_Broken()
{
	if (!bBroken)
	{
		Repair();
		return;
	}
	ShowLight();
	Shell->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SparkTime = 1.8f;
	if (const UBFGadgetLibrary* Library = UBFGadgetLibrary::Get())
	{
		UBFGadgetLibrary::PlayQuietAt(this, Library->DeviceBreak, GetActorLocation(), 1.f);
		if (Library->LensBroken && Head->GetStaticMesh())
		{
			Head->SetMaterialByName(TEXT("Vetro"), Library->LensBroken);
		}
	}
	ABFImpactEffect::SpawnBurst(GetWorld(), Eye->GetComponentLocation(), Eye->GetForwardVector(), EBFImpact::Electric);
}
