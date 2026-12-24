#include "Comms/BFWatchTool.h"

#include "Camera/PlayerCameraManager.h"
#include "Characters/BFFirstPersonView.h"
#include "Characters/BFOperatorBody.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Game/BFMatchState.h"
#include "Game/BFPlayerState.h"
#include "Gadgets/BFObservationTool.h"
#include "Net/UnrealNetwork.h"
#include "Player/BFCharacter.h"
#include "Player/BFPlayerController.h"

UBFWatchTool::UBFWatchTool()
{
	PrimaryComponentTick.bCanEverTick = true;
	SetIsReplicatedByDefault(true);
}

void UBFWatchTool::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME_CONDITION(UBFWatchTool, Watched, COND_OwnerOnly);
}

ABFPlayerController* UBFWatchTool::GetPlayer() const
{
	return Cast<ABFPlayerController>(GetOwner());
}

void UBFWatchTool::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	StopPlaying();
	Super::EndPlay(EndPlayReason);
}

void UBFWatchTool::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	const ABFPlayerController* Player = GetPlayer();
	if (!Player)
	{
		return;
	}
	if (Player->HasAuthority())
	{
		Decide(DeltaTime);
	}
	if (bPlaying)
	{
		KeepPlaying(DeltaTime);
	}
	else if (IsValid(Watched) && Player->IsLocalController())
	{
		ShowArms(Watched, !Watched->IsDown()); // on the floor they come and go
	}
}

// ---------------------------------------------------------------------------------------------
// the server: what to look at
// ---------------------------------------------------------------------------------------------
TArray<ABFCharacter*> UBFWatchTool::GetMates() const
{
	TArray<ABFCharacter*> Mates;
	const ABFPlayerController* Player = GetPlayer();
	const ABFPlayerState* State = Player ? Player->GetPlayerState<ABFPlayerState>() : nullptr;
	if (!State || State->GetSide() == EBFSide::None)
	{
		return Mates;
	}
	for (TActorIterator<ABFCharacter> It(GetWorld()); It; ++It)
	{
		if (It->GetSide() == State->GetSide() && !It->IsOut() && !It->IsStandIn() && *It != Player->GetPawn())
		{
			Mates.Add(*It);
		}
	}
	Mates.Sort([](const ABFCharacter& A, const ABFCharacter& B) { return A.GetCallsign().LexicalLess(B.GetCallsign()); });
	return Mates;
}

void UBFWatchTool::Decide(float DeltaTime)
{
	ABFPlayerController* Player = GetPlayer();
	const ABFPlayerState* State = Player->GetPlayerState<ABFPlayerState>();
	const ABFMatchState* Match = ABFMatchState::Get(this);
	const EBFPhase Phase = Match ? Match->GetPhase() : EBFPhase::Free;
	ABFCharacter* Own = Cast<ABFCharacter>(Player->GetPawn());
	if (!State || !State->IsOut() || State->GetSide() == EBFSide::None)
	{
		if (bWatching)
		{
			// a new round, or back in the fight: their own eyes again
			bWatching = false;
			EndReplay();
			Watch(nullptr);
			if (Own && !Player->GetObservationTool()->IsOpen() && Player->GetViewTarget() != Own)
			{
				Player->SetViewTarget(Own);
			}
		}
		return;
	}
	if (!bWatching)
	{
		bWatching = true;
		OutTime = GoneTime = 0.f;
		bSeenReplay = false;
	}
	OutTime += DeltaTime;
	if (Phase != EBFPhase::Action && Phase != EBFPhase::Planted)
	{
		if (ReplayLeft > 0.f)
		{
			EndReplay(); // the round has ended in the meantime: its result matters more
			if (Own)
			{
				Player->SetViewTarget(Own);
			}
		}
		return;
	}
	if (Player->GetObservationTool()->IsOpen())
	{
		return;
	}
	if (ReplayLeft > 0.f)
	{
		ReplayLeft -= DeltaTime;
		if (ReplayLeft > 0.f && IsValid(Clip.Killer))
		{
			return;
		}
		EndReplay();
	}
	UBFReplayRecorder* Recorder = GetWorld()->GetSubsystem<UBFReplayRecorder>();
	if (!bSeenReplay)
	{
		FBFReplayClip New;
		if (Recorder && Own && Recorder->TakeClip(Own, New))
		{
			bSeenReplay = true;
			ReplayLeft = New.GetLength();
			Clip = New;
			Player->SetViewTarget(New.Killer);
			Client_Play(New);
			return;
		}
		if (OutTime < FallSeconds || (Recorder && Own && Recorder->Has(Own)))
		{
			return;
		}
		bSeenReplay = true;
	}
	if (IsValid(Watched) && !Watched->IsOut())
	{
		GoneTime = 0.f;
		if (Player->GetViewTarget() != Watched)
		{
			Player->SetViewTarget(Watched); // back from a drone or a camera
		}
		return;
	}
	GoneTime += DeltaTime;
	if (!IsValid(Watched) || GoneTime >= LingerSeconds)
	{
		GoneTime = 0.f;
		Step(1);
	}
}

void UBFWatchTool::Step(int32 Direction)
{
	const ABFPlayerController* Player = GetPlayer();
	if (!Player || !Player->HasAuthority() || !bWatching || ReplayLeft > 0.f || Player->GetObservationTool()->IsOpen())
	{
		return;
	}
	const TArray<ABFCharacter*> Mates = GetMates();
	if (Mates.IsEmpty())
	{
		return; // nobody left: the picture stays where it is
	}
	const int32 Now = Mates.IndexOfByKey(Watched.Get());
	Watch(Mates[Now == INDEX_NONE ? 0 : (Now + Direction + Mates.Num()) % Mates.Num()]);
}

void UBFWatchTool::Watch(ABFCharacter* Mate)
{
	ABFPlayerController* Player = GetPlayer();
	if (Mate)
	{
		Player->SetViewTarget(Mate);
	}
	if (Mate != Watched)
	{
		ABFCharacter* Before = Watched;
		Watched = Mate;
		OnRep_Watched(Before);
	}
}

void UBFWatchTool::Skip()
{
	if (ReplayLeft > 0.f)
	{
		EndReplay();
	}
	OutTime = FMath::Max(OutTime, FallSeconds); // nor their own fall to the end
	bSeenReplay |= bWatching;
}

void UBFWatchTool::GiveWay()
{
	if (ReplayLeft > 0.f)
	{
		EndReplay();
	}
}

void UBFWatchTool::EndReplay()
{
	if (ReplayLeft > 0.f || bPlaying)
	{
		ReplayLeft = 0.f;
		Client_Stop();
	}
	ReplayLeft = 0.f;
}

// ---------------------------------------------------------------------------------------------
// the keys
// ---------------------------------------------------------------------------------------------
void UBFWatchTool::RequestStep(int32 Direction)
{
	Server_Step(Direction < 0 ? -1 : 1);
}

void UBFWatchTool::RequestSkip()
{
	Server_Skip();
}

void UBFWatchTool::Server_Step_Implementation(int32 Direction)
{
	Step(Direction < 0 ? -1 : 1);
}

void UBFWatchTool::Server_Skip_Implementation()
{
	Skip();
}

// ---------------------------------------------------------------------------------------------
// the player's machine
// ---------------------------------------------------------------------------------------------
void UBFWatchTool::OnRep_Watched(ABFCharacter* Before)
{
	const ABFPlayerController* Player = GetPlayer();
	if (!Player || !Player->IsLocalController())
	{
		return;
	}
	if (IsValid(Before))
	{
		ShowArms(Before, false);
	}
	if (IsValid(Watched))
	{
		ShowArms(Watched, !Watched->IsDown());
	}
	CutPicture();
}

void UBFWatchTool::CutPicture() const
{
	if (const ABFPlayerController* Player = GetPlayer(); Player && Player->PlayerCameraManager)
	{
		Player->PlayerCameraManager->SetGameCameraCutThisFrame(); // nothing of the picture before is kept
	}
}

void UBFWatchTool::ShowArms(ABFCharacter* Of, bool bShow) const
{
	if (!IsValid(Of) || Of->IsLocalPlayer())
	{
		return;
	}
	if (bShow)
	{
		Of->DressFirstPerson();
	}
	if (Of->FirstPerson->IsDressed() && Of->FirstPerson->IsShown() != bShow)
	{
		bShow ? Of->FirstPerson->Show() : Of->FirstPerson->Hide();
	}
}

void UBFWatchTool::Client_Play_Implementation(const FBFReplayClip& NewClip)
{
	StopPlaying();
	Clip = NewClip;
	const ABFPlayerController* Player = GetPlayer();
	if (Player && Player->IsLocalController() && IsValid(Clip.Killer) && IsValid(Clip.Victim) && !Clip.Frames.IsEmpty())
	{
		StartPlaying();
	}
}

void UBFWatchTool::Client_Stop_Implementation()
{
	StopPlaying();
}

void UBFWatchTool::StartPlaying()
{
	bPlaying = true;
	bStandInFell = false;
	PlayTime = 0.f;
	// everybody else is somewhere else by now: only the two of them are shown
	for (TActorIterator<ABFCharacter> It(GetWorld()); It; ++It)
	{
		AActor* Shown = It->Body->GetChildActor();
		if (*It != Clip.Killer && Shown && !Shown->IsHidden())
		{
			Shown->SetActorHiddenInGame(true);
			Hidden.Add(Shown);
		}
	}
	const FBFReplayFrame First = Clip.At(0.f, 0.f);
	const FTransform Where(FRotator(0.f, First.BodyYaw, 0.f), First.Body);
	StandIn = GetWorld()->SpawnActorDeferred<ABFCharacter>(ABFCharacter::StaticClass(), Where, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (StandIn)
	{
		StandIn->BecomeStandIn(Clip.Victim);
		StandIn->FinishSpawning(Where);
		StandIn->DressStandIn(Clip.Victim);
	}
	ShowArms(Clip.Killer, true);
	KeepPlaying(0.f);
	CutPicture();
}

void UBFWatchTool::KeepPlaying(float DeltaTime)
{
	if (!IsValid(Clip.Killer))
	{
		StopPlaying();
		return;
	}
	const float Before = PlayTime;
	PlayTime = FMath::Min(PlayTime + DeltaTime, Clip.GetLength());
	const FBFReplayFrame Now = Clip.At(PlayTime, Before);

	FBFShownView Eyes;
	Eyes.bOn = true;
	Eyes.Eye = Now.Eye;
	Eyes.View = FRotator(Now.EyePitch, Now.EyeYaw, 0.f);
	Eyes.bAim = Now.bAim;
	Eyes.Speed = Clip.SpeedAt(PlayTime);
	Clip.Killer->SetShownView(Eyes);
	if (Now.bShot && PlayTime > Before)
	{
		Clip.Killer->ReplayShot();
	}
	if (StandIn)
	{
		if (!Now.bDown)
		{
			const FVector Pace = DeltaTime > UE_SMALL_NUMBER ? (FVector(Now.Body) - StandIn->GetActorLocation()) / DeltaTime : FVector::ZeroVector;
			StandIn->PoseStandIn(Now.Body, FRotator(Now.BodyPitch, Now.BodyYaw, 0.f), Now.HalfHeight, Pace);
		}
		else if (!bStandInFell)
		{
			bStandInFell = true;
			StandIn->Body->Fall((FVector(Now.Body) - FVector(Now.Eye)).GetSafeNormal2D());
		}
	}
}

void UBFWatchTool::StopPlaying()
{
	if (!bPlaying)
	{
		return;
	}
	bPlaying = false;
	if (IsValid(Clip.Killer))
	{
		Clip.Killer->SetShownView(FBFShownView());
		ShowArms(Clip.Killer, false);
	}
	if (IsValid(StandIn))
	{
		StandIn->Destroy();
	}
	StandIn = nullptr;
	for (const TWeakObjectPtr<AActor>& One : Hidden)
	{
		if (AActor* Shown = One.Get())
		{
			Shown->SetActorHiddenInGame(false);
		}
	}
	Hidden.Reset();
	CutPicture();
}
