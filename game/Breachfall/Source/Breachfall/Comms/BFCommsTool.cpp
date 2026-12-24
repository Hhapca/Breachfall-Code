#include "Comms/BFCommsTool.h"

#include "AI/BFBotController.h"
#include "Comms/BFPhrases.h"
#include "Engine/World.h"
#include "Game/BFMatchState.h"
#include "Game/BFPlayerState.h"
#include "Gadgets/BFDrone.h"
#include "Gadgets/BFGadgetLibrary.h"
#include "Gadgets/BFObservationTool.h"
#include "Gadgets/BFSecurityCamera.h"
#include "Gadgets/BFVision.h"
#include "Player/BFCharacter.h"
#include "Player/BFPlayerController.h"

UBFCommsTool::UBFCommsTool()
{
	PrimaryComponentTick.bCanEverTick = true;
	SetIsReplicatedByDefault(true);
}

ABFPlayerController* UBFCommsTool::GetPlayer() const
{
	return Cast<ABFPlayerController>(GetOwner());
}

bool UBFCommsTool::CanTalk(EBFSide& OutSide, FName& OutWho) const
{
	const ABFPlayerController* Player = GetPlayer();
	const ABFPlayerState* State = Player ? Player->GetPlayerState<ABFPlayerState>() : nullptr;
	const ABFMatchState* Match = ABFMatchState::Get(this);
	const EBFPhase Phase = Match ? Match->GetPhase() : EBFPhase::Free;
	OutSide = State ? State->GetSide() : EBFSide::None;
	OutWho = State ? State->GetCallsign() : NAME_None;
	return OutSide != EBFSide::None && (Phase == EBFPhase::Droning || Phase == EBFPhase::Action || Phase == EBFPhase::Planted);
}

// ---------------------------------------------------------------------------------------------
// the wheel, on the player's machine
// ---------------------------------------------------------------------------------------------
void UBFCommsTool::OpenWheel()
{
	EBFSide Side = EBFSide::None;
	FName Who;
	if (CanTalk(Side, Who))
	{
		bWheel = true;
		Page = 0;
		Pointer = FVector2D::ZeroVector;
	}
}

void UBFCommsTool::CloseWheel(bool bSay)
{
	if (!bWheel)
	{
		return;
	}
	bWheel = false;
	if (const int32 Phrase = BFPhrases::At(Page, GetPlace()); bSay && Phrase != INDEX_NONE)
	{
		RequestSay(Phrase);
	}
}

void UBFCommsTool::MoveWheel(const FVector2D& Mouse)
{
	Pointer += Mouse * 0.12;
	if (Pointer.SizeSquared() > 1.0)
	{
		Pointer.Normalize();
	}
}

void UBFCommsTool::TurnPage()
{
	Page = (Page + 1) % BFPhrases::Pages();
}

int32 UBFCommsTool::GetPlace() const
{
	if (Pointer.Size() < 0.35)
	{
		return INDEX_NONE;
	}
	const double Degrees = FMath::RadiansToDegrees(FMath::Atan2(Pointer.X, -Pointer.Y)); // 0 at the top, clockwise
	return (FMath::RoundToInt32(Degrees * BFPhrases::PerPage / 360.0) + BFPhrases::PerPage) % BFPhrases::PerPage;
}

void UBFCommsTool::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	const ABFPlayerController* Player = GetPlayer();
	const ABFMatchState* Match = ABFMatchState::Get(this);
	if (!Player || !Player->IsLocalController() || !Match)
	{
		return;
	}
	EBFSide Side = EBFSide::None;
	FName Who;
	const bool bCan = CanTalk(Side, Who);
	if (bWheel && (!bCan || Player->IsPauseMenuOpen()))
	{
		CloseWheel(false);
	}
	// a click for each new message of the side
	double Newest = Heard;
	bool bPlace = false;
	for (const FBFCall& Call : Match->GetCalls(Side))
	{
		Newest = FMath::Max(Newest, Call.Time);
	}
	for (const FBFPing& Ping : Match->GetPings(Side))
	{
		bPlace |= Ping.Time >= Newest;
		Newest = FMath::Max(Newest, Ping.Time);
	}
	if (Newest > Heard)
	{
		Heard = Newest;
		if (const UBFGadgetLibrary* Library = UBFGadgetLibrary::Get())
		{
			UBFGadgetLibrary::Play2D(this, bPlace ? Library->Identified : Library->ToolSwitch, bPlace ? 0.35f : 0.5f, bPlace ? 1.35f : 0.85f);
		}
	}
}

// ---------------------------------------------------------------------------------------------
// the server
// ---------------------------------------------------------------------------------------------
void UBFCommsTool::RequestSay(int32 Phrase)
{
	if (BFPhrases::Wheel().IsValidIndex(Phrase))
	{
		Server_Say(static_cast<uint8>(Phrase));
	}
}

void UBFCommsTool::Server_Ping_Implementation()
{
	Ping();
}

void UBFCommsTool::Server_Say_Implementation(uint8 Phrase)
{
	Say(Phrase);
}

bool UBFCommsTool::GetEye(FTransform& Out, AActor*& OutFrom) const
{
	const ABFPlayerController* Player = GetPlayer();
	const UBFObservationTool* Tool = Player ? Player->GetObservationTool() : nullptr;
	if (Tool && Tool->IsOpen())
	{
		const IBFObservationDevice* Device = Cast<IBFObservationDevice>(Tool->GetDevice());
		if (!Device || !Device->IsDeviceWorking())
		{
			return false;
		}
		Out = Device->GetEyeTransform();
		OutFrom = Tool->GetDevice();
		return true;
	}
	ABFCharacter* Operator = Player ? Cast<ABFCharacter>(Player->GetPawn()) : nullptr;
	if (Operator && !Operator->IsOut())
	{
		FVector Eye;
		FRotator View;
		Operator->GetActorEyesViewPoint(Eye, View);
		Out = FTransform(View, Eye);
		OutFrom = Operator;
		return true;
	}
	return false;
}

bool UBFCommsTool::PointOut(int32 Phrase)
{
	EBFSide Side = EBFSide::None;
	FName Who;
	FTransform Eye;
	AActor* From = nullptr;
	ABFMatchState* Match = ABFMatchState::Get(this);
	if (!CanTalk(Side, Who) || !GetEye(Eye, From) || !Match)
	{
		return false;
	}
	if (AActor* Enemy = BFVision::FindEnemy(GetWorld(), Eye, Side, 1.5f, PingRange, From))
	{
		Match->Mark(Enemy, Side); // in plain sight: the team sees where
		ABFBotController::HearCall(GetWorld(), Enemy->GetActorLocation(), Side);
		return true;
	}
	FVector Point;
	if (!BFVision::LookPoint(GetWorld(), Eye, PingRange, From, Point))
	{
		return false;
	}
	Match->AddPing(Side, Who, Point, Phrase);
	ABFBotController::HearCall(GetWorld(), Point, Side);
	return true;
}

bool UBFCommsTool::Ping()
{
	const double Now = GetWorld()->GetTimeSeconds();
	if (!GetOwner()->HasAuthority() || Now - LastPing < PingEvery)
	{
		return false;
	}
	LastPing = Now;
	return PointOut(INDEX_NONE);
}

bool UBFCommsTool::Say(int32 Phrase)
{
	EBFSide Side = EBFSide::None;
	FName Who;
	ABFMatchState* Match = ABFMatchState::Get(this);
	if (!GetOwner()->HasAuthority() || !Match || !BFPhrases::Wheel().IsValidIndex(Phrase) || !CanTalk(Side, Who))
	{
		return false;
	}
	const double Now = GetWorld()->GetTimeSeconds();
	Said.RemoveAll([Now](double Time) { return Now - Time > PhrasesIn; });
	if (Said.Num() >= MostPhrases)
	{
		return false;
	}
	Said.Add(Now);
	Match->AddCall(Side, Who, Phrase);
	if (BFPhrases::Wheel()[Phrase].bPlace)
	{
		PointOut(Phrase);
	}
	return true;
}
