#include "World/BFDoor.h"

#include "Audio/BFSoundLibrary.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/CollisionProfile.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "Materials/MaterialInterface.h"
#include "Net/UnrealNetwork.h"
#include "UObject/ConstructorHelpers.h"
#include "World/BFWall.h"

#define LOCTEXT_NAMESPACE "BFDoor"

namespace BFDoorParts
{
	static UStaticMeshComponent* Make(AActor* Owner, USceneComponent* Parent, const TCHAR* Name, UStaticMesh* Mesh, bool bCollides)
	{
		UStaticMeshComponent* Part = Owner->CreateDefaultSubobject<UStaticMeshComponent>(Name);
		Part->SetupAttachment(Parent);
		Part->SetStaticMesh(Mesh);
		Part->SetMobility(EComponentMobility::Movable);
		Part->SetCanEverAffectNavigation(false);
		Part->SetCollisionProfileName(bCollides ? UCollisionProfile::BlockAll_ProfileName : UCollisionProfile::NoCollision_ProfileName);
		return Part;
	}
}

ABFDoor::ABFDoor()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false; // ticks only while swinging
	bReplicates = true;

	static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeMesh(TEXT("/Game/Meshes/SM_BF_Blocco.SM_BF_Blocco")); // the cube as Nanite
	static ConstructorHelpers::FObjectFinder<UStaticMesh> CylinderMesh(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));

	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	Root->SetMobility(EComponentMobility::Movable);
	RootComponent = Root;

	Hinge = CreateDefaultSubobject<USceneComponent>(TEXT("Hinge"));
	Hinge->SetupAttachment(Root);
	Hinge->SetMobility(EComponentMobility::Movable);

	Leaf = BFDoorParts::Make(this, Hinge, TEXT("Leaf"), CubeMesh.Object, true);
	Dress = BFDoorParts::Make(this, Hinge, TEXT("Dress"), nullptr, false);
	RoseFront = BFDoorParts::Make(this, Hinge, TEXT("RoseFront"), CylinderMesh.Object, false);
	LeverFront = BFDoorParts::Make(this, Hinge, TEXT("LeverFront"), CubeMesh.Object, false);
	RoseBack = BFDoorParts::Make(this, Hinge, TEXT("RoseBack"), CylinderMesh.Object, false);
	LeverBack = BFDoorParts::Make(this, Hinge, TEXT("LeverBack"), CubeMesh.Object, false);
}

void ABFDoor::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);

	// engine cube and cylinder are 100 cm: scale = size / 100
	Leaf->SetRelativeLocation(FVector(Width * 0.5f, 0.f, Height * 0.5f));
	Leaf->SetRelativeScale3D(FVector(Width, Thickness, Height) / 100.f);

	Dress->SetStaticMesh(DressMesh);
	Dress->SetRelativeScale3D(FVector(Width / 90.f, Thickness / 4.5f, Height / 205.f));
	if (DressMesh && LeafMaterial)
	{
		Dress->SetMaterial(0, LeafMaterial);
	}

	// lever handle on both faces, 7 cm from the free edge: round rose + 13 cm lever pointing to the hinge
	const float HandleX = Width - 7.f;
	const float Face = Thickness * 0.5f;
	for (int32 Side = 0; Side < 2; ++Side)
	{
		const float S = Side == 0 ? -1.f : 1.f;
		UStaticMeshComponent* Rose = Side == 0 ? RoseFront : RoseBack;
		UStaticMeshComponent* Lever = Side == 0 ? LeverFront : LeverBack;
		Rose->SetRelativeLocation(FVector(HandleX, S * (Face + 0.6f), HandleHeight));
		Rose->SetRelativeRotation(FRotator(0.f, 0.f, 90.f)); // cylinder axis along Y
		Rose->SetRelativeScale3D(FVector(0.055f, 0.055f, 0.012f));
		Lever->SetRelativeLocation(FVector(HandleX - 5.5f, S * (Face + 2.2f), HandleHeight));
		Lever->SetRelativeScale3D(FVector(0.13f, 0.02f, 0.018f));
	}

	if (LeafMaterial)
	{
		Leaf->SetMaterial(0, LeafMaterial);
	}
	if (HandleMaterial)
	{
		for (UStaticMeshComponent* Part : { RoseFront.Get(), LeverFront.Get(), RoseBack.Get(), LeverBack.Get() })
		{
			Part->SetMaterial(0, HandleMaterial);
		}
	}

	ApplyAngle(FMath::Clamp(InitialState, -1, 1) * OpenAngle);
}

void ABFDoor::BeginPlay()
{
	Super::BeginPlay();
	if (HasAuthority())
	{
		OpenState = static_cast<int8>(FMath::Clamp(InitialState, -1, 1));
	}
	AngularVelocity = 0.f;
	ApplyAngle(OpenState * OpenAngle);
}

void ABFDoor::Reset()
{
	Super::Reset();
	if (HasAuthority())
	{
		OpenState = static_cast<int8>(FMath::Clamp(InitialState, -1, 1));
		ForceNetUpdate();
	}
	AngularVelocity = 0.f;
	ApplyAngle(OpenState * OpenAngle);
}

void ABFDoor::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ABFDoor, OpenState);
}

int32 ABFDoor::ComputeSwingDirection(const FTransform& DoorTransform, const FVector& UserLocation)
{
	// a positive yaw moves the free edge towards local +Y: swing to the side the user is not on
	const FVector Local = DoorTransform.InverseTransformPosition(UserLocation);
	return Local.Y >= 0.f ? -1 : 1;
}

FText ABFDoor::GetInteractPrompt(const ACharacter* User) const
{
	return OpenState == 0 ? LOCTEXT("Open", "Apri porta") : LOCTEXT("Close", "Chiudi porta");
}

void ABFDoor::Interact(ACharacter* User)
{
	if (!HasAuthority() || !User || IsBarricaded())
	{
		return;
	}
	SetOpenState(OpenState == 0 ? ComputeSwingDirection(GetActorTransform(), User->GetActorLocation()) : 0);
}

bool ABFDoor::IsBarricaded() const
{
	const ABFWall* Boards = ABFWall::FindBarricade(GetWorld(), GetOpening(), 75.f);
	return Boards && !Boards->IsGone();
}

void ABFDoor::SetOpenState(int32 NewState)
{
	const int8 Clamped = static_cast<int8>(FMath::Clamp(NewState, -1, 1));
	if (Clamped == OpenState)
	{
		return;
	}
	OpenState = Clamped;
	ForceNetUpdate();
	OnRep_OpenState(); // the server reacts like the clients
}

void ABFDoor::OnRep_OpenState()
{
	if (const UBFSoundLibrary* Library = UBFSoundLibrary::Get())
	{
		// latch click when it starts to open; the slam plays when a closing door reaches the frame
		if (OpenState != 0)
		{
			PlayDoorSound(Library->DoorOpen, 0.9f);
		}
		else if (FMath::FRand() < 0.5f)
		{
			PlayDoorSound(Library->DoorCreak, 0.35f);
		}
	}
	SetActorTickEnabled(true);
}

void ABFDoor::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	const float Target = OpenState * OpenAngle;
	const float Stiffness = FMath::Max(SwingStiffness, 1.f);
	const float Damping = 2.f * FMath::Sqrt(Stiffness); // critically damped: no bounce, natural ease
	CreakCooldown -= DeltaSeconds;

	// fixed sub-steps keep the spring stable through frame hitches
	float Remaining = FMath::Min(DeltaSeconds, 0.25f);
	while (Remaining > UE_KINDA_SMALL_NUMBER)
	{
		const float Step = FMath::Min(Remaining, 1.f / 120.f);
		Remaining -= Step;

		const float Accel = Stiffness * (Target - CurrentAngle) - Damping * AngularVelocity;
		const float NewVelocity = AngularVelocity + Accel * Step;
		const float NewAngle = CurrentAngle + NewVelocity * Step;

		if (IsLeafBlockedAt(NewAngle))
		{
			AngularVelocity = 0.f; // someone is in the way: wait for them to move
			return;
		}

		// closing door reaching the frame: latch and stop
		if (OpenState == 0 && FMath::Abs(NewAngle) < 1.5f && FMath::Abs(CurrentAngle) >= FMath::Abs(NewAngle))
		{
			if (const UBFSoundLibrary* Library = UBFSoundLibrary::Get())
			{
				PlayDoorSound(Library->DoorClose, FMath::Clamp(FMath::Abs(AngularVelocity) / 120.f, 0.35f, 1.f));
			}
			ApplyAngle(0.f);
			AngularVelocity = 0.f;
			SetActorTickEnabled(false);
			return;
		}

		AngularVelocity = NewVelocity;
		ApplyAngle(NewAngle);
	}

	if (FMath::Abs(AngularVelocity) > 45.f && CreakCooldown <= 0.f)
	{
		CreakCooldown = 1.4f;
		if (FMath::FRand() < 0.35f)
		{
			if (const UBFSoundLibrary* Library = UBFSoundLibrary::Get())
			{
				PlayDoorSound(Library->DoorCreak, 0.3f);
			}
		}
	}

	if (FMath::Abs(Target - CurrentAngle) < 0.2f && FMath::Abs(AngularVelocity) < 1.f)
	{
		ApplyAngle(Target);
		AngularVelocity = 0.f;
		SetActorTickEnabled(false);
	}
}

void ABFDoor::ApplyAngle(float Angle)
{
	CurrentAngle = Angle;
	Hinge->SetRelativeRotation(FRotator(0.f, Angle, 0.f));
}

bool ABFDoor::IsLeafBlockedAt(float Angle) const
{
	const UWorld* World = GetWorld();
	if (!World)
	{
		return false;
	}
	const FTransform HingeWorld = FTransform(FRotator(0.f, Angle, 0.f)) * Root->GetComponentTransform();
	const FVector Center = HingeWorld.TransformPosition(FVector(Width * 0.5f, 0.f, Height * 0.5f));
	const FVector Extent(FMath::Max(Width * 0.5f - 4.f, 1.f), Thickness * 0.5f + 1.f, FMath::Max(Height * 0.5f - 4.f, 1.f));

	FCollisionQueryParams Params(SCENE_QUERY_STAT(BFDoorBlock), false, this);
	return World->OverlapAnyTestByObjectType(Center, HingeWorld.GetRotation(), FCollisionObjectQueryParams(ECC_Pawn),
		FCollisionShape::MakeBox(Extent), Params);
}

void ABFDoor::PlayDoorSound(const TArray<TObjectPtr<USoundBase>>& List, float Volume) const
{
	const FVector Location = Leaf ? Leaf->GetComponentLocation() : GetActorLocation();
	UBFSoundLibrary::PlayAt(this, UBFSoundLibrary::Pick(List), Location, Volume, FMath::FRandRange(0.95f, 1.05f));
}

#undef LOCTEXT_NAMESPACE
