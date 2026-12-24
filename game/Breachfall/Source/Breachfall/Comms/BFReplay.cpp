#include "Comms/BFReplay.h"

#include "Components/CapsuleComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Gadgets/BFObservationTool.h"
#include "Player/BFCharacter.h"
#include "Player/BFPlayerController.h"
#include "Weapons/BFWeaponComponent.h"

float FBFReplayClip::GetLength() const
{
	return FMath::Max(0, Frames.Num() - 1) * UBFReplayRecorder::Step;
}

FBFReplayFrame FBFReplayClip::At(float Time, float Before) const
{
	if (Frames.IsEmpty())
	{
		return FBFReplayFrame();
	}
	const float Place = FMath::Clamp(Time / UBFReplayRecorder::Step, 0.f, static_cast<float>(Frames.Num() - 1));
	const int32 First = FMath::FloorToInt32(Place);
	const FBFReplayFrame& A = Frames[First];
	const FBFReplayFrame& B = Frames[FMath::Min(First + 1, Frames.Num() - 1)];
	const float Share = Place - First;
	auto Turn = [Share](float From, float To) { return From + FRotator::NormalizeAxis(To - From) * Share; };
	FBFReplayFrame Now = A;
	Now.Eye = FMath::Lerp(FVector(A.Eye), FVector(B.Eye), static_cast<double>(Share));
	Now.Body = FMath::Lerp(FVector(A.Body), FVector(B.Body), static_cast<double>(Share));
	Now.EyePitch = Turn(A.EyePitch, B.EyePitch);
	Now.EyeYaw = Turn(A.EyeYaw, B.EyeYaw);
	Now.BodyPitch = Turn(A.BodyPitch, B.BodyPitch);
	Now.BodyYaw = Turn(A.BodyYaw, B.BodyYaw);
	Now.bShot = false;
	for (int32 Index = FMath::Max(0, FMath::FloorToInt32(Before / UBFReplayRecorder::Step) + 1); Index <= First; ++Index)
	{
		Now.bShot |= Frames[Index].bShot;
	}
	return Now;
}

float FBFReplayClip::SpeedAt(float Time) const
{
	constexpr float Around = 0.1f;
	return static_cast<float>((FVector(At(Time + Around, Time).Eye) - FVector(At(Time - Around, Time).Eye)).Size2D()) / (2.f * Around);
}

bool UBFReplayRecorder::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* World = Cast<UWorld>(Outer);
	return World && World->IsGameWorld() && Super::ShouldCreateSubsystem(Outer);
}

TStatId UBFReplayRecorder::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UBFReplayRecorder, STATGROUP_Tickables);
}

void UBFReplayRecorder::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	UWorld* World = GetWorld();
	if (!World || World->GetNetMode() == NM_Client || !World->GetAuthGameMode())
	{
		return;
	}
	Next -= DeltaTime;
	if (Next > 0.f)
	{
		return;
	}
	Next = FMath::Max(Next + Step, 0.f);
	const double Now = World->GetTimeSeconds();
	const FInstant* Last = Past.IsEmpty() ? nullptr : &Past.Last();
	FInstant New;
	New.Time = Now;
	for (TActorIterator<ABFCharacter> It(World); It; ++It)
	{
		ABFCharacter* Operator = *It;
		if (Operator->GetSide() == EBFSide::None || Operator->IsStandIn())
		{
			continue;
		}
		FMoment& One = New.Who.Add(Operator);
		Operator->GetActorEyesViewPoint(One.Eye, One.View);
		One.Eye += FRotationMatrix(FRotator(0.f, One.View.Yaw, 0.f)).GetUnitAxis(EAxis::Y) * (Operator->LeanDistance * Operator->GetLeanAlpha());
		One.Location = Operator->GetActorLocation();
		One.HalfHeight = Operator->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
		One.Magazine = Operator->Weapon->GetMagazine();
		One.Weapon = Operator->Weapon->GetWeapon();
		One.bAim = Operator->IsAiming();
		One.bDown = Operator->IsDown();
		const FMoment* Was = Last ? Last->Who.Find(Operator) : nullptr;
		One.bShot = Was && Was->Weapon == One.Weapon && One.Magazine < Was->Magazine;
	}
	Past.Add(MoveTemp(New));
	const double Oldest = Now - BeforeSeconds - AfterSeconds - 0.5;
	Past.RemoveAll([Oldest](const FInstant& Old) { return Old.Time < Oldest; });

	for (int32 Index = Waiting.Num() - 1; Index >= 0; --Index)
	{
		if (Now >= Waiting[Index].Time + AfterSeconds)
		{
			FBFReplayClip Clip;
			if (Build(Waiting[Index], Clip))
			{
				Clips.Add(MoveTemp(Clip));
			}
			Waiting.RemoveAt(Index);
		}
	}
	Clips.RemoveAll([](const FBFReplayClip& Old) { return !IsValid(Old.Victim) || !IsValid(Old.Killer); });
}

bool UBFReplayRecorder::Build(const FWaiting& What, FBFReplayClip& Out) const
{
	Out.Killer = What.Killer.Get();
	Out.Victim = What.Victim.Get();
	if (!Out.Killer || !Out.Victim)
	{
		return false;
	}
	for (const FInstant& Instant : Past)
	{
		const FMoment* Killer = Instant.Who.Find(What.Killer);
		const FMoment* Victim = Instant.Who.Find(What.Victim);
		if (Instant.Time < What.Time - BeforeSeconds || !Killer || !Victim)
		{
			continue;
		}
		if (Killer->bDown && Out.Frames.Num() >= 10)
		{
			break; // they went down too: nothing more to see from there
		}
		FBFReplayFrame& Frame = Out.Frames.AddDefaulted_GetRef();
		Frame.Eye = Killer->Eye;
		Frame.EyePitch = static_cast<float>(FRotator::NormalizeAxis(Killer->View.Pitch));
		Frame.EyeYaw = static_cast<float>(FRotator::NormalizeAxis(Killer->View.Yaw));
		Frame.bShot = Killer->bShot;
		Frame.bAim = Killer->bAim;
		Frame.Body = Victim->Location;
		Frame.BodyPitch = static_cast<float>(FRotator::NormalizeAxis(Victim->View.Pitch));
		Frame.BodyYaw = static_cast<float>(FRotator::NormalizeAxis(Victim->View.Yaw));
		Frame.HalfHeight = static_cast<uint8>(FMath::Clamp(FMath::RoundToInt32(Victim->HalfHeight), 1, 255));
		Frame.bDown = Victim->bDown;
		if (Instant.Time <= What.Time + Step)
		{
			Out.Weapon = Killer->Weapon;
			Out.Distance = static_cast<float>(FVector::Dist(Killer->Location, Victim->Location)) / 100.f;
		}
	}
	return Out.IsUsable();
}

void UBFReplayRecorder::Prepare(ABFCharacter* Victim, const AController* By)
{
	Waiting.RemoveAll([Victim](const FWaiting& Old) { return Old.Victim == Victim; });
	Clips.RemoveAll([Victim](const FBFReplayClip& Old) { return Old.Victim == Victim; });
	ABFCharacter* Killer = By ? Cast<ABFCharacter>(By->GetPawn()) : nullptr;
	if (const ABFPlayerController* Player = Cast<ABFPlayerController>(By); Player && !Killer)
	{
		Killer = Player->GetObservationTool()->GetOperator();
	}
	if (Victim && Killer && Killer != Victim)
	{
		Waiting.Add({ Victim, Killer, GetWorld()->GetTimeSeconds() });
	}
}

bool UBFReplayRecorder::TakeClip(ABFCharacter* Victim, FBFReplayClip& Out)
{
	const int32 Found = Clips.IndexOfByPredicate([Victim](const FBFReplayClip& One) { return One.Victim == Victim; });
	if (Found == INDEX_NONE)
	{
		return false;
	}
	Out = MoveTemp(Clips[Found]);
	Clips.RemoveAt(Found);
	return true;
}

bool UBFReplayRecorder::Has(const ABFCharacter* Victim) const
{
	return Waiting.ContainsByPredicate([Victim](const FWaiting& One) { return One.Victim == Victim; })
		|| Clips.ContainsByPredicate([Victim](const FBFReplayClip& One) { return One.Victim == Victim; });
}
