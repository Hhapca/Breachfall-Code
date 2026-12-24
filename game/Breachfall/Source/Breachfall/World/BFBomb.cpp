#include "World/BFBomb.h"

#include "Components/BoxComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/CollisionProfile.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Gadgets/BFGadgetLibrary.h"
#include "Game/BFGameMode.h"
#include "Game/BFMatchState.h"
#include "Game/BFPlayerState.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Net/UnrealNetwork.h"
#include "Player/BFCharacter.h"
#include "UObject/ConstructorHelpers.h"
#include "World/BFDefuser.h"

#define LOCTEXT_NAMESPACE "BFBomb"

namespace BFBombLook
{
	/** The light on the panel, in the frame of the case. */
	const FVector LedPlace(16.f, 9.f, 28.f);
}

ABFBomb::ABFBomb()
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = true;
	SetNetUpdateFrequency(4.f);

	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);

	Case = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Case"));
	Case->bAffectDistanceFieldLighting = false; // its light changes the material: the room's map would be drawn again at every blink
	Case->SetupAttachment(Root);
	Case->SetCollisionProfileName(UCollisionProfile::NoCollision_ProfileName);
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (Cube.Succeeded())
	{
		Case->SetStaticMesh(Cube.Object);
	}

	Block = CreateDefaultSubobject<UBoxComponent>(TEXT("Block"));
	Block->SetupAttachment(Root);
	Block->SetBoxExtent(0.5f * CaseSize());
	Block->SetRelativeLocation(FVector(0.f, 0.f, 0.5f * CaseSize().Z));
	Block->SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName);

	// what the interaction key looks for: a little larger than the case, so that it is easy to aim at
	Hitbox = CreateDefaultSubobject<UBoxComponent>(TEXT("Hitbox"));
	Hitbox->SetupAttachment(Root);
	Hitbox->SetBoxExtent(0.5f * CaseSize() + FVector(6.f));
	Hitbox->SetRelativeLocation(FVector(0.f, 0.f, 0.5f * CaseSize().Z));
	Hitbox->SetCollisionProfileName(TEXT("NoCollision"));
	Hitbox->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Hitbox->SetCollisionResponseToAllChannels(ECR_Ignore);
	Hitbox->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);

	Led = CreateDefaultSubobject<UPointLightComponent>(TEXT("Led"));
	Led->SetupAttachment(Root);
	Led->SetRelativeLocation(BFBombLook::LedPlace + FVector(0.f, 0.f, 2.f));
	Led->SetLightColor(FLinearColor(1.f, 0.08f, 0.05f));
	Led->SetIntensityUnits(ELightUnits::Candelas);
	Led->SetIntensity(0.f);
	Led->SetAttenuationRadius(70.f);
	Led->SetSourceRadius(0.4f);
	Led->SetCastShadows(false);
}

void ABFBomb::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ABFBomb, bArmed);
	DOREPLIFETIME(ABFBomb, Letter);
}

void ABFBomb::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	const UBFGadgetLibrary* Library = UBFGadgetLibrary::Get();
	if (Library && Library->BombCase)
	{
		Case->SetStaticMesh(Library->BombCase);
		Case->SetRelativeTransform(FTransform::Identity);
	}
	else
	{
		// without the model: a dark case of the right size
		Case->SetRelativeTransform(FTransform(FRotator::ZeroRotator, FVector(0.f, 0.f, 0.5f * CaseSize().Z), CaseSize() / 100.f));
		if (UMaterialInstanceDynamic* Paint = Case->CreateDynamicMaterialInstance(0))
		{
			Paint->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.035f, 0.04f, 0.035f));
		}
	}
	ApplyArmed();
}

void ABFBomb::Reset()
{
	Super::Reset();
	if (HasAuthority())
	{
		SetArmed(false, 0);
	}
}

void ABFBomb::SetArmed(bool bNew, int32 Index)
{
	if (!HasAuthority())
	{
		return;
	}
	bArmed = bNew;
	Letter = static_cast<uint8>(FMath::Clamp(Index, 0, 1));
	Blink = 0.f;
	ApplyArmed();
	ForceNetUpdate();
}

void ABFBomb::OnRep_Armed()
{
	ApplyArmed();
}

void ABFBomb::ApplyArmed()
{
	// the bombs of the other sites are not in the house in this round
	SetActorHiddenInGame(!bArmed);
	SetActorEnableCollision(bArmed);
	SetActorTickEnabled(bArmed);
	if (!bArmed)
	{
		SetLedLit(false);
	}
}

void ABFBomb::SetLedLit(bool bLit)
{
	if (bLit == bLedLit)
	{
		return;
	}
	bLedLit = bLit;
	Led->SetIntensity(bLit ? 1.2f : 0.f);
	if (const UBFGadgetLibrary* Library = UBFGadgetLibrary::Get(); Library && Case->GetStaticMesh() == Library->BombCase)
	{
		const int32 Slot = Case->GetMaterialIndex(TEXT("Spia"));
		if (Slot != INDEX_NONE)
		{
			Case->SetMaterial(Slot, bLit ? Library->LedOn : Library->LedOff);
		}
	}
}

void ABFBomb::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	// a short red blink every second and a half; twice as fast with a defuser at work on it
	const ABFMatchState* Match = ABFMatchState::Get(this);
	const bool bUnderAttack = Match && Match->GetPhase() == EBFPhase::Planted && Match->GetDefuser() && Match->GetDefuser()->GetBomb() == this;
	const float Period = bUnderAttack ? 0.6f : 1.5f;
	Blink = FMath::Fmod(Blink + DeltaSeconds, Period);
	SetLedLit(Blink < 0.12f);
}

FText ABFBomb::GetLetter() const
{
	return Letter == 0 ? LOCTEXT("A", "A") : LOCTEXT("B", "B");
}

FVector ABFBomb::GetSightPoint() const
{
	return GetActorTransform().TransformPosition(FVector(0.f, 0.f, CaseSize().Z * 0.8f));
}

bool ABFBomb::CanInteract(const ACharacter* User) const
{
	const ABFCharacter* Operator = Cast<ABFCharacter>(User);
	const ABFMatchState* Match = ABFMatchState::Get(this);
	if (!bArmed || !Operator || Operator->IsDown() || Operator->GetSide() != EBFSide::Attack || !Match || Match->GetPhase() != EBFPhase::Action)
	{
		return false;
	}
	const ABFPlayerState* State = Operator->GetPlayerState<ABFPlayerState>();
	return State && State->CarriesDefuser();
}

FText ABFBomb::GetInteractPrompt(const ACharacter* User) const
{
	return FText::Format(LOCTEXT("Plant", "TIENI PREMUTO: DISINNESCATORE SULL'ORDIGNO {0}"), GetLetter());
}

FText ABFBomb::GetHoldText(const ACharacter* User) const
{
	return LOCTEXT("Planting", "PIAZZO IL DISINNESCATORE");
}

void ABFBomb::Interact(ACharacter* User)
{
	if (ABFGameMode* Mode = GetWorld()->GetAuthGameMode<ABFGameMode>())
	{
		Mode->NotePlanted(this, Cast<ABFCharacter>(User));
	}
}

#undef LOCTEXT_NAMESPACE
