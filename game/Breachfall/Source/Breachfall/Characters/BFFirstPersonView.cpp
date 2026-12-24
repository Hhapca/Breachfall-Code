#include "Characters/BFFirstPersonView.h"

#include "Animation/AnimSequence.h"
#include "Audio/BFSoundLibrary.h"
#include "Camera/CameraTypes.h"
#include "Characters/BFOperatorAnim.h"
#include "Characters/BFOperatorBody.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Gadgets/BFGadgetLibrary.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Player/BFCharacter.h"
#include "Rendering/SkeletalMeshRenderData.h"
#include "Weapons/BFImpactEffect.h"
#include "Weapons/BFWeaponComponent.h"

// ---------------------------------------------------------------------------------------------
// arms
// ---------------------------------------------------------------------------------------------
void UBFArmsMesh::ShowOnlyArms()
{
	const USkeletalMesh* Uniform = GetSkeletalMeshAsset();
	if (!Uniform)
	{
		return;
	}
	const FReferenceSkeleton& Bones = Uniform->GetRefSkeleton();
	ShoulderL = Bones.FindBoneIndex(TEXT("upperarm_l"));
	ShoulderR = Bones.FindBoneIndex(TEXT("upperarm_r"));
	ElbowL = Bones.FindBoneIndex(TEXT("lowerarm_l"));
	HandL = Bones.FindBoneIndex(TEXT("hand_l"));
	HandR = Bones.FindBoneIndex(TEXT("hand_r"));
	const int32 ElbowR = Bones.FindBoneIndex(TEXT("lowerarm_r"));
	HandBones.Reset();
	ForearmBones.Reset();
	for (int32 Bone = 0; Bone < Bones.GetNum(); ++Bone)
	{
		const int32 Parent = Bones.GetParentIndex(Bone);
		if (Bone == HandL || HandBones.Contains(Parent))
		{
			HandBones.Add(Bone);
		}
		else if (Bone == ElbowL || ForearmBones.Contains(Parent))
		{
			ForearmBones.Add(Bone);
		}
	}
	Keeper.Init(INDEX_NONE, Bones.GetNum());
	for (int32 Bone = 0; Bone < Bones.GetNum(); ++Bone)
	{
		const int32 Parent = Bones.GetParentIndex(Bone); // always before its children
		if (Bone == ShoulderL || Bone == ShoulderR)
		{
			Keeper[Bone] = Bone == ShoulderL ? ElbowL : ElbowR;
		}
		else if (Bone == ElbowL || Bone == ElbowR || (Parent != INDEX_NONE && Keeper[Parent] == Parent))
		{
			Keeper[Bone] = Bone;
		}
		else if (Parent != INDEX_NONE)
		{
			Keeper[Bone] = Keeper[Parent]; // twists and correctives of the upper arm
		}
	}

	const TArray<FSkeletalMaterial>& Slots = Uniform->GetMaterials();
	if (const FSkeletalMeshRenderData* Render = Uniform->GetResourceForRendering())
	{
		for (int32 Lod = 0; Lod < Render->LODRenderData.Num(); ++Lod)
		{
			const TArray<FSkelMeshRenderSection>& Sections = Render->LODRenderData[Lod].RenderSections;
			for (int32 Section = 0; Section < Sections.Num(); ++Section)
			{
				const int32 Material = Sections[Section].MaterialIndex;
				const FString Slot = Slots.IsValidIndex(Material) ? Slots[Material].MaterialSlotName.ToString() : FString();
				const bool bWanted = Slot.Contains(TEXT("guanti")) || Slot.Contains(TEXT("camicia")) || Slot.Contains(TEXT("giacca"));
				ShowMaterialSection(Material, Section, bWanted, Lod);
			}
		}
	}
}

void UBFArmsMesh::PlaceLeftArm(TArray<FTransform>& Bones) const
{
	// the hand goes exactly to its place on the rifle, however short the arm
	const FTransform Target = LeftHandPlace * UBFOperatorAnim::RifleInHand() * Bones[HandR];
	const FTransform Move = Bones[HandL].Inverse() * Target;
	const FVector OldElbow = Bones[ElbowL].GetLocation();
	const FVector OldWrist = Bones[HandL].GetLocation();
	const double Upper = FMath::Max(1.0, FVector::Dist(Bones[ShoulderL].GetLocation(), OldElbow));
	const double Lower = FMath::Max(1.0, FVector::Dist(OldElbow, OldWrist));
	for (const int32 Bone : HandBones)
	{
		Bones[Bone] = Bones[Bone] * Move;
	}

	// the forearm comes from the shoulder of who is looking, with the elbow hanging down
	const FVector Wrist = Target.GetLocation();
	const FVector Along = (Wrist - LeftShoulder).GetSafeNormal();
	const double Distance = FMath::Clamp(FVector::Dist(Wrist, LeftShoulder), FMath::Abs(Upper - Lower) + 0.5, Upper + Lower - 0.5);
	const double Foot = (Upper * Upper - Lower * Lower + Distance * Distance) / (2.0 * Distance);
	const double Height = FMath::Sqrt(FMath::Max(0.0, Upper * Upper - Foot * Foot));
	const FVector Down = (ElbowWay - Along * (ElbowWay | Along)).GetSafeNormal();
	// (measured from the wrist: if the hand is too far for the arm, the shoulder is what moves, and nobody sees it)
	const FVector Elbow = Wrist - Along * (Distance - Foot) + Down * Height;
	const FQuat Turn = FQuat::FindBetweenVectors(OldElbow - OldWrist, Elbow - Wrist);
	for (const int32 Bone : ForearmBones)
	{
		Bones[Bone].SetLocation(Wrist + Turn.RotateVector(Bones[Bone].GetLocation() - OldWrist));
		Bones[Bone].SetRotation((Turn * Bones[Bone].GetRotation()).GetNormalized());
	}
}

void UBFArmsMesh::FinalizeBoneTransform()
{
	TArray<FTransform>& Bones = GetEditableComponentSpaceTransforms();
	if (Keeper.Num() == Bones.Num() && Bones.IsValidIndex(ShoulderL) && Bones.IsValidIndex(ShoulderR))
	{
		if (Bones.IsValidIndex(ElbowL) && Bones.IsValidIndex(HandL) && Bones.IsValidIndex(HandR))
		{
			PlaceLeftArm(Bones);
		}
		const FVector Behind = 0.5 * (Bones[ShoulderL].GetLocation() + Bones[ShoulderR].GetLocation()) + FVector(0.0, -30.0, -34.0);
		for (int32 Bone = 0; Bone < Bones.Num(); ++Bone)
		{
			if (Keeper[Bone] != Bone)
			{
				Bones[Bone] = FTransform(FQuat::Identity, Keeper[Bone] == INDEX_NONE ? Behind : Bones[Keeper[Bone]].GetLocation(), FVector::ZeroVector);
			}
		}
	}
	Super::FinalizeBoneTransform();
}

// ---------------------------------------------------------------------------------------------
// the view
// ---------------------------------------------------------------------------------------------
UBFFirstPersonView::UBFFirstPersonView()
{
	PrimaryComponentTick.bCanEverTick = true;
	SetUsingAbsoluteLocation(true);
	SetUsingAbsoluteRotation(true);
	SetUsingAbsoluteScale(true);
}

UStaticMeshComponent* UBFFirstPersonView::MakePart(const TCHAR* Name, UStaticMesh* Mesh, USceneComponent* Parent, FName Bone)
{
	UStaticMeshComponent* Part = NewObject<UStaticMeshComponent>(GetOwner(), Name);
	Part->SetStaticMesh(Mesh);
	Part->SetupAttachment(Parent, Bone);
	Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Part->SetGenerateOverlapEvents(false);
	Part->SetOnlyOwnerSee(true);
	Part->SetCastShadow(false);
	Part->SetReceivesDecals(false);
	Part->bAffectDistanceFieldLighting = false; // see BFOperatorBody: it moves all the time
	Part->bAffectDynamicIndirectLighting = false;
	Part->SetFirstPersonPrimitiveType(EFirstPersonPrimitiveType::FirstPerson);
	Part->RegisterComponent();
	return Part;
}

void UBFFirstPersonView::Dress(FName Callsign)
{
	const UBFGadgetLibrary* Library = UBFGadgetLibrary::Get();
	USkeletalMesh* Uniform = UBFOperatorBody::LoadUniform(Callsign);
	ABFCharacter* Operator = Cast<ABFCharacter>(GetOwner());
	if (Arms || !Operator || !Library || !Uniform || !Library->Rifle)
	{
		return;
	}
	Arms = NewObject<UBFArmsMesh>(Operator, TEXT("Arms"));
	Arms->SetSkeletalMeshAsset(Uniform);
	Arms->SetupAttachment(this);
	Arms->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Arms->SetGenerateOverlapEvents(false);
	Arms->SetOnlyOwnerSee(true);
	Arms->SetCastShadow(false);
	Arms->SetReceivesDecals(false);
	Arms->SetFirstPersonPrimitiveType(EFirstPersonPrimitiveType::FirstPerson);
	Arms->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
	Arms->SetBoundsScale(3.f);
	Arms->SetForcedLOD(1);
	Arms->SetAnimInstanceClass(UBFOperatorAnim::StaticClass());
	Arms->RegisterComponent();
	Arms->ShowOnlyArms();
	if (UBFOperatorAnim* Anim = Cast<UBFOperatorAnim>(Arms->GetAnimInstance()))
	{
		Anim->Play(Library->RifleIdle, 0.f);
	}

	Rifle = MakePart(TEXT("FirstPersonRifle"), Library->Rifle, Arms, TEXT("hand_r"));
	Rifle->SetRelativeTransform(UBFOperatorAnim::RifleInHand());
	Magazine = MakePart(TEXT("FirstPersonMagazine"), Library->RifleMagazine, Rifle, NAME_None);
	HandMagazine = MakePart(TEXT("FirstPersonHandMagazine"), Library->RifleMagazine, Arms, TEXT("hand_l"));
	HandMagazine->SetRelativeTransform(Library->MagazineInHand);
	HandMagazine->SetVisibility(false);
	Flash = MakePart(TEXT("FirstPersonFlash"), Library->MuzzleFlash, Rifle, NAME_None);
	Flash->SetRelativeLocation(UBFGadgetLibrary::Muzzle());
	Flash->SetVisibility(false);

	FlashLight = NewObject<UPointLightComponent>(Operator, TEXT("FirstPersonFlashLight"));
	FlashLight->SetupAttachment(this);
	FlashLight->SetRelativeLocation(FVector(75.f, 8.f, -6.f));
	FlashLight->SetIntensityUnits(ELightUnits::Candelas);
	FlashLight->SetIntensity(45.f);
	FlashLight->SetLightColor(FLinearColor(1.f, 0.72f, 0.42f));
	FlashLight->SetAttenuationRadius(550.f);
	FlashLight->SetCastShadows(false);
	FlashLight->SetVisibility(false);
	FlashLight->RegisterComponent();

	Operator->Weapon->OnShot.AddUObject(this, &UBFFirstPersonView::OnShot);
	Operator->Weapon->OnReloadStarted.AddUObject(this, &UBFFirstPersonView::StartReload);
	Operator->Weapon->OnSwapped.AddUObject(this, &UBFFirstPersonView::StartSwap);
}

void UBFFirstPersonView::Hide()
{
	for (USceneComponent* Part : TArray<USceneComponent*>({ Arms.Get(), Rifle.Get(), Magazine.Get(), HandMagazine.Get(), Flash.Get(), FlashLight.Get() }))
	{
		if (Part)
		{
			Part->SetVisibility(false);
		}
	}
	SetComponentTickEnabled(false);
}

void UBFFirstPersonView::Show()
{
	// the magazines and the flash come and go by themselves
	for (USceneComponent* Part : TArray<USceneComponent*>({ Arms.Get(), Rifle.Get() }))
	{
		if (Part)
		{
			Part->SetVisibility(true);
		}
	}
	SetComponentTickEnabled(true);
}

bool UBFFirstPersonView::IsReplaying() const
{
	const ABFCharacter* Operator = Cast<ABFCharacter>(GetOwner());
	return Operator && Operator->GetShownView().bOn;
}

void UBFFirstPersonView::Shoot(bool bReplay)
{
	if (!Rifle || !Arms->IsVisible() || bReplay != IsReplaying())
	{
		return;
	}
	// one blow on the springs; aiming, the shoulder takes most of it
	const float Force = FMath::Lerp(1.f, 0.55f, Aim);
	KickVelocity += FVector(-66.f, 74.f, FMath::FRandRange(-26.f, 26.f)) * Force;
	FlashLeft = 0.04f;
	bNewFlash = true;
	Flash->SetRelativeRotation(FRotator(0.f, 90.f, FMath::FRandRange(0.f, 360.f)));
	Flash->SetRelativeScale3D(FVector(FMath::FRandRange(0.65f, 1.f)));

	const ABFCharacter* Operator = Cast<ABFCharacter>(GetOwner());
	const FTransform View = GetComponentTransform();
	const FVector Port = FMath::Lerp(FVector(30.f, 10.f, -9.f), FVector(26.f, 4.f, -8.f), static_cast<double>(Aim));
	ABFImpactEffect::SpawnCasing(GetWorld(), FTransform(View.Rotator(), View.TransformPosition(Port)),
		View.TransformVector(FVector(FMath::FRandRange(-30.f, 30.f), FMath::FRandRange(150.f, 230.f), FMath::FRandRange(90.f, 160.f))) + (Operator ? Operator->GetVelocity() : FVector::ZeroVector));
}

void UBFFirstPersonView::StartReload()
{
	const UBFGadgetLibrary* Library = UBFGadgetLibrary::Get();
	const ABFCharacter* Operator = Cast<ABFCharacter>(GetOwner());
	UBFOperatorAnim* Anim = Arms ? Cast<UBFOperatorAnim>(Arms->GetAnimInstance()) : nullptr;
	if (Anim && Operator && Library && Library->RifleReload && !IsReplaying())
	{
		ReloadTime = 0.f;
		Anim->Play(Library->RifleReload, 0.12f, Library->RifleReload->GetPlayLength() / Operator->Weapon->ReloadSeconds, false);
	}
}

void UBFFirstPersonView::StartSwap()
{
	const UBFGadgetLibrary* Library = UBFGadgetLibrary::Get();
	UBFOperatorAnim* Anim = Arms ? Cast<UBFOperatorAnim>(Arms->GetAnimInstance()) : nullptr;
	if (ReloadTime >= 0.f && Anim && Library)
	{
		Anim->Play(Library->RifleIdle, 0.15f); // the reload is left half way
	}
	ReloadTime = -1.f;
}

void UBFFirstPersonView::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	const ABFCharacter* Operator = Cast<ABFCharacter>(GetOwner());
	const UBFGadgetLibrary* Library = UBFGadgetLibrary::Get();
	UBFOperatorAnim* Anim = Arms ? Cast<UBFOperatorAnim>(Arms->GetAnimInstance()) : nullptr;
	if (!Operator || !Anim || !Library)
	{
		return;
	}
	const float Alpha = IsReplaying() ? 0.f : Operator->Weapon->GetReloadAlpha();
	if (IsReplaying() && ReloadTime >= 0.f)
	{
		StartSwap(); // the reload of now is not part of the replay
	}
	if (ReloadTime >= 0.f)
	{
		ReloadTime += DeltaTime;
		if (ReloadTime >= Operator->Weapon->ReloadSeconds - 0.12f)
		{
			ReloadTime = -1.f;
			Anim->Play(Library->RifleIdle, 0.2f);
		}
	}
	Arms->LeftHandPlace = UBFOperatorAnim::LeftHandAt(Alpha);
	Anim->LeftHandPlace = Arms->LeftHandPlace;

	// the hand pulls out the old magazine and lets it fall, then comes back with the full one
	const bool bInside = UBFOperatorAnim::IsMagazineIn(Alpha);
	if (Magazine->IsVisible() != bInside)
	{
		Magazine->SetVisibility(bInside);
	}
	const bool bInHand = UBFOperatorAnim::IsMagazineInHand(Alpha);
	if (HandMagazine->IsVisible() != bInHand)
	{
		HandMagazine->SetVisibility(bInHand);
		if (!bInHand && !bInside)
		{
			const FBFSurfaceSounds* Metal = UBFSoundLibrary::Get() ? UBFSoundLibrary::Get()->FindSurfaceByName(TEXT("Metal")) : nullptr;
			ABFImpactEffect::SpawnFalling(GetWorld(), Library->RifleMagazine, HandMagazine->GetComponentTransform(), Operator->GetVelocity() + FVector(0.f, 0.f, -60.f), 8.f,
				Metal ? UBFSoundLibrary::Pick(Metal->Impacts) : nullptr, true);
		}
	}
	if (FramesAtRest < 4 && ReloadTime < 0.f)
	{
		// the idle pose of this operator's arms, measured once it has been worked out
		RifleAtRest = UBFOperatorAnim::RifleInHand() * Arms->GetSocketTransform(TEXT("hand_r"), RTS_Component);
		++FramesAtRest;
	}
	FlashLeft -= bNewFlash ? 0.f : DeltaTime;
	bNewFlash = false;
	const bool bLit = FlashLeft > 0.f;
	if (Flash->IsVisible() != bLit)
	{
		Flash->SetVisibility(bLit);
		FlashLight->SetVisibility(bLit);
	}
}

void UBFFirstPersonView::Place(float DeltaTime, FMinimalViewInfo& View)
{
	const ABFCharacter* Operator = Cast<ABFCharacter>(GetOwner());
	const bool bReplay = IsReplaying();
	if (!Arms || !Operator || (Operator->IsDown() && !bReplay))
	{
		return;
	}
	View.PerspectiveNearClipPlane = 1.5f;
	const UCharacterMovementComponent* Move = Operator->GetCharacterMovement();
	const float Speed = bReplay ? Operator->GetShownView().Speed : static_cast<float>(Operator->GetVelocity().Size2D());
	const bool bGround = bReplay || Move->IsMovingOnGround();
	const bool bReloading = !bReplay && Operator->Weapon->GetReloadAlpha() > 0.f;
	const float Delta = FMath::Min(DeltaTime, 0.05f);

	// the sight on the screen is the sight of the bullets: both take the time of the weapon
	Aim = bReplay ? FMath::FInterpTo(Aim, Operator->GetShownView().bAim ? 1.f : 0.f, Delta, 13.f) : Operator->GetAimAlpha();
	Sprint = FMath::FInterpTo(Sprint, bGround && !bReloading && Speed > Operator->WalkSpeed + 40.f ? 1.f : 0.f, Delta, 8.f);
	Low = FMath::FInterpTo(Low, Operator->GetStance() == EBFStance::Prone && Speed > 10.f ? 1.f : 0.f, Delta, 7.f);
	Reload = FMath::FInterpConstantTo(Reload, ReloadTime >= 0.f ? 1.f : 0.f, Delta, ReloadTime >= 0.f ? 3.2f : 4.f);
	const float Show = FMath::SmoothStep(0.f, 1.f, Reload);

	// the weight of the rifle: it starts late and goes a little too far when the view turns
	if (bHasLastView && Delta > UE_SMALL_NUMBER)
	{
		const FRotator Turned = (View.Rotation - LastView).GetNormalized();
		const float Amount = FMath::Lerp(1.f, 0.22f, Aim);
		SwayVelocity += FVector2D(-Turned.Yaw, -Turned.Pitch) * 5.5f * Amount;
	}
	LastView = View.Rotation;
	bHasLastView = true;
	SwayVelocity += (-Sway * 190.f - SwayVelocity * 19.f) * Delta;
	Sway += SwayVelocity * Delta;
	Sway.X = FMath::Clamp(Sway.X, -6.0, 6.0);
	Sway.Y = FMath::Clamp(Sway.Y, -5.0, 5.0);

	KickVelocity += (-Kick * 520.f - KickVelocity * 30.f) * Delta;
	Kick += KickVelocity * Delta;

	Breath += Delta * (Operator->IsExhausted() ? 3.4f : 1.5f);
	StepPhase += Delta * (bGround ? UE_PI * Speed / ABFCharacter::StrideLengthForSpeed(Speed) : 0.f);
	const float Steps = bGround ? FMath::Clamp(Speed / 330.f, 0.f, 1.6f) * FMath::Lerp(1.f, 0.14f, Aim) : 0.f;
	Fall = FMath::FInterpTo(Fall, bGround ? 0.f : FMath::Clamp(static_cast<float>(Operator->GetVelocity().Z) * 0.006f, -2.5f, 2.f), Delta, 8.f);

	// where the rifle is in the view: at the hip, with the sight in front of the eye, or lowered while running
	const FVector Sight = UBFGadgetLibrary::Sight();
	const FVector AimOffset(AimDistance - Sight.Y, Sight.X, -Sight.Z);
	FVector Offset = FMath::Lerp(HipOffset, AimOffset, static_cast<double>(FMath::SmoothStep(0.f, 1.f, Aim)));
	float Up = 0.f;
	float Side = 0.f;
	float Roll = 0.f;

	Offset += FVector(-4.f, -3.f, -5.f) * Sprint + FVector(-3.f, 2.f, -7.f) * Low;
	Up += -16.f * Sprint - 10.f * Low;
	Side += -34.f * Sprint - 12.f * Low;
	Roll += -10.f * Sprint;

	// changing weapon: down out of the view, and up again with the other one
	const float Down = bReplay ? 0.f : FMath::Sin(UE_PI * FMath::Max(Operator->Weapon->GetSwapAlpha(), Operator->GetVaultAlpha())); // or both hands on a sill
	Offset += FVector(-5.f, 2.f, -26.f) * Down;
	Up += -32.f * Down;
	Roll += -14.f * Down;

	// changing the magazine: closer to the middle, muzzle up, the side with the magazine towards the eyes
	Offset += ReloadOffset * Show;
	Up += static_cast<float>(ReloadTurn.Pitch) * Show;
	Side += static_cast<float>(ReloadTurn.Yaw) * Show;
	Roll += static_cast<float>(ReloadTurn.Roll) * Show;

	Offset += FVector(0.0, Sway.X * 0.11, Sway.Y * 0.11);
	Side += static_cast<float>(Sway.X) * 0.55f;
	Up += static_cast<float>(Sway.Y) * 0.55f;
	Roll += static_cast<float>(Sway.X) * 0.9f;

	Offset += FVector(FMath::Cos(StepPhase * 2.f) * 0.25f, FMath::Sin(StepPhase) * 0.75f, -FMath::Abs(FMath::Cos(StepPhase)) * 0.8f + 0.4f) * Steps;
	Roll += FMath::Sin(StepPhase) * 1.3f * Steps;
	Offset += FVector(0.f, FMath::Sin(Breath * 0.5f) * 0.10f, FMath::Sin(Breath) * 0.13f) * FMath::Lerp(1.f, 0.12f, Aim);
	Offset.Z += Fall;

	Offset.X += Kick.X;
	Up += static_cast<float>(Kick.Y);
	Side += static_cast<float>(Kick.Z);

	// leaning, the rifle goes over to the side of the key much more than the head does
	Roll += Operator->LeanWeaponTilt * (bReplay ? 0.f : Operator->GetLeanAlpha());

	// the rifle looks along +Y, the view along +X; it turns about its grip and rolls about the line of sight
	const FQuat Pose = FRotator(Up, Side, 0.f).Quaternion() * FRotator(0.f, -90.f, 0.f).Quaternion();
	FTransform RifleInView(Pose, Offset);
	if (!FMath::IsNearlyZero(Roll))
	{
		const FVector Pivot = FMath::Lerp(FVector(0.0, 3.0, -14.0), FVector::ZeroVector, static_cast<double>(Aim));
		RifleInView = RifleInView * FTransform(-Pivot) * FTransform(FRotator(0.f, 0.f, Roll)) * FTransform(Pivot);
	}

	// aiming, the sight has to stay on the eye even while the arms breathe; changing the magazine the rifle stays in
	// front of the eyes, with a little of the movement of the clip, and the hands work around it
	FTransform RifleInArms = RifleAtRest;
	const float Held = FMath::Max(ReloadTime < 0.f && Show <= 0.f ? Aim : 0.f, 0.82f * Show);
	if (Held > 0.01f)
	{
		RifleInArms.Blend(RifleAtRest, UBFOperatorAnim::RifleInHand() * Arms->GetSocketTransform(TEXT("hand_r"), RTS_Component), Held);
	}
	SetWorldLocationAndRotation(View.Location, View.Rotation);
	const FTransform ArmsInView = RifleInArms.Inverse() * RifleInView;
	Arms->SetRelativeTransform(ArmsInView);
	Arms->LeftShoulder = ArmsInView.InverseTransformPosition(ShoulderInView);
	Arms->ElbowWay = ArmsInView.InverseTransformVectorNoScale(FVector(-0.25, -0.35, -1.0));

	View.bUseFirstPersonParameters = true;
	View.FirstPersonFOV = FMath::Lerp(HipFieldOfView, AimFieldOfView, FMath::SmoothStep(0.f, 1.f, Aim));
	View.FirstPersonScale = DepthScale;
}
