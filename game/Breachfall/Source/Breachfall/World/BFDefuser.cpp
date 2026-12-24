#include "World/BFDefuser.h"

#include "Components/BoxComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Gadgets/BFGadgetLibrary.h"
#include "Game/BFGameMode.h"
#include "Game/BFMatchState.h"
#include "Game/BFPlayerState.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Net/UnrealNetwork.h"
#include "Player/BFCharacter.h"
#include "UObject/ConstructorHelpers.h"
#include "World/BFBomb.h"

#define LOCTEXT_NAMESPACE "BFDefuser"

ABFDefuser::ABFDefuser()
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = true;
	bAlwaysRelevant = true;
	SetReplicatingMovement(true);

	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);

	Body = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Body"));
	Body->SetupAttachment(Root);
	Body->SetCollisionProfileName(TEXT("NoCollision"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (Cube.Succeeded())
	{
		Body->SetStaticMesh(Cube.Object);
	}

	Hitbox = CreateDefaultSubobject<UBoxComponent>(TEXT("Hitbox"));
	Hitbox->SetupAttachment(Root);
	Hitbox->SetBoxExtent(0.5f * BodySize() + FVector(9.f, 9.f, 6.f));
	Hitbox->SetRelativeLocation(FVector(0.f, 0.f, 0.5f * BodySize().Z));
	Hitbox->SetCollisionProfileName(TEXT("NoCollision"));
	Hitbox->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Hitbox->SetCollisionResponseToAllChannels(ECR_Ignore);
	Hitbox->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);

	Light = CreateDefaultSubobject<UPointLightComponent>(TEXT("Light"));
	Light->SetupAttachment(Root);
	Light->SetRelativeLocation(FVector(0.f, 0.f, BodySize().Z + 4.f));
	Light->SetIntensityUnits(ELightUnits::Candelas);
	Light->SetIntensity(0.f);
	Light->SetAttenuationRadius(110.f);
	Light->SetSourceRadius(0.8f);
	Light->SetCastShadows(false);
}

void ABFDefuser::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ABFDefuser, State);
	DOREPLIFETIME(ABFDefuser, Carrier);
	DOREPLIFETIME(ABFDefuser, Bomb);
	DOREPLIFETIME(ABFDefuser, bFrozen);
}

void ABFDefuser::Carry(ABFPlayerState* NewCarrier)
{
	Carrier = NewCarrier;
	State = EBFDefuserState::Carried;
	ApplyState();
	ForceNetUpdate();
}

void ABFDefuser::Drop(const FVector& Where)
{
	Carrier = nullptr;
	State = EBFDefuserState::Dropped;
	SetDown(Where, FMath::FRandRange(0.f, 360.f), nullptr);
	ApplyState();
	ForceNetUpdate();
}

void ABFDefuser::Plant(ABFBomb* OnBomb, const ABFCharacter* Planter)
{
	if (!OnBomb)
	{
		return;
	}
	Carrier = nullptr;
	Bomb = OnBomb;
	State = EBFDefuserState::Planted;
	BeepClock = 0.f;
	// on the floor beside the case, on the side of whoever put it there, facing them
	const FVector At = OnBomb->GetActorLocation();
	FVector Toward = Planter ? (Planter->GetActorLocation() - At).GetSafeNormal2D() : OnBomb->GetActorForwardVector();
	Toward = Toward.IsNearlyZero() ? FVector::ForwardVector : Toward;
	SetDown(At + Toward * (0.5f * ABFBomb::CaseSize().Y + 22.f), Toward.Rotation().Yaw, OnBomb);
	ApplyState();
	ForceNetUpdate();
}

void ABFDefuser::Freeze()
{
	bFrozen = true;
	ApplyState();
	ForceNetUpdate();
}

void ABFDefuser::Finish()
{
	State = EBFDefuserState::Done;
	bFrozen = true;
	ApplyState();
	ForceNetUpdate();
	if (const UBFGadgetLibrary* Library = UBFGadgetLibrary::Get())
	{
		UBFGadgetLibrary::PlayQuietAt(this, Library->PhaseStart, GetActorLocation(), 1.f);
	}
}

void ABFDefuser::SetDown(const FVector& Where, float Yaw, const AActor* Ignore)
{
	FCollisionQueryParams Params(SCENE_QUERY_STAT(BFDefuserDown), false, this);
	if (Ignore)
	{
		Params.AddIgnoredActor(Ignore);
	}
	for (TActorIterator<ABFCharacter> It(GetWorld()); It; ++It)
	{
		Params.AddIgnoredActor(*It);
	}
	FHitResult Floor;
	FVector Place = Where;
	if (GetWorld()->LineTraceSingleByChannel(Floor, Where + FVector(0.f, 0.f, 60.f), Where - FVector(0.f, 0.f, 260.f), ECC_Visibility, Params))
	{
		Place = Floor.ImpactPoint;
	}
	SetActorLocationAndRotation(Place, FRotator(0.f, Yaw, 0.f));
}

void ABFDefuser::OnRep_State()
{
	ApplyState();
}

void ABFDefuser::ApplyState()
{
	const bool bOnFloor = State != EBFDefuserState::Carried;
	SetActorHiddenInGame(!bOnFloor);
	Hitbox->SetCollisionEnabled(bOnFloor ? ECollisionEnabled::QueryOnly : ECollisionEnabled::NoCollision);

	const UBFGadgetLibrary* Library = UBFGadgetLibrary::Get();
	if (Library && Library->Defuser && Body->GetStaticMesh() != Library->Defuser)
	{
		Body->SetStaticMesh(Library->Defuser);
		Body->SetRelativeTransform(FTransform::Identity);
		Lens = nullptr;
	}
	else if (!Library || !Library->Defuser)
	{
		Body->SetRelativeTransform(FTransform(FRotator::ZeroRotator, FVector(0.f, 0.f, 0.5f * BodySize().Z), BodySize() / 100.f));
		if (UMaterialInstanceDynamic* Paint = Body->CreateDynamicMaterialInstance(0))
		{
			Paint->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.06f, 0.07f, 0.075f));
		}
	}
	// colour of its light: azure on the floor waiting for an attacker, amber at work, green when done, dark when off
	const FLinearColor Colour = State == EBFDefuserState::Done ? FLinearColor(0.15f, 1.f, 0.35f)
		: State == EBFDefuserState::Planted ? FLinearColor(1.f, 0.55f, 0.08f) : FLinearColor(0.25f, 0.7f, 1.f);
	Light->SetLightColor(Colour);
	const bool bLit = State == EBFDefuserState::Done || ((State == EBFDefuserState::Planted || State == EBFDefuserState::Dropped) && !bFrozen);
	Shine(bLit ? (State == EBFDefuserState::Done ? 3.f : 0.8f) : 0.f);
	SetActorTickEnabled(State == EBFDefuserState::Planted || State == EBFDefuserState::Dropped);
}

void ABFDefuser::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (bFrozen)
	{
		return;
	}
	if (State == EBFDefuserState::Dropped)
	{
		Flash = FMath::Fmod(Flash + DeltaSeconds, 1.2f);
		Shine(Flash < 0.25f ? 1.4f : 0.15f);
		return;
	}
	// at work: a beep every second, faster and faster towards the end, a flash with each beep
	const ABFMatchState* Match = ABFMatchState::Get(this);
	const float Left = Match && Match->GetPhase() == EBFPhase::Planted ? Match->GetTimeLeft() : BFMatch::FuseSeconds;
	const float Period = FMath::GetMappedRangeValueClamped(FVector2f(BFMatch::FuseSeconds, 0.f), FVector2f(1.1f, 0.22f), Left);
	BeepClock += DeltaSeconds;
	Flash = FMath::Max(0.f, Flash - DeltaSeconds * 6.f);
	if (BeepClock >= Period)
	{
		BeepClock = 0.f;
		Flash = 1.f;
		if (const UBFGadgetLibrary* Library = UBFGadgetLibrary::Get())
		{
			UBFGadgetLibrary::PlayQuietAt(this, Library->PhaseTick, GetActorLocation(), 0.55f);
		}
	}
	Shine(0.35f + 2.2f * Flash);
}

void ABFDefuser::Shine(float Intensity)
{
	Light->SetIntensity(Intensity);
	if (!Lens)
	{
		const int32 Slot = Body->GetMaterialIndex(TEXT("Spia"));
		if (Slot == INDEX_NONE)
		{
			return;
		}
		Lens = Body->CreateDynamicMaterialInstance(Slot);
		if (!Lens)
		{
			return;
		}
	}
	// the lamp material: a body of this colour, glowing by this much whatever the exposure of the eye
	Lens->SetVectorParameterValue(TEXT("Color"), Light->GetLightColor());
	Lens->SetScalarParameterValue(TEXT("Glow"), Intensity * 8.f);
}

FVector ABFDefuser::GetSightPoint() const
{
	return GetActorLocation() + FVector(0.f, 0.f, BodySize().Z * 0.7f);
}

bool ABFDefuser::CanInteract(const ACharacter* User) const
{
	const ABFCharacter* Operator = Cast<ABFCharacter>(User);
	const ABFMatchState* Match = ABFMatchState::Get(this);
	return State == EBFDefuserState::Planted && !bFrozen && Operator && !Operator->IsDown() && Operator->GetSide() == EBFSide::Defense
		&& Match && Match->GetPhase() == EBFPhase::Planted;
}

FText ABFDefuser::GetInteractPrompt(const ACharacter* User) const
{
	return LOCTEXT("Disable", "TIENI PREMUTO: SPEGNI IL DISINNESCATORE");
}

FText ABFDefuser::GetHoldText(const ACharacter* User) const
{
	return LOCTEXT("Disabling", "SPENGO IL DISINNESCATORE");
}

void ABFDefuser::Interact(ACharacter* User)
{
	if (!CanInteract(User))
	{
		return;
	}
	State = EBFDefuserState::Stopped;
	ApplyState();
	ForceNetUpdate();
	if (ABFGameMode* Mode = GetWorld()->GetAuthGameMode<ABFGameMode>())
	{
		Mode->NoteDefuserStopped(Cast<ABFCharacter>(User));
	}
}

#undef LOCTEXT_NAMESPACE
