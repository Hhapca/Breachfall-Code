#include "Characters/BFOperatorAnim.h"

#include "Animation/AnimInstanceProxy.h"
#include "Animation/AnimNodeBase.h"
#include "Animation/AnimSequence.h"
#include "AnimationRuntime.h"
#include "BoneContainer.h"
#include "BonePose.h"
#include "Gadgets/BFGadgetLibrary.h"
#include "TwoBoneIK.h"

const FTransform& UBFOperatorAnim::RifleInHand()
{
	// the mannequin's grip, with the barrel brought back along the line of sight
	static const FTransform Rifle(FQuat(-0.12088, 0.09926, 0.6304, 0.76035).GetNormalized(), FVector(-7.012, 2.049, 0.0));
	return Rifle;
}

const FTransform& UBFOperatorAnim::LeftHandOnRifle()
{
	static const FTransform Hand(FQuat(-0.6255, -0.65636, 0.41691, 0.06422).GetNormalized(), FVector(4.53, 24.03, 3.81));
	return Hand;
}

FTransform UBFOperatorAnim::LeftHandAt(float Alpha)
{
	const UBFGadgetLibrary* Library = UBFGadgetLibrary::Get();
	// how much it holds the handguard
	const float Holds = Alpha <= 0.f ? 1.f : FMath::Max(1.f - FMath::SmoothStep(0.f, 0.08f, Alpha), FMath::SmoothStep(0.84f, 0.97f, Alpha));
	if (Holds >= 1.f || !Library || Library->ReloadHand.Num() < 2)
	{
		return LeftHandOnRifle();
	}
	const float Where = FMath::Clamp(Alpha, 0.f, 1.f) * (Library->ReloadHand.Num() - 1);
	const int32 Step = FMath::Min(FMath::FloorToInt32(Where), Library->ReloadHand.Num() - 2);
	FTransform Hand;
	Hand.Blend(Library->ReloadHand[Step], Library->ReloadHand[Step + 1], Where - Step);
	FTransform Out;
	Out.Blend(Hand, LeftHandOnRifle(), Holds);
	return Out;
}

/** The part that runs beside the game: it works on its own copy of the layers. */
struct FBFOperatorAnimProxy : public FAnimInstanceProxy
{
	explicit FBFOperatorAnimProxy(UAnimInstance* Instance) : FAnimInstanceProxy(Instance) {}

	virtual void PreUpdate(UAnimInstance* InAnimInstance, float DeltaSeconds) override
	{
		FAnimInstanceProxy::PreUpdate(InAnimInstance, DeltaSeconds);
		const UBFOperatorAnim* Source = CastChecked<UBFOperatorAnim>(InAnimInstance);
		Layers = Source->Layers;
		LookPitch = Source->LookPitch;
		Crouch = Source->Crouch;
		Lean = Source->Lean;
		LeftHand = Source->LeftHand;
		LeftHandPlace = Source->LeftHandPlace;
	}

	virtual bool Evaluate(FPoseContext& Output) override
	{
		Output.ResetToRefPose();
		bool bFirst = true;
		for (const FBFClipLayer& Layer : Layers)
		{
			if (!Layer.Clip)
			{
				continue;
			}
			const FAnimExtractContext When(static_cast<double>(Layer.Time), false, FDeltaTimeRecord(), Layer.bLoop);
			if (bFirst)
			{
				FAnimationPoseData Data(Output);
				Layer.Clip->GetAnimationPose(Data, When);
				LockRoot(Output);
				bFirst = false;
				continue;
			}
			FPoseContext Next(Output);
			Next.ResetToRefPose();
			{
				FAnimationPoseData Data(Next);
				Layer.Clip->GetAnimationPose(Data, When);
				LockRoot(Next);
			}
			FPoseContext Mixed(Output);
			const FAnimationPoseData Old(Output);
			const FAnimationPoseData New(Next);
			FAnimationPoseData Result(Mixed);
			FAnimationRuntime::BlendTwoPosesTogether(Old, New, 1.f - FMath::SmoothStep(0.f, 1.f, Layer.Weight), Result);
			Output = Mixed;
		}
		if (!bFirst)
		{
			Adjust(Output);
		}
		return true;
	}

private:
	/** The capsule moves the operator, not the clip. */
	static void LockRoot(FPoseContext& Output)
	{
		const FCompactPoseBoneIndex Root(0);
		Output.Pose[Root] = Output.Pose.GetRefPose(Root);
	}

	void Adjust(FPoseContext& Output) const
	{
		const FBoneContainer& Bones = Output.Pose.GetBoneContainer();
		auto Find = [&Bones](const TCHAR* Name)
		{
			const int32 Mesh = Bones.GetPoseBoneIndexForBoneName(Name);
			return Mesh == INDEX_NONE ? FCompactPoseBoneIndex(INDEX_NONE) : Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(Mesh));
		};
		FCSPose<FCompactPose> Space;
		Space.InitPose(Output.Pose);
		auto Set = [&Space](const FCompactPoseBoneIndex& Bone, const FTransform& Transform)
		{
			TArray<FBoneTransform, TInlineAllocator<1>> One;
			One.Emplace(Bone, Transform);
			Space.LocalBlendCSBoneTransforms(TArray<FBoneTransform>(One), 1.f);
		};

		// crouch: the hips go down, the feet stay where they are
		const FCompactPoseBoneIndex Pelvis = Find(TEXT("pelvis"));
		if (Crouch > 0.01f && Pelvis.IsValid())
		{
			struct FLeg { FCompactPoseBoneIndex Thigh, Calf, Foot; FTransform FootThen; };
			FLeg Legs[] = {
				{ Find(TEXT("thigh_l")), Find(TEXT("calf_l")), Find(TEXT("foot_l")), FTransform::Identity },
				{ Find(TEXT("thigh_r")), Find(TEXT("calf_r")), Find(TEXT("foot_r")), FTransform::Identity } };
			for (FLeg& Leg : Legs)
			{
				if (Leg.Foot.IsValid())
				{
					Leg.FootThen = Space.GetComponentSpaceTransform(Leg.Foot);
				}
			}
			FTransform Hips = Space.GetComponentSpaceTransform(Pelvis);
			Hips.AddToTranslation(FVector(0.f, -8.f, -40.f) * Crouch);
			Hips.SetRotation(FQuat(FVector::XAxisVector, FMath::DegreesToRadians(-12.f * Crouch)) * Hips.GetRotation());
			Set(Pelvis, Hips);
			for (const FLeg& Leg : Legs)
			{
				if (Leg.Thigh.IsValid() && Leg.Calf.IsValid() && Leg.Foot.IsValid())
				{
					const float Out = Leg.FootThen.GetLocation().X > 0.f ? 14.f : -14.f;
					Reach(Space, Leg.Thigh, Leg.Calf, Leg.Foot, Leg.FootThen, FVector(Out, 60.f, 0.f), 1.f);
				}
			}
		}

		// looking up and down, and leaning: shared between the bones of the back
		if (!FMath::IsNearlyZero(LookPitch, 0.1f) || !FMath::IsNearlyZero(Lean, 0.01f))
		{
			const TCHAR* Back[] = { TEXT("spine_02"), TEXT("spine_03"), TEXT("spine_04"), TEXT("spine_05") };
			const FQuat Bend = FQuat(FVector::XAxisVector, FMath::DegreesToRadians(LookPitch / UE_ARRAY_COUNT(Back)))
				* FQuat(FVector::YAxisVector, FMath::DegreesToRadians(-30.f * Lean / UE_ARRAY_COUNT(Back)));
			for (const TCHAR* Name : Back)
			{
				const FCompactPoseBoneIndex Bone = Find(Name);
				if (Bone.IsValid())
				{
					FTransform Now = Space.GetComponentSpaceTransform(Bone);
					Now.SetRotation((Bend * Now.GetRotation()).GetNormalized());
					Set(Bone, Now);
				}
			}
		}

		// the left hand on the rifle the right hand holds
		const FCompactPoseBoneIndex HandR = Find(TEXT("hand_r"));
		const FCompactPoseBoneIndex HandL = Find(TEXT("hand_l"));
		const FCompactPoseBoneIndex LowerL = Find(TEXT("lowerarm_l"));
		const FCompactPoseBoneIndex UpperL = Find(TEXT("upperarm_l"));
		if (LeftHand > 0.01f && HandR.IsValid() && HandL.IsValid() && LowerL.IsValid() && UpperL.IsValid())
		{
			const FTransform Rifle = UBFOperatorAnim::RifleInHand() * Space.GetComponentSpaceTransform(HandR);
			const FTransform Target = LeftHandPlace * Rifle;
			Reach(Space, UpperL, LowerL, HandL, Target, FVector(18.f, -6.f, -26.f), LeftHand);
		}

		FCSPose<FCompactPose>::ConvertComponentPosesToLocalPoses(MoveTemp(Space), Output.Pose);
	}

	/** Bends a limb so that its end gets to a target; the joint points to Bias from where it is now. */
	static void Reach(FCSPose<FCompactPose>& Space, const FCompactPoseBoneIndex& Upper, const FCompactPoseBoneIndex& Lower,
		const FCompactPoseBoneIndex& End, const FTransform& Target, const FVector& Bias, float Weight)
	{
		FTransform A = Space.GetComponentSpaceTransform(Upper);
		FTransform B = Space.GetComponentSpaceTransform(Lower);
		FTransform C = Space.GetComponentSpaceTransform(End);
		const FVector Where = FMath::Lerp(C.GetLocation(), Target.GetLocation(), Weight);
		const FQuat Turn = FQuat::Slerp(C.GetRotation(), Target.GetRotation(), Weight);
		const FVector Joint = B.GetLocation() + Bias;
		AnimationCore::SolveTwoBoneIK(A, B, C, Joint, Where, false, 1.0, 1.0);
		C.SetRotation(Turn);
		TArray<FBoneTransform> Limb;
		Limb.Emplace(Upper, A);
		Limb.Emplace(Lower, B);
		Limb.Emplace(End, C);
		Space.LocalBlendCSBoneTransforms(Limb, 1.f);
	}

	TArray<FBFClipLayer> Layers;
	float LookPitch = 0.f;
	float Crouch = 0.f;
	float Lean = 0.f;
	float LeftHand = 1.f;
	FTransform LeftHandPlace = FTransform::Identity;
};

FAnimInstanceProxy* UBFOperatorAnim::CreateAnimInstanceProxy()
{
	return new FBFOperatorAnimProxy(this);
}

void UBFOperatorAnim::Play(UAnimSequence* Clip, float FadeSeconds, float Rate, bool bLoop, float StartTime)
{
	if (!Clip)
	{
		return;
	}
	if (!Layers.IsEmpty() && Layers.Last().Clip == Clip && bLoop)
	{
		Layers.Last().Rate = Rate;
		return;
	}
	FBFClipLayer& Layer = Layers.AddDefaulted_GetRef();
	Layer.Clip = Clip;
	Layer.Time = StartTime;
	Layer.Rate = Rate;
	Layer.bLoop = bLoop;
	Layer.FadeSeconds = FadeSeconds;
	Layer.Weight = FadeSeconds <= 0.f || Layers.Num() == 1 ? 1.f : 0.f;
	if (Layers.Num() > 5)
	{
		Layers.RemoveAt(0);
	}
}

void UBFOperatorAnim::NativeUpdateAnimation(float DeltaSeconds)
{
	Super::NativeUpdateAnimation(DeltaSeconds);
	int32 Solid = 0;
	for (int32 Index = 0; Index < Layers.Num(); ++Index)
	{
		FBFClipLayer& Layer = Layers[Index];
		const float Length = Layer.Clip ? Layer.Clip->GetPlayLength() : 0.f;
		Layer.Time += DeltaSeconds * Layer.Rate;
		// a clip played backwards (getting up from a fall) stops at its start
		Layer.Time = Layer.bLoop && Length > 0.f ? FMath::Fmod(Layer.Time, Length) : FMath::Clamp(Layer.Time, 0.f, Length);
		if (Layer.Weight < 1.f)
		{
			Layer.Weight = FMath::Min(1.f, Layer.Weight + DeltaSeconds / FMath::Max(Layer.FadeSeconds, 0.01f));
		}
		if (Layer.Weight >= 1.f)
		{
			Solid = Index; // whatever is under a full layer cannot be seen
		}
	}
	if (Solid > 0)
	{
		Layers.RemoveAt(0, Solid);
	}
}
