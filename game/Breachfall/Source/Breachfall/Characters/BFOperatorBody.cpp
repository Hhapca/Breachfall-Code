#include "Characters/BFOperatorBody.h"

#include "Animation/AnimSequence.h"
#include "Audio/BFSoundLibrary.h"
#include "Breachfall.h"
#include "Characters/BFOperatorAnim.h"
#include "Components/CapsuleComponent.h"
#include "Components/LODSyncComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Gadgets/BFGadgetLibrary.h"
#include "Materials/MaterialInterface.h"
#include "Player/BFCharacter.h"
#include "Rendering/SkeletalMeshRenderData.h"
#include "PhysicsEngine/ConstraintInstance.h"
#include "TimerManager.h"
#include "UObject/UObjectIterator.h"
#include "Weapons/BFImpactEffect.h"
#include "Weapons/BFWeaponComponent.h"

static TAutoConsoleVariable<bool> CVarBFBodies(TEXT("bf.Bodies"), true, TEXT("0: operators without a body (automatic tests)."));

void UBFUniformMesh::GetAdditionalRequiredBonesForLeader(int32 LODIndex, TArray<FBoneIndexType>& InOutRequiredBones) const
{
	const FSkeletalMeshRenderData* Render = GetSkeletalMeshRenderData();
	if (!Render || Render->LODRenderData.IsEmpty())
	{
		return;
	}
	const TArray<int32>& OnBody = GetLeaderBoneMap();
	for (const FBoneIndexType Bone : Render->LODRenderData[FMath::Clamp(LODIndex, 0, Render->LODRenderData.Num() - 1)].RequiredBones)
	{
		if (OnBody.IsValidIndex(Bone) && OnBody[Bone] != INDEX_NONE)
		{
			InOutRequiredBones.AddUnique(static_cast<FBoneIndexType>(OnBody[Bone]));
		}
	}
	InOutRequiredBones.Sort();
}

UBFOperatorBody::UBFOperatorBody()
{
	PrimaryComponentTick.bCanEverTick = true;
	SetRelativeLocationAndRotation(FVector(0.f, 0.f, -92.f), FRotator(0.f, -90.f, 0.f)); // the models look along +Y
}

FString UBFOperatorBody::AssetName(FName Callsign)
{
	FString Name = Callsign.ToString().ToLower();
	if (!Name.IsEmpty())
	{
		Name[0] = FChar::ToUpper(Name[0]);
	}
	return Name;
}

USkeletalMesh* UBFOperatorBody::LoadUniform(FName Callsign)
{
	const FString Name = AssetName(Callsign);
	return LoadObject<USkeletalMesh>(nullptr, *FString::Printf(TEXT("/Game/Characters/Squad/Uniforms/%s/SKM_BF_%s_Uniform.SKM_BF_%s_Uniform"), *Name, *Name, *Name), nullptr, LOAD_NoWarn);
}

float UBFOperatorBody::SoleHeight(const USkeletalMesh* Clothes)
{
	if (!Clothes)
	{
		return 0.f;
	}
	const FBoxSphereBounds Bounds = Clothes->GetImportedBounds();
	return FMath::Clamp(static_cast<float>(Bounds.BoxExtent.Z - Bounds.Origin.Z), 0.f, 8.f);
}

namespace
{
	UClass* LoadCharacter(const FString& Name)
	{
		return LoadClass<AActor>(nullptr, *FString::Printf(TEXT("/Game/Characters/Squad/Built/%s/BP_%s.BP_%s_C"), *Name, *Name, *Name), nullptr, LOAD_NoWarn);
	}

	USkeletalMesh* LoadBodyUnderUniform(const FString& Name)
	{
		return LoadObject<USkeletalMesh>(nullptr, *FString::Printf(TEXT("/Game/Characters/Squad/Uniforms/%s/SKM_BF_%s_BodyUnderUniform.SKM_BF_%s_BodyUnderUniform"), *Name, *Name, *Name), nullptr, LOAD_NoWarn);
	}
}

void UBFOperatorBody::Preload(FName Callsign, TArray<TObjectPtr<UObject>>& Keep)
{
	if (!CVarBFBodies.GetValueOnGameThread())
	{
		return;
	}
	const FString Name = AssetName(Callsign);
	Keep.Add(LoadCharacter(Name));
	Keep.Add(LoadBodyUnderUniform(Name));
	Keep.Add(LoadUniform(Callsign));
}

void UBFOperatorBody::Dress(FName InCallsign)
{
	const UWorld* World = GetWorld();
	if (Callsign == InCallsign || InCallsign.IsNone() || !World || !World->IsGameWorld() || World->GetNetMode() == NM_DedicatedServer || !CVarBFBodies.GetValueOnGameThread())
	{
		return;
	}
	Callsign = InCallsign;
	UClass* Character = LoadCharacter(AssetName(Callsign));
	if (!Character)
	{
		UE_LOG(LogBreachfall, Warning, TEXT("Operator %s: no character to show"), *Callsign.ToString());
		return;
	}
	SetChildActorClass(Character);
	if (AActor* Child = GetChildActor())
	{
		Child->SetOwner(GetOwner()); // so that the player does not see their own body
		Child->SetActorEnableCollision(false);
	}
	World->GetTimerManager().SetTimerForNextTick(FTimerDelegate::CreateUObject(this, &UBFOperatorBody::Finish));
}

USkeletalMeshComponent* UBFOperatorBody::FindMesh(FName Name) const
{
	if (const AActor* Child = GetChildActor())
	{
		TInlineComponentArray<USkeletalMeshComponent*> Meshes(Child);
		for (USkeletalMeshComponent* Mesh : Meshes)
		{
			if (Mesh && Mesh->GetFName() == Name)
			{
				return Mesh;
			}
		}
	}
	return nullptr;
}

void UBFOperatorBody::Finish()
{
	AActor* Child = GetChildActor();
	USkeletalMeshComponent* Body = FindMesh(TEXT("Body"));
	ABFCharacter* Operator = Cast<ABFCharacter>(GetOwner());
	const UBFGadgetLibrary* Library = UBFGadgetLibrary::Get();
	if (!Child || !Body || !Operator)
	{
		return;
	}
	const FString Name = AssetName(Callsign);
	USkeletalMeshComponent* Face = FindMesh(TEXT("Face"));

	// the uniform takes the place of the outfit the character was assembled with (as in the lobby)
	if (USkeletalMesh* Under = LoadBodyUnderUniform(Name))
	{
		Body->SetSkeletalMeshAsset(Under);
	}
	if (USkeletalMesh* Clothes = LoadUniform(Callsign))
	{
		TInlineComponentArray<USkinnedMeshComponent*> Skinned(Child);
		for (USkinnedMeshComponent* Mesh : Skinned)
		{
			if (Mesh && Mesh != Body && Mesh != Face)
			{
				Mesh->DestroyComponent(); // hidden it would still take memory and time
			}
		}
		Uniform = NewObject<UBFUniformMesh>(Child, TEXT("Uniform"));
		Uniform->SetSkeletalMeshAsset(Clothes);
		Sole = SoleHeight(Clothes);
		// under a hat the hair is not drawn: from a few steps away it is made of cards, which come out through the cloth
		const bool bHat = Clothes->GetMaterials().ContainsByPredicate([](const FSkeletalMaterial& Slot)
		{
			const FString Piece = Slot.MaterialSlotName.ToString();
			return Piece.Contains(TEXT("elmetto")) || Piece.Contains(TEXT("basco"));
		});
		TInlineComponentArray<USceneComponent*> Parts(Child);
		for (USceneComponent* Part : Parts)
		{
			// nor is the down on the cheeks, which is drawn only in a close-up
			if ((bHat && Part->GetFName() == TEXT("Hair")) || Part->GetFName() == TEXT("Fuzz"))
			{
				Part->DestroyComponent();
			}
		}
		Uniform->SetupAttachment(Body);
		Uniform->RegisterComponent();
		Uniform->SetLeaderPoseComponent(Body, true);
		Child->AddInstanceComponent(Uniform);
	}

	Body->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
	Body->SetAnimInstanceClass(UBFOperatorAnim::StaticClass());
	if (Face && Library && Library->FaceIdle)
	{
		Face->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::OnlyTickPoseWhenRendered;
		Face->PlayAnimation(Library->FaceIdle, true);
	}

	if (Library)
	{
		auto Hold = [this, Child](const TCHAR* Part, UStaticMesh* Mesh, USceneComponent* Parent, FName Bone, const FTransform& Where)
		{
			UStaticMeshComponent* Made = NewObject<UStaticMeshComponent>(Child, Part);
			Made->SetStaticMesh(Mesh);
			Made->SetupAttachment(Parent, Bone);
			Made->SetRelativeTransform(Where);
			// too small to change the light of a room; moving all the time, it would have its map drawn again at every frame
			Made->bAffectDistanceFieldLighting = false;
			Made->bAffectDynamicIndirectLighting = false;
			Made->RegisterComponent();
			Child->AddInstanceComponent(Made);
			return Made;
		};
		Rifle = Hold(TEXT("Rifle"), Library->Rifle, Body, TEXT("hand_r"), UBFOperatorAnim::RifleInHand());
		Magazine = Hold(TEXT("Magazine"), Library->RifleMagazine, Rifle, NAME_None, FTransform::Identity);
		HandMagazine = Hold(TEXT("HandMagazine"), Library->RifleMagazine, Body, TEXT("hand_l"), Library->MagazineInHand);
		HandMagazine->SetVisibility(false);
		Flash = Hold(TEXT("Flash"), Library->MuzzleFlash, Rifle, NAME_None, FTransform(FRotator(0.f, 90.f, 0.f), UBFGadgetLibrary::Muzzle()));
		Flash->SetCastShadow(false);
		Flash->SetVisibility(false);
		FlashLight = NewObject<UPointLightComponent>(Child, TEXT("FlashLight"));
		FlashLight->SetupAttachment(Rifle);
		FlashLight->SetRelativeLocation(UBFGadgetLibrary::Muzzle() + FVector(0.f, 12.f, 0.f));
		FlashLight->SetIntensityUnits(ELightUnits::Candelas);
		FlashLight->SetIntensity(60.f);
		FlashLight->SetLightColor(FLinearColor(1.f, 0.72f, 0.42f));
		FlashLight->SetAttenuationRadius(500.f);
		FlashLight->SetCastShadows(false);
		FlashLight->SetVisibility(false);
		FlashLight->RegisterComponent();
		Child->AddInstanceComponent(FlashLight);
	}

	// nothing of the body can be hit or seen by its own player; the shadow stays
	TInlineComponentArray<UPrimitiveComponent*> Primitives(Child);
	for (UPrimitiveComponent* Primitive : Primitives)
	{
		Primitive->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Primitive->SetOwnerNoSee(true);
		Primitive->SetCastHiddenShadow(Primitive->CastShadow);
	}
	if (ULODSyncComponent* Sync = Child->FindComponentByClass<ULODSyncComponent>())
	{
		Sync->ForcedLOD = 1;
		Sync->RefreshSyncComponents(); // without the parts taken away
	}
	Skeleton = Body;
	Operator->Weapon->OnShot.AddUObject(this, &UBFOperatorBody::Shoot);
	Operator->Weapon->OnReloadStarted.AddUObject(this, &UBFOperatorBody::StartReload);
	Operator->Weapon->OnSwapped.AddUObject(this, &UBFOperatorBody::StartSwap);
	UpdateAnimation(0.f);
	if (Operator->IsDown())
	{
		Fall(Operator->GetActorForwardVector());
	}
}

FTransform UBFOperatorBody::GetMuzzle() const
{
	if (Rifle)
	{
		return FTransform(FRotator(0.f, 90.f, 0.f), UBFGadgetLibrary::Muzzle()) * Rifle->GetComponentTransform();
	}
	const AActor* Owner = GetOwner();
	return Owner ? FTransform(Owner->GetActorRotation(), Owner->GetActorLocation() + Owner->GetActorForwardVector() * 60.f + FVector(0.f, 0.f, 50.f)) : FTransform::Identity;
}

void UBFOperatorBody::Shoot()
{
	if (!Skeleton || !Rifle)
	{
		return;
	}
	FlashLeft = 0.045f;
	bNewFlash = true;
	Flash->SetRelativeRotation(FRotator(0.f, 90.f, FMath::FRandRange(0.f, 360.f)));
	Flash->SetRelativeScale3D(FVector(FMath::FRandRange(0.8f, 1.2f)));
	const FTransform Gun = Rifle->GetComponentTransform();
	const ABFCharacter* Operator = Cast<ABFCharacter>(GetOwner());
	if (Operator && !Operator->IsLocalPlayer())
	{
		ABFImpactEffect::SpawnCasing(GetWorld(), FTransform(Gun.Rotator(), Gun.TransformPosition(UBFGadgetLibrary::EjectionPort())),
			Gun.TransformVector(FVector(-FMath::FRandRange(120.f, 190.f), FMath::FRandRange(-40.f, 20.f), FMath::FRandRange(80.f, 150.f))) + Operator->GetVelocity());
	}
}

void UBFOperatorBody::StartReload()
{
	ReloadTime = 0.f;
}

void UBFOperatorBody::Fall(const FVector& Direction)
{
	const UBFGadgetLibrary* Library = UBFGadgetLibrary::Get();
	UBFOperatorAnim* Anim = Skeleton ? Cast<UBFOperatorAnim>(Skeleton->GetAnimInstance()) : nullptr;
	if (bFallen || !Anim || !Library || Library->Deaths.IsEmpty())
	{
		return;
	}
	bFallen = true;
	FallDirection = Direction.GetSafeNormal2D();
	ReloadTime = -1.f;
	if (bCollapsed)
	{
		// already on the floor: the weight of the body at once, from where it lies
		bCollapsed = false;
		RiseLeft = 0.f;
		ShowRifle(true);
		FallTime = 10.f;
		return;
	}
	Anim->LeftHand = 0.f;
	Anim->LookPitch = 0.f;
	Anim->Crouch = 0.f;
	Anim->Lean = 0.f;
	Anim->Play(Library->Deaths[ChooseFall(Direction)], 0.12f, 1.f, false);
}

int32 UBFOperatorBody::ChooseFall(const FVector& Direction) const
{
	const UBFGadgetLibrary* Library = UBFGadgetLibrary::Get();
	// pushed from the front he falls back, and so on: front (three ways), back, left, right
	const FVector Local = GetOwner()->GetActorRotation().UnrotateVector(Direction);
	int32 Which = FMath::RandRange(0, 2);
	if (FMath::Abs(Local.Y) > FMath::Abs(Local.X))
	{
		Which = Local.Y > 0.f ? 4 : 5; // hit on the left side by a bullet going right
	}
	else if (Local.X > 0.f)
	{
		Which = 3;
	}
	return Library ? FMath::Clamp(Which, 0, Library->Deaths.Num() - 1) : 0;
}

void UBFOperatorBody::Collapse(const FVector& Direction)
{
	const UBFGadgetLibrary* Library = UBFGadgetLibrary::Get();
	UBFOperatorAnim* Anim = Skeleton ? Cast<UBFOperatorAnim>(Skeleton->GetAnimInstance()) : nullptr;
	if (bFallen || bCollapsed || !Anim || !Library || Library->Deaths.IsEmpty())
	{
		return;
	}
	bCollapsed = true;
	RiseLeft = 0.f;
	ReloadTime = -1.f;
	FloorClip = Library->Deaths[ChooseFall(Direction)];
	Anim->LeftHand = 0.f;
	Anim->LookPitch = 0.f;
	Anim->Crouch = 0.f;
	Anim->Lean = 0.f;
	// the fall, held at its end: on the floor, the hands free for the wound and the rifle slung away
	Anim->Play(FloorClip, 0.12f, 1.f, false);
	ShowRifle(false);
}

void UBFOperatorBody::Rise()
{
	UBFOperatorAnim* Anim = Skeleton ? Cast<UBFOperatorAnim>(Skeleton->GetAnimInstance()) : nullptr;
	if (!bCollapsed || bFallen)
	{
		return;
	}
	bCollapsed = false;
	ShowRifle(true);
	if (Anim && FloorClip)
	{
		// the same fall backwards, quicker than it went
		const float Length = FloorClip->GetPlayLength();
		RiseLeft = ABFCharacter::GetUpSeconds;
		Anim->Play(FloorClip, 0.1f, -Length / RiseLeft, false, Length);
	}
}

FVector UBFOperatorBody::GetChest() const
{
	if (Skeleton && Skeleton->GetBoneIndex(TEXT("spine_03")) != INDEX_NONE)
	{
		return Skeleton->GetBoneLocation(TEXT("spine_03"));
	}
	return GetComponentLocation();
}

void UBFOperatorBody::ShowRifle(bool bShow)
{
	for (UStaticMeshComponent* Part : { Rifle.Get(), Magazine.Get() })
	{
		if (Part)
		{
			Part->SetVisibility(bShow);
		}
	}
}

void UBFOperatorBody::GoLimp()
{
	bLimp = true;
	DropRifle();
	AActor* Child = GetChildActor();
	if (!Child || !Skeleton->GetPhysicsAsset())
	{
		return;
	}
	Child->SetActorEnableCollision(true); // every other piece has its own collision off
	Skeleton->SetCollisionProfileName(TEXT("Ragdoll"));
	for (const ECollisionChannel Through : { ECollisionChannel(BFCollision::Projectile), ECC_Pawn, ECC_Visibility, ECC_Camera, ECC_PhysicsBody })
	{
		Skeleton->SetCollisionResponseToChannel(Through, ECR_Ignore); // only walls, floor and furniture hold it
	}
	// the MetaHuman's joints have strong motors that hold them in the middle of their range: he would fall as stiff as a
	// puppet, with both forearms up in the air. Without them, only the little resistance of the muscles is left.
	for (FConstraintInstance* Joint : Skeleton->Constraints)
	{
		if (!Joint)
		{
			continue;
		}
		Joint->SetAngularDriveParams(0.f, 8.f, 0.f);
		if (Joint->ConstraintBone1.ToString().StartsWith(TEXT("upperarm")))
		{
			Joint->SetAngularTwistLimit(EAngularConstraintMotion::ACM_Limited, 50.f);
			Joint->SetAngularSwing1Limit(EAngularConstraintMotion::ACM_Limited, 70.f);
			Joint->SetAngularSwing2Limit(EAngularConstraintMotion::ACM_Limited, 70.f);
		}
	}
	Skeleton->SetAllBodiesSimulatePhysics(true);
	Skeleton->SetAllBodiesPhysicsBlendWeight(1.f);
	Skeleton->WakeAllRigidBodies();
	// the bullet pushes the chest more than the legs: the body goes down along its line
	Skeleton->AddImpulseToAllBodiesBelow(FallDirection * 70.f, TEXT("pelvis"), true, true);
	Skeleton->AddImpulse(FallDirection * 210.f, TEXT("spine_04"), true);
}

void UBFOperatorBody::DropRifle()
{
	const UWorld* World = GetWorld();
	if (!Rifle || !World)
	{
		return;
	}
	Rifle->DetachFromComponent(FDetachmentTransformRules::KeepWorldTransform);
	const FVector From = Rifle->GetComponentLocation();
	FCollisionQueryParams Query(SCENE_QUERY_STAT(BFDroppedRifle), false, GetOwner());
	Query.AddIgnoredActor(GetChildActor());
	FHitResult Floor;
	RifleFloor = static_cast<float>(World->LineTraceSingleByChannel(Floor, From + FVector(0.f, 0.f, 10.f), From - FVector(0.f, 0.f, 500.f), ECC_Visibility, Query)
		? Floor.ImpactPoint.Z : From.Z - 120.f) + 3.2f; // half its thickness
	RifleVelocity = FallDirection * 70.f + FVector(0.f, 0.f, 40.f);
	// it looks along +Y: lying on its side it has turned a quarter about that line
	const FVector Barrel = Rifle->GetComponentQuat().RotateVector(FVector::YAxisVector).GetSafeNormal2D();
	RifleAtRest = FQuat(FVector::UpVector, FMath::Atan2(Barrel.Y, Barrel.X) - UE_HALF_PI) * FQuat(FVector::YAxisVector, UE_HALF_PI * 0.98f);
	bRifleFalling = true;
}

void UBFOperatorBody::MoveDroppedRifle(float DeltaTime)
{
	const float Step = FMath::Min(DeltaTime, 0.05f);
	RifleVelocity.Z -= 980.f * Step;
	FVector Where = Rifle->GetComponentLocation() + RifleVelocity * Step;
	if (Where.Z <= RifleFloor)
	{
		Where.Z = RifleFloor;
		if (RifleVelocity.Z < -120.f)
		{
			if (const UBFSoundLibrary* Sounds = UBFSoundLibrary::Get())
			{
				if (const FBFSurfaceSounds* Metal = Sounds->FindSurfaceByName(TEXT("Metal")))
				{
					UBFSoundLibrary::PlayAt(this, UBFSoundLibrary::Pick(Metal->Impacts), Where, 0.5f, 0.8f);
				}
			}
		}
		RifleVelocity = FVector(RifleVelocity.X * 0.35f, RifleVelocity.Y * 0.35f, FMath::Max(0.f, -0.22f * RifleVelocity.Z));
		if (RifleVelocity.SizeSquared() < 30.f * 30.f)
		{
			bRifleFalling = false;
		}
	}
	const FQuat Turn = bRifleFalling ? FQuat::Slerp(Rifle->GetComponentQuat(), RifleAtRest, FMath::Min(1.f, 9.f * Step)) : RifleAtRest;
	Rifle->SetWorldLocationAndRotation(Where, Turn);
}

void UBFOperatorBody::UpdateAnimation(float DeltaTime)
{
	const UBFGadgetLibrary* Library = UBFGadgetLibrary::Get();
	const ABFCharacter* Operator = Cast<ABFCharacter>(GetOwner());
	UBFOperatorAnim* Anim = Skeleton ? Cast<UBFOperatorAnim>(Skeleton->GetAnimInstance()) : nullptr;
	if (!Library || !Operator || !Anim || bFallen || bCollapsed)
	{
		return; // on the floor the pose is held
	}
	if (RiseLeft > 0.f)
	{
		RiseLeft -= DeltaTime; // getting up: the clip goes on to its start
		return;
	}
	Anim->LeftHand = FMath::FInterpTo(Anim->LeftHand, 1.f, DeltaTime, 10.f);
	const FVector Velocity = Operator->GetActorRotation().UnrotateVector(Operator->GetVelocity());
	const float Speed = static_cast<float>(Operator->IsOnRope() ? Velocity.Size() : Velocity.Size2D()); // on a rope the feet walk up the wall
	if (ReloadTime >= 0.f && Library->RifleReload)
	{
		ReloadTime += DeltaTime;
		Anim->Play(Library->RifleReload, 0.15f, Library->RifleReload->GetPlayLength() / Operator->Weapon->ReloadSeconds, false);
		if (Anim->GetClip() != Library->RifleReload || ReloadTime >= Operator->Weapon->ReloadSeconds)
		{
			ReloadTime = -1.f;
		}
	}
	else if (Speed < 14.f)
	{
		Anim->Play(Library->RifleIdle, 0.25f);
	}
	else
	{
		const bool bJog = Speed > 270.f;
		const TArray<TObjectPtr<UAnimSequence>>& Clips = bJog ? Library->RifleJog : Library->RifleWalk;
		const float Angle = FMath::RadiansToDegrees(FMath::Atan2(static_cast<float>(Velocity.Y), static_cast<float>(Velocity.X)));
		const int32 Way = FMath::Abs(Angle) <= 50.f ? 0 : FMath::Abs(Angle) >= 130.f ? 1 : Angle < 0.f ? 2 : 3;
		if (Clips.IsValidIndex(Way))
		{
			Anim->Play(Clips[Way], 0.22f, FMath::Clamp(Speed / FMath::Max(bJog ? Library->JogSpeed : Library->WalkSpeed, 1.f), 0.55f, 1.6f));
		}
	}
	Anim->LeftHandPlace = UBFOperatorAnim::LeftHandAt(Operator->Weapon->GetReloadAlpha());

	FVector Eye;
	FRotator View;
	Operator->GetActorEyesViewPoint(Eye, View);
	PitchNow = FMath::FInterpTo(PitchNow, FMath::Clamp(static_cast<float>(FRotator::NormalizeAxis(View.Pitch)), -60.f, 60.f), DeltaTime, 12.f);
	CrouchNow = FMath::FInterpTo(CrouchNow, Operator->IsOnRope() ? 0.7f : Operator->GetStance() == EBFStance::Standing ? 0.f : 1.f, DeltaTime, 9.f);
	Anim->LookPitch = PitchNow;
	Anim->Crouch = CrouchNow;
	Anim->Lean = Operator->GetLeanAlpha();
}

void UBFOperatorBody::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	const ABFCharacter* Operator = Cast<ABFCharacter>(GetOwner());
	if (!Operator || !Skeleton)
	{
		return;
	}
	// the soles on the floor, whatever the height of the capsule (which stays 2 cm over it)
	// (head down on a rope, the soles are where the head was)
	const float ToSole = Sole - Operator->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() - 2.f;
	TurnOver = FMath::FInterpTo(TurnOver, Operator->IsUpsideDown() ? 180.f : 0.f, DeltaTime, 7.f);
	// the quarter turn of the models (they look along +Y) stays under it: without it everybody aimed ninety degrees to their right
	SetRelativeLocationAndRotation(FVector(0.f, 0.f, ToSole * FMath::Cos(FMath::DegreesToRadians(TurnOver))),
		FQuat(FRotator(0.f, 0.f, TurnOver)) * FQuat(FRotator(0.f, -90.f, 0.f)));
	UpdateAnimation(DeltaTime);
	// the fine work on elbows, knees and shoulders only for the bodies on the screen: the bones that count do not need it
	const bool bSeen = Skeleton->WasRecentlyRendered(0.25f) || (Uniform && Uniform->WasRecentlyRendered(0.25f));
	if (Skeleton->GetDisablePostProcessBlueprint() == bSeen)
	{
		Skeleton->SetDisablePostProcessBlueprint(!bSeen);
	}
	if (bFallen)
	{
		constexpr float LimpAfter = 0.26f;
		FallTime += DeltaTime;
		if (!bLimp && FallTime >= LimpAfter)
		{
			GoLimp();
		}
		if (bRifleFalling)
		{
			MoveDroppedRifle(DeltaTime);
		}
	}
	if (Flash)
	{
		FlashLeft -= bNewFlash ? 0.f : DeltaTime; // at least one frame, however long
		bNewFlash = false;
		const bool bLit = FlashLeft > 0.f;
		if (Flash->IsVisible() != bLit)
		{
			Flash->SetVisibility(bLit);
			// in first person the light comes from the arms' own flash
			FlashLight->SetVisibility(bLit && !(Operator->IsLocalPlayer()));
		}
	}
	if (Magazine)
	{
		const float Alpha = Operator->Weapon->GetReloadAlpha();
		Magazine->SetVisibility(!bCollapsed && UBFOperatorAnim::IsMagazineIn(Alpha));
		HandMagazine->SetVisibility(!bCollapsed && UBFOperatorAnim::IsMagazineInHand(Alpha));
	}
}

void UBFOperatorBody::Describe() const
{
	if (!Skeleton)
	{
		return;
	}
	const USkeletalMesh* Mesh = Skeleton->GetSkeletalMeshAsset();
	const FReferenceSkeleton& Bones = Mesh->GetRefSkeleton();
	const double Floor = GetComponentLocation().Z - Sole;
	auto Rest = [&Bones](const TCHAR* Name)
	{
		FTransform Whole = FTransform::Identity;
		for (int32 Bone = Bones.FindBoneIndex(Name); Bone != INDEX_NONE; Bone = Bones.GetParentIndex(Bone))
		{
			Whole = Whole * Bones.GetRefBonePose()[Bone];
		}
		return Whole.GetLocation().Z;
	};
	FString Line;
	for (const TCHAR* Name : { TEXT("pelvis"), TEXT("foot_l"), TEXT("ball_l"), TEXT("foot_r"), TEXT("ball_r") })
	{
		Line += FString::Printf(TEXT("  %s %.1f (rest %.1f)"), Name, Skeleton->GetSocketLocation(Name).Z - Floor - Sole, Rest(Name));
	}
	UE_LOG(LogBreachfall, Display, TEXT("BFBodies: %s sole %.1f%s"), *Callsign.ToString(), Sole, *Line);
	if (bLimp)
	{
		for (const FConstraintInstance* Joint : Skeleton->Constraints)
		{
			const FString Name = Joint ? Joint->ConstraintBone1.ToString() : FString();
			if (Name.Contains(TEXT("arm")) || Name.Contains(TEXT("hand")) || Name.Contains(TEXT("clavicle")))
			{
				const FAngularDriveConstraint& Motor = Joint->ProfileInstance.AngularDrive;
				UE_LOG(LogBreachfall, Display, TEXT("BFBodies:   %s motors: mode %d slerp %d/%d %.1f %.1f, swing %d/%d %.1f %.1f, twist %d/%d %.1f %.1f, soft %d %d, parent dominates %d"), *Name, static_cast<int32>(Motor.AngularDriveMode),
					Motor.SlerpDrive.bEnablePositionDrive, Motor.SlerpDrive.bEnableVelocityDrive, Motor.SlerpDrive.Stiffness, Motor.SlerpDrive.Damping,
					Motor.SwingDrive.bEnablePositionDrive, Motor.SwingDrive.bEnableVelocityDrive, Motor.SwingDrive.Stiffness, Motor.SwingDrive.Damping,
					Motor.TwistDrive.bEnablePositionDrive, Motor.TwistDrive.bEnableVelocityDrive, Motor.TwistDrive.Stiffness, Motor.TwistDrive.Damping,
					Joint->ProfileInstance.ConeLimit.bSoftConstraint, Joint->ProfileInstance.TwistLimit.bSoftConstraint, Joint->ProfileInstance.bParentDominates);
				UE_LOG(LogBreachfall, Display, TEXT("BFBodies:   %s on %s: swing1 %d %.0f now %.0f, swing2 %d %.0f now %.0f, twist %d %.0f now %.0f"), *Name, *Joint->ConstraintBone2.ToString(),
					static_cast<int32>(Joint->GetAngularSwing1Motion()), Joint->GetAngularSwing1Limit(), FMath::RadiansToDegrees(Joint->GetCurrentSwing1()),
					static_cast<int32>(Joint->GetAngularSwing2Motion()), Joint->GetAngularSwing2Limit(), FMath::RadiansToDegrees(Joint->GetCurrentSwing2()),
					static_cast<int32>(Joint->GetAngularTwistMotion()), Joint->GetAngularTwistLimit(), FMath::RadiansToDegrees(Joint->GetCurrentTwist()));
			}
		}
		UE_LOG(LogBreachfall, Display, TEXT("BFBodies:   awake %d"), Skeleton->IsAnyRigidBodyAwake());
	}
}

#if !UE_BUILD_SHIPPING
static FAutoConsoleCommandWithWorld DescribeBodies(TEXT("BFBodies"), TEXT("Every operator's feet over the floor and, once down, the joints of the arms, to the log."),
	FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
	{
		for (TObjectIterator<UBFOperatorBody> Body; Body; ++Body)
		{
			if (Body->GetWorld() == World)
			{
				Body->Describe();
			}
		}
	}));
#endif
