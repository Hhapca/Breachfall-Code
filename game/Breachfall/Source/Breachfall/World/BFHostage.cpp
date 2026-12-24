#include "World/BFHostage.h"

#include "Animation/AnimSequence.h"
#include "Breachfall.h"
#include "Characters/BFOperatorAnim.h"
#include "Components/CapsuleComponent.h"
#include "Components/ChildActorComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Gadgets/BFGadgetLibrary.h"
#include "Game/BFGameMode.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Net/UnrealNetwork.h"
#include "Player/BFCharacter.h"
#include "TimerManager.h"
#include "UObject/ConstructorHelpers.h"

#define LOCTEXT_NAMESPACE "BFHostage"

namespace BFHostageLook
{
	/** The body under the sack: one of the squad's, in the clothes it was made with (the uniform is not put on). */
	const TCHAR* Character = TEXT("/Game/Characters/Squad/Built/Libeccio/BP_Libeccio.BP_Libeccio_C");
	const TCHAR* Idle = TEXT("/Game/Characters/Mannequins/Anims/Unarmed/MM_Idle.MM_Idle");
	const TCHAR* Walk = TEXT("/Game/Characters/Mannequins/Anims/Unarmed/Walk/MF_Unarmed_Walk_Fwd.MF_Unarmed_Walk_Fwd");
	const TCHAR* SackShape = TEXT("/Engine/BasicShapes/Sphere.Sphere");
	const TCHAR* CordShape = TEXT("/Engine/BasicShapes/Cylinder.Cylinder");
	const TCHAR* Paint = TEXT("/Game/Materials/M_BF_Paint.M_BF_Paint");
	/** The speed of the walk clip, cm/s. */
	constexpr float WalkClipSpeed = 150.f;
	/** The hostage keeps this far behind the escort. */
	constexpr float Behind = 115.f;
}

ABFHostage::ABFHostage()
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = true;
	SetReplicateMovement(true);
	AutoPossessAI = EAutoPossessAI::Disabled;
	bUseControllerRotationYaw = false;

	UCapsuleComponent* Capsule = GetCapsuleComponent();
	Capsule->InitCapsuleSize(32.f, 88.f);
	Capsule->SetCollisionResponseToChannel(BFCollision::Projectile, ECR_Block);
	// the operators walk past them: in a doorway they would stop a whole team
	Capsule->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);

	UCharacterMovementComponent* Move = GetCharacterMovement();
	Move->bRunPhysicsWithNoController = true; // moved by the server, without a controller
	Move->bOrientRotationToMovement = true;
	Move->RotationRate = FRotator(0.f, 420.f, 0.f);
	Move->MaxWalkSpeed = 470.f;
	Move->MaxAcceleration = 1400.f;
	Move->BrakingDecelerationWalking = 1400.f;

	Body = CreateDefaultSubobject<UChildActorComponent>(TEXT("Body"));
	Body->SetupAttachment(Capsule);
	Body->SetRelativeLocationAndRotation(FVector(0.f, 0.f, -90.f), FRotator(0.f, -90.f, 0.f)); // the models look along +Y

	Sack = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Sack"));
	Sack->SetupAttachment(Capsule);
	Sack->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Sack->SetRelativeScale3D(FVector(0.235f, 0.215f, 0.285f));
	Sack->SetRelativeLocation(FVector(0.f, 0.f, 70.f));
	// the cord: a thin band round the bottom of the sack (in the sack's own measures: the sphere is a metre across)
	Cord = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Cord"));
	Cord->SetupAttachment(Sack);
	Cord->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Cord->SetRelativeLocation(FVector(0.f, 0.f, -36.f));
	Cord->SetRelativeScale3D(FVector(0.71f, 0.77f, 0.055f));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> CordShape(BFHostageLook::CordShape);
	if (CordShape.Succeeded())
	{
		Cord->SetStaticMesh(CordShape.Object);
	}
	// under the cord the cloth bunches and flares a little over the neck: the sack does not end in a clean curve
	Gather = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Gather"));
	Gather->SetupAttachment(Sack);
	Gather->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Gather->SetRelativeLocation(FVector(0.f, 0.f, -43.f));
	Gather->SetRelativeScale3D(FVector(0.86f, 0.9f, 0.2f));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> SackShape(BFHostageLook::SackShape);
	if (SackShape.Succeeded())
	{
		Gather->SetStaticMesh(SackShape.Object);
		Sack->SetStaticMesh(SackShape.Object);
	}
	if (USkeletalMeshComponent* Unused = GetMesh())
	{
		Unused->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	}
}

void ABFHostage::BeginPlay()
{
	Super::BeginPlay();
	// burlap: a dull dark brown; the cord darker still
	if (UMaterialInterface* Paint = LoadObject<UMaterialInterface>(nullptr, BFHostageLook::Paint, nullptr, LOAD_NoWarn))
	{
		UMaterialInstanceDynamic* Cloth = UMaterialInstanceDynamic::Create(Paint, this);
		Cloth->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.085f, 0.062f, 0.038f));
		Sack->SetMaterial(0, Cloth);
		Gather->SetMaterial(0, Cloth);
		UMaterialInstanceDynamic* Rope = UMaterialInstanceDynamic::Create(Paint, this);
		Rope->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.028f, 0.022f, 0.016f));
		Cord->SetMaterial(0, Rope);
	}
	const IConsoleVariable* Bodies = IConsoleManager::Get().FindConsoleVariable(TEXT("bf.Bodies"));
	const UWorld* World = GetWorld();
	if (World && World->GetNetMode() != NM_DedicatedServer && (!Bodies || Bodies->GetBool()))
	{
		if (UClass* Civilian = LoadClass<AActor>(nullptr, BFHostageLook::Character, nullptr, LOAD_NoWarn))
		{
			Body->SetChildActorClass(Civilian);
			if (AActor* Child = Body->GetChildActor())
			{
				Child->SetActorEnableCollision(false);
			}
			GetWorldTimerManager().SetTimerForNextTick(FTimerDelegate::CreateUObject(this, &ABFHostage::Dress));
		}
	}
}

void ABFHostage::Dress()
{
	AActor* Child = Body->GetChildActor();
	if (!Child)
	{
		return;
	}
	TInlineComponentArray<USceneComponent*> Parts(Child);
	for (USceneComponent* Part : Parts)
	{
		const FName Name = Part->GetFName();
		if (Name == TEXT("Body"))
		{
			Skeleton = Cast<USkeletalMeshComponent>(Part);
		}
		// under the sack: no face, no hair (they would come out through the cloth)
		else if (Name == TEXT("Face") || Name == TEXT("Hair") || Name == TEXT("Eyebrows") || Name == TEXT("Eyelashes") || Name == TEXT("Mustache")
			|| Name == TEXT("Beard") || Name == TEXT("Fuzz") || Name == TEXT("Peachfuzz"))
		{
			Part->SetVisibility(false, true);
			Part->SetHiddenInGame(true, true);
			Part->SetComponentTickEnabled(false);
		}
	}
	TInlineComponentArray<UPrimitiveComponent*> Primitives(Child);
	for (UPrimitiveComponent* Primitive : Primitives)
	{
		Primitive->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	}
	if (!Skeleton)
	{
		UE_LOG(LogBreachfall, Warning, TEXT("Hostage: the civilian has no body to animate"));
		return;
	}
	IdleClip = LoadObject<UAnimSequence>(nullptr, BFHostageLook::Idle, nullptr, LOAD_NoWarn);
	WalkClip = LoadObject<UAnimSequence>(nullptr, BFHostageLook::Walk, nullptr, LOAD_NoWarn);
	Skeleton->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
	Skeleton->SetAnimInstanceClass(UBFOperatorAnim::StaticClass());
	if (UBFOperatorAnim* Anim = Cast<UBFOperatorAnim>(Skeleton->GetAnimInstance()))
	{
		Anim->LeftHand = 0.f; // nothing in the hands
		Anim->Crouch = CrouchNow;
		if (IdleClip)
		{
			Anim->Play(IdleClip, 0.f);
		}
	}
	if (bDead)
	{
		OnRep_Health();
	}
}

void ABFHostage::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (HasAuthority() && Escort)
	{
		if (!IsValid(Escort) || Escort->IsDown() || !IsAlive())
		{
			Release();
		}
		else
		{
			FollowEscort(DeltaSeconds);
		}
	}
	UpdateBody(DeltaSeconds);
}

void ABFHostage::FollowEscort(float DeltaSeconds)
{
	// the escort's own path, so that they go through the same doors
	const FVector Feet = Escort->GetActorLocation();
	if (Trail.IsEmpty() || FVector::Dist2D(Trail.Last(), Feet) > 40.f)
	{
		Trail.Add(Feet);
	}
	const FVector Here = GetActorLocation();
	// already on the path further on (the escort walked past them): no going back to its first steps
	int32 Nearest = 0;
	for (int32 Index = 1; Index < FMath::Min(Trail.Num(), 8); ++Index)
	{
		if (FVector::Dist2D(Trail[Index], Here) < FVector::Dist2D(Trail[Nearest], Here))
		{
			Nearest = Index;
		}
	}
	if (Nearest > 0 && FVector::Dist2D(Trail[Nearest], Here) < 60.f)
	{
		Trail.RemoveAt(0, Nearest);
	}
	while (Trail.Num() > 1 && FVector::Dist2D(Trail[0], Here) < 35.f)
	{
		Trail.RemoveAt(0);
	}
	if (FVector::Dist2D(Here, Feet) > BFHostageLook::Behind && !Trail.IsEmpty())
	{
		AddMovementInput((Trail[0] - Here).GetSafeNormal2D());
	}
	// left far behind (a jump, a ladder): back at the escort's heels
	if (FVector::Dist(Here, Feet) > 900.f)
	{
		SetActorLocation(Feet - Escort->GetActorForwardVector() * BFHostageLook::Behind, false, nullptr, ETeleportType::TeleportPhysics);
		Trail.Reset();
	}
}

void ABFHostage::UpdateBody(float DeltaSeconds)
{
	const UWorld* World = GetWorld();
	if (Sack && Skeleton && !bDead)
	{
		// the sack sits on the head whatever the head does, and stays upright
		const FVector Head = Skeleton->GetBoneLocation(TEXT("head"));
		if (!Head.IsNearlyZero())
		{
			Sack->SetWorldLocationAndRotation(Head + FVector(0.f, 0.f, 9.f) + GetActorForwardVector() * 1.5f, GetActorRotation());
		}
	}
	UBFOperatorAnim* Anim = Skeleton ? Cast<UBFOperatorAnim>(Skeleton->GetAnimInstance()) : nullptr;
	if (!Anim || bDead || !World)
	{
		return;
	}
	const float Speed = GetVelocity().Size2D();
	const bool bWalking = Speed > 30.f;
	// crouched in a corner while waiting, a little bent while walking behind the escort
	CrouchNow = FMath::FInterpTo(CrouchNow, bWalking ? 0.15f : (Escort ? 0.35f : 1.f), DeltaSeconds, 4.f);
	Anim->Crouch = CrouchNow;
	Anim->LookPitch = -10.f;
	UAnimSequence* Clip = bWalking ? WalkClip.Get() : IdleClip.Get();
	if (Clip)
	{
		Anim->Play(Clip, 0.25f, bWalking ? FMath::Clamp(Speed / BFHostageLook::WalkClipSpeed, 0.6f, 2.4f) : 1.f);
	}
}

FVector ABFHostage::GetSightPoint() const
{
	// crouched the chest is low
	return GetActorLocation() + FVector(0.f, 0.f, FMath::Lerp(40.f, 0.f, CrouchNow));
}

void ABFHostage::Release()
{
	if (!HasAuthority())
	{
		return;
	}
	Escort = nullptr;
	Trail.Reset();
	ConsumeMovementInputVector();
	GetCharacterMovement()->StopMovementImmediately();
}

float ABFHostage::TakeDamage(float DamageAmount, const FDamageEvent& DamageEvent, AController* EventInstigator, AActor* DamageCauser)
{
	const float Damage = Super::TakeDamage(DamageAmount, DamageEvent, EventInstigator, DamageCauser);
	if (!HasAuthority() || bDead || Damage <= 0.f)
	{
		return 0.f;
	}
	Health = FMath::Max(0.f, Health - Damage);
	UE_LOG(LogBreachfall, Display, TEXT("Hostage: hit for %.0f, %.0f left"), Damage, Health);
	if (Health <= 0.f)
	{
		Die(EventInstigator);
	}
	return Damage;
}

void ABFHostage::Die(AController* Killer)
{
	Release();
	OnRep_Health();
	if (ABFGameMode* Mode = GetWorld()->GetAuthGameMode<ABFGameMode>())
	{
		Mode->NoteHostageKilled(this, Killer);
	}
}

void ABFHostage::OnRep_Health()
{
	if (Health > 0.f || bDead)
	{
		return;
	}
	bDead = true;
	GetCapsuleComponent()->SetCollisionResponseToChannel(BFCollision::Projectile, ECR_Ignore);
	GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Visibility, ECR_Ignore);
	const UBFGadgetLibrary* Library = UBFGadgetLibrary::Get();
	UBFOperatorAnim* Anim = Skeleton ? Cast<UBFOperatorAnim>(Skeleton->GetAnimInstance()) : nullptr;
	if (Anim && Library && Library->Deaths.Num() > 0 && Library->Deaths[0])
	{
		Anim->Crouch = 0.f;
		Anim->Play(Library->Deaths[0], 0.12f, 1.f, false);
	}
	if (Sack && Skeleton)
	{
		// from now on the sack goes down with the head
		Sack->AttachToComponent(Skeleton, FAttachmentTransformRules::KeepWorldTransform, TEXT("head"));
	}
}

FText ABFHostage::GetInteractPrompt(const ACharacter* User) const
{
	return GetEscort() == User ? LOCTEXT("LetGo", "LASCIA L'OSTAGGIO") : LOCTEXT("Take", "TIENI PREMUTO: PRENDI L'OSTAGGIO");
}

bool ABFHostage::CanInteract(const ACharacter* User) const
{
	// only the attackers take them along; the one who has them can let go
	const ABFCharacter* Operator = Cast<ABFCharacter>(User);
	return IsAlive() && Operator && !Operator->IsDown() && Operator->GetSide() == EBFSide::Attack && (!Escort || GetEscort() == Operator);
}

void ABFHostage::Interact(ACharacter* User)
{
	ABFCharacter* Operator = Cast<ABFCharacter>(User);
	if (!HasAuthority() || !CanInteract(User))
	{
		return;
	}
	if (GetEscort() == Operator)
	{
		Release();
		return;
	}
	Escort = Operator;
	Trail.Reset();
	if (ABFGameMode* Mode = GetWorld()->GetAuthGameMode<ABFGameMode>())
	{
		Mode->NoteHostageTaken(this, Operator);
	}
}

float ABFHostage::GetHoldSeconds(const ACharacter* User) const
{
	return GetEscort() == User ? 0.f : TakeSeconds;
}

FText ABFHostage::GetHoldText(const ACharacter* User) const
{
	return LOCTEXT("Taking", "PRENDO L'OSTAGGIO");
}

void ABFHostage::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ABFHostage, Escort);
	DOREPLIFETIME(ABFHostage, Health);
}

#undef LOCTEXT_NAMESPACE
