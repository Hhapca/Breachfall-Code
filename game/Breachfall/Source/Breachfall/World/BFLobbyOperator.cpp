#include "World/BFLobbyOperator.h"

#include "Breachfall.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimSingleNodeInstance.h"
#include "Animation/AnimationAsset.h"
#include "Components/ChildActorComponent.h"
#include "Components/LODSyncComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "TimerManager.h"

ABFLobbyOperator::ABFLobbyOperator()
{
	PrimaryActorTick.bCanEverTick = false;

	Body = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("Body"));
	SetRootComponent(Body);
	Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Body->SetGenerateOverlapEvents(false);
	Body->SetCastShadow(true);
	Body->bCastDynamicShadow = true;
	Body->SetAnimationMode(EAnimationMode::AnimationSingleNode);
	// while the film hides the squad nobody moves: five faces and five uniforms cost the processor a lot
	Body->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::OnlyTickPoseWhenRendered;

	Character = CreateDefaultSubobject<UChildActorComponent>(TEXT("Character"));
	Character->SetupAttachment(Body);
}

USkeletalMeshComponent* ABFLobbyOperator::FindCharacterMesh(FName ComponentName) const
{
	const AActor* Child = Character ? Character->GetChildActor() : nullptr;
	if (!Child)
	{
		return nullptr;
	}
	TInlineComponentArray<USkeletalMeshComponent*> Meshes(Child);
	for (USkeletalMeshComponent* Mesh : Meshes)
	{
		if (Mesh && Mesh->GetFName() == ComponentName)
		{
			return Mesh;
		}
	}
	return nullptr;
}

FVector ABFLobbyOperator::GetNameplateLocation() const
{
	static const FName HeadBone(TEXT("head"));
	const USkeletalMeshComponent* Source = FindCharacterMesh(TEXT("Body"));
	if (!Source)
	{
		Source = Body;
	}
	if (Source && Source->GetSkinnedAsset() && Source->DoesSocketExist(HeadBone))
	{
		// the head bone sits at the base of the skull: add the skull itself (~20 cm)
		return Source->GetSocketLocation(HeadBone) + FVector(0.f, 0.f, 20.f + NameplateHeight);
	}
	return GetActorLocation() + FVector(0.f, 0.f, 180.f + NameplateHeight);
}

void ABFLobbyOperator::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	if (Character && Character->GetChildActorClass() != CharacterClass)
	{
		Character->SetChildActorClass(CharacterClass);
	}
	// also animates the placeholder line-up in the editor viewport
	if (Body && IdleAnimation && !CharacterClass)
	{
		Body->OverrideAnimationData(IdleAnimation, true, true, IdleStartTime, IdlePlayRate);
	}
}

void ABFLobbyOperator::BeginPlay()
{
	Super::BeginPlay();
	if (CharacterClass)
	{
		// the character's construction script sets up its own animation classes: take over a tick later
		GetWorldTimerManager().SetTimerForNextTick(this, &ABFLobbyOperator::StartCharacterIdle);
		return;
	}
	if (Body && IdleAnimation)
	{
		Body->PlayAnimation(IdleAnimation, true);
		Body->SetPlayRate(IdlePlayRate);
		Body->SetPosition(IdleStartTime, false);
	}
}

void ABFLobbyOperator::StartCharacterIdle()
{
	auto Play = [this](USkeletalMeshComponent* Mesh, UAnimationAsset* Animation)
	{
		if (!Mesh || !Animation)
		{
			return;
		}
		Mesh->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::OnlyTickPoseWhenRendered;
		Mesh->PlayAnimation(Animation, true);
		Mesh->SetPlayRate(IdlePlayRate);
		Mesh->SetPosition(IdleStartTime, false);
	};
	// first the uniform: changing the body mesh restarts its animation
	WearUniform();
	// same rate and start on both meshes. The face clip only brings expressions (the face copies head and
	// neck from the body), so it goes with any body idle: the men stand on Epic's relaxed neutral idle
	Play(FindCharacterMesh(TEXT("Body")), IdleAnimation);
	Play(FindCharacterMesh(TEXT("Face")), FaceAnimation);

	// the lobby is a close-up: keep every part of the character on its most detailed level
	if (const AActor* Child = Character ? Character->GetChildActor() : nullptr)
	{
		if (ULODSyncComponent* Sync = Child->FindComponentByClass<ULODSyncComponent>())
		{
			Sync->ForcedLOD = 0;
		}
	}

	FString CaptureDir;
	if (FParse::Value(FCommandLine::Get(), TEXT("BFCaptureDir="), CaptureDir))
	{
		FTimerHandle Unused;
		GetWorldTimerManager().SetTimer(Unused, this, &ABFLobbyOperator::LogCharacterState, 20.f, true, 4.f);
	}
}

void ABFLobbyOperator::WearUniform()
{
	AActor* Child = Character ? Character->GetChildActor() : nullptr;
	USkeletalMeshComponent* CharacterBody = FindCharacterMesh(TEXT("Body"));
	if (!Child || !CharacterBody || (UniformMeshes.IsEmpty() && !BodyUnderUniform))
	{
		return;
	}
	if (BodyUnderUniform && CharacterBody->GetSkeletalMeshAsset() != BodyUnderUniform)
	{
		CharacterBody->SetSkeletalMeshAsset(BodyUnderUniform);
	}
	if (UniformMeshes.IsEmpty() || !UniformPieces.IsEmpty())
	{
		return;
	}

	// the outfit the character was assembled with: every skinned mesh but its body and face
	TInlineComponentArray<USkinnedMeshComponent*> Skinned(Child);
	for (USkinnedMeshComponent* Mesh : Skinned)
	{
		if (Mesh && Mesh != CharacterBody && Mesh->GetFName() != TEXT("Face"))
		{
			Mesh->SetVisibility(false, true);
			Mesh->SetHiddenInGame(true, true);
			Mesh->SetComponentTickEnabled(false);
			UE_LOG(LogBreachfall, Display, TEXT("Lobby %s: hides %s (%s)"), *Callsign.ToString(), *Mesh->GetName(),
				*GetNameSafe(Mesh->GetSkinnedAsset()));
		}
	}

	for (USkeletalMesh* Mesh : UniformMeshes)
	{
		if (!Mesh)
		{
			continue;
		}
		const FName PieceName = MakeUniqueObjectName(Child, USkeletalMeshComponent::StaticClass(),
			*FString::Printf(TEXT("Uniform_%s"), *Mesh->GetName()));
		USkeletalMeshComponent* Piece = NewObject<USkeletalMeshComponent>(Child, PieceName);
		Piece->SetSkeletalMeshAsset(Mesh);
		Piece->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Piece->SetGenerateOverlapEvents(false);
		Piece->SetCastShadow(true);
		Piece->bCastDynamicShadow = true;
		Piece->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::OnlyTickPoseWhenRendered;
		Piece->SetupAttachment(CharacterBody);
		Piece->RegisterComponent();
		// it bends with the body: same bones, the body's pose
		Piece->SetLeaderPoseComponent(CharacterBody, true);
		Child->AddInstanceComponent(Piece);
		UniformPieces.Add(Piece);
	}
	UE_LOG(LogBreachfall, Display, TEXT("Lobby %s: wears %d uniform mesh(es) over %s"), *Callsign.ToString(),
		UniformPieces.Num(), *GetNameSafe(CharacterBody->GetSkeletalMeshAsset()));
}

void ABFLobbyOperator::LogCharacterState() const
{
	static const FName Curves[] = {TEXT("CTRL_expressions_eyeBlinkL"), TEXT("CTRL_expressions_eyeLookDownL"),
		TEXT("CTRL_expressions_eyeSquintInnerL"), TEXT("CTRL_expressions_mouthLipsPressL")};
	static const FName Bones[] = {TEXT("FACIAL_L_EyelidUpperA"), TEXT("FACIAL_L_Eye"), TEXT("FACIAL_C_LipUpper")};
	for (const TCHAR* Part : {TEXT("Body"), TEXT("Face")})
	{
		USkeletalMeshComponent* Mesh = FindCharacterMesh(Part);
		if (!Mesh || !Mesh->GetSkeletalMeshAsset())
		{
			UE_LOG(LogBreachfall, Display, TEXT("Lobby %s %s: no mesh"), *Callsign.ToString(), Part);
			continue;
		}
		FString Line = FString::Printf(TEXT("%s, mode %d, LOD %d"), *GetNameSafe(Mesh->GetSkeletalMeshAsset()),
			static_cast<int32>(Mesh->GetAnimationMode()), Mesh->GetPredictedLODLevel());
		const UAnimInstance* Main = Mesh->GetAnimInstance();
		if (const UAnimSingleNodeInstance* Single = Mesh->GetSingleNodeInstance())
		{
			Line += FString::Printf(TEXT(", plays %s at %.2fs%s"), *GetNameSafe(Single->GetAnimationAsset()),
				Single->GetCurrentTime(), Single->IsPlaying() ? TEXT("") : TEXT(" (stopped)"));
		}
		else
		{
			Line += FString::Printf(TEXT(", anim instance %s"), Main ? *Main->GetClass()->GetName() : TEXT("none"));
		}
		const UAnimInstance* Post = Mesh->GetPostProcessInstance();
		Line += FString::Printf(TEXT(", post-process %s"), Post ? *Post->GetClass()->GetName() : TEXT("none"));
		if (FCString::Strcmp(Part, TEXT("Face")) == 0)
		{
			for (const FName& Curve : Curves)
			{
				Line += FString::Printf(TEXT(", %s %.2f>%.2f"), *Curve.ToString().RightChop(17),
					Main ? Main->GetCurveValue(Curve) : -1.f, Post ? Post->GetCurveValue(Curve) : -1.f);
			}
			const FReferenceSkeleton& Ref = Mesh->GetSkeletalMeshAsset()->GetRefSkeleton();
			const TArray<FTransform> Local = Mesh->GetBoneSpaceTransforms();
			for (const FName& Bone : Bones)
			{
				const int32 Index = Ref.FindBoneIndex(Bone);
				if (Index == INDEX_NONE || !Local.IsValidIndex(Index))
				{
					Line += FString::Printf(TEXT(", %s n/a"), *Bone.ToString());
					continue;
				}
				const FTransform& Rest = Ref.GetRefBonePose()[Index];
				Line += FString::Printf(TEXT(", %s %.2fcm %.1fdeg"), *Bone.ToString(),
					FVector::Dist(Local[Index].GetTranslation(), Rest.GetTranslation()),
					FMath::RadiansToDegrees(Local[Index].GetRotation().AngularDistance(Rest.GetRotation())));
			}
		}
		UE_LOG(LogBreachfall, Display, TEXT("Lobby %s %s: %s"), *Callsign.ToString(), Part, *Line);
	}
}
