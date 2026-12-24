#include "Gadgets/BFObservationTool.h"

#include "AI/BFBotController.h"
#include "Camera/PlayerCameraManager.h"
#include "Comms/BFCommsTool.h"
#include "Comms/BFWatchTool.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "EngineUtils.h"
#include "Game/BFGameUserSettings.h"
#include "Game/BFMatchState.h"
#include "Game/BFPlayerState.h"
#include "Gadgets/BFDrone.h"
#include "Gadgets/BFDroneKit.h"
#include "Gadgets/BFGadgetLibrary.h"
#include "Gadgets/BFSecurityCamera.h"
#include "Gadgets/BFVision.h"
#include "Input/BFInputConfig.h"
#include "InputActionValue.h"
#include "Net/UnrealNetwork.h"
#include "Player/BFCharacter.h"
#include "Player/BFPlayerController.h"

#define LOCTEXT_NAMESPACE "BFObservationTool"

namespace
{
	enum EToolSound { SoundOpen, SoundClose, SoundSwitch, SoundIdentified };
}

UBFObservationTool::UBFObservationTool()
{
	PrimaryComponentTick.bCanEverTick = true;
	SetIsReplicatedByDefault(true);
}

void UBFObservationTool::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME_CONDITION(UBFObservationTool, Device, COND_OwnerOnly);
}

ABFPlayerController* UBFObservationTool::GetPlayer() const
{
	return Cast<ABFPlayerController>(GetOwner());
}

UBFDroneKit* UBFObservationTool::GetKit() const
{
	const ABFPlayerController* Player = GetPlayer();
	const ABFPlayerState* State = Player ? Player->GetPlayerState<ABFPlayerState>() : nullptr;
	return State ? State->Drones.Get() : nullptr;
}

EBFSide UBFObservationTool::GetSide() const
{
	const ABFPlayerController* Player = GetPlayer();
	const ABFPlayerState* State = Player ? Player->GetPlayerState<ABFPlayerState>() : nullptr;
	return State ? State->GetSide() : EBFSide::None;
}

TArray<AActor*> UBFObservationTool::GetDevices() const
{
	TArray<AActor*> Found;
	switch (GetSide())
	{
	case EBFSide::Attack:
		if (const UBFDroneKit* Kit = GetKit())
		{
			for (ABFDrone* Drone : Kit->GetDeployed())
			{
				Found.Add(Drone);
			}
		}
		break;
	case EBFSide::Defense:
		for (TActorIterator<ABFSecurityCamera> It(GetWorld()); It; ++It)
		{
			if (It->IsDeviceWorking())
			{
				Found.Add(*It);
			}
		}
		Found.Sort([](const AActor& A, const AActor& B) { return CastChecked<ABFSecurityCamera>(&A)->Order < CastChecked<ABFSecurityCamera>(&B)->Order; });
		break;
	default:
		break;
	}
	return Found;
}

bool UBFObservationTool::HasSignal() const
{
	const IBFObservationDevice* Current = Cast<IBFObservationDevice>(Device.Get());
	return Current && Current->IsDeviceWorking();
}

bool UBFObservationTool::CanClose() const
{
	return IsValid(Operator);
}

// ---------------------------------------------------------------------------------------------
// opening, changing, closing
// ---------------------------------------------------------------------------------------------
bool UBFObservationTool::Open(AActor* NewDevice)
{
	ABFPlayerController* Player = GetPlayer();
	IBFObservationDevice* Wanted = Cast<IBFObservationDevice>(NewDevice);
	if (!Player || !Player->HasAuthority() || !Wanted || NewDevice == Device || !GetDevices().Contains(NewDevice))
	{
		return false;
	}
	// on the floor the hands are on the wound, not on the tablet
	if (const ABFCharacter* Own = Cast<ABFCharacter>(Player->GetPawn()); Own && Own->IsDowned())
	{
		return false;
	}
	Player->GetWatchTool()->GiveWay();
	Release();
	if (ABFCharacter* Left = Cast<ABFCharacter>(Player->GetPawn()))
	{
		Operator = Left;
		OperatorView = Player->GetControlRotation();
		Left->ReleaseInput();
	}
	Device = NewDevice;
	LastDevice = NewDevice;
	if (ABFDrone* Drone = Cast<ABFDrone>(NewDevice))
	{
		const FRotator View = Drone->GetEyeTransform().Rotator();
		Player->Possess(Drone); // the drone asks for its keys when it is possessed
		Player->SetControlRotation(View);
	}
	else
	{
		Player->SetViewTarget(NewDevice);
	}
	Wanted->AddWatcher(1);
	OnRep_Device();
	return true;
}

void UBFObservationTool::Release()
{
	if (IBFObservationDevice* Current = Cast<IBFObservationDevice>(Device.Get()))
	{
		Current->AddWatcher(-1);
	}
	Device = nullptr;
	SetScanHeld(false);
}

void UBFObservationTool::Close()
{
	ABFPlayerController* Player = GetPlayer();
	if (!Player || !Player->HasAuthority() || !Device)
	{
		return;
	}
	const bool bWasDrone = Device->IsA<ABFDrone>();
	Release();
	if (IsValid(Operator))
	{
		if (Player->GetPawn() != Operator)
		{
			Player->Possess(Operator);
			Player->SetControlRotation(OperatorView); // the operator looks where they were looking before
		}
		Player->SetViewTarget(Operator);
	}
	else if (bWasDrone)
	{
		Player->UnPossess(); // the operator is about to arrive
	}
	Operator = nullptr;
	OnRep_Device();
}

void UBFObservationTool::OnRep_Device()
{
	SwitchAge = 0.f;
	Scan = 0.f;
	ScanTarget = nullptr;
	if (const ABFPlayerController* Player = GetPlayer(); Player && Player->IsLocalController() && Player->PlayerCameraManager)
	{
		Player->PlayerCameraManager->SetGameCameraCutThisFrame(); // another place: nothing of the picture before is kept
	}
	if (Device)
	{
		TakeKeys();
	}
	else if (const ABFPlayerController* Player = GetPlayer())
	{
		if (ABFCharacter* Back = Cast<ABFCharacter>(Player->GetPawn()))
		{
			Back->TakeKeys();
		}
	}
}

void UBFObservationTool::PlayUI(int32 Which) const
{
	const ABFPlayerController* Player = GetPlayer();
	const UBFGadgetLibrary* Library = UBFGadgetLibrary::Get();
	if (Player && Player->IsLocalController() && Library)
	{
		USoundBase* Sound = Which == SoundOpen ? Library->ToolOpen : Which == SoundClose ? Library->ToolClose
			: Which == SoundSwitch ? Library->ToolSwitch : Library->Identified;
		UBFGadgetLibrary::Play2D(this, Sound, 0.6f);
	}
}

void UBFObservationTool::Toggle()
{
	ABFPlayerController* Player = GetPlayer();
	if (!Player)
	{
		return;
	}
	if (Device)
	{
		if (CanClose() || !Player->HasAuthority())
		{
			PlayUI(SoundClose);
			Server_Close();
		}
		return;
	}
	const TArray<AActor*> Devices = GetDevices();
	if (Devices.IsEmpty())
	{
		Player->ShowNotice(GetSide() == EBFSide::Attack ? LOCTEXT("NoDrone", "NESSUN DRONE SUL CAMPO") : LOCTEXT("NoCamera", "NESSUNA TELECAMERA ATTIVA"), EBFNotice::Info);
		return;
	}
	PlayUI(SoundOpen);
	// the drone thrown last is the one worth looking at; the cameras reopen where the player left them
	AActor* Last = LastDevice.Get();
	Server_Open(Devices.Contains(Last) ? Last : GetSide() == EBFSide::Attack ? Devices.Last() : Devices[0]);
}

void UBFObservationTool::Step(int32 Direction)
{
	const TArray<AActor*> Devices = GetDevices();
	const int32 Current = Devices.IndexOfByKey(Device.Get());
	if (Devices.IsEmpty() || (Devices.Num() == 1 && Current == 0))
	{
		return;
	}
	const int32 Next = Current == INDEX_NONE ? 0 : (Current + Direction + Devices.Num()) % Devices.Num();
	PlayUI(SoundSwitch);
	Server_Open(Devices[Next]);
}

void UBFObservationTool::Server_Open_Implementation(AActor* NewDevice)
{
	Open(NewDevice);
}

void UBFObservationTool::Server_Close_Implementation()
{
	if (CanClose())
	{
		Close();
	}
}

ABFDrone* UBFObservationTool::ThrowDrone()
{
	const ABFPlayerController* Player = GetPlayer();
	ABFCharacter* Thrower = Player ? Cast<ABFCharacter>(Player->GetPawn()) : nullptr;
	UBFDroneKit* Kit = GetKit();
	if (!Player || !Player->HasAuthority() || !Thrower || Thrower->IsDown() || !Kit)
	{
		return nullptr;
	}
	FVector Eye;
	FRotator View;
	Thrower->GetActorEyesViewPoint(Eye, View);
	const FVector Forward = FRotator(FMath::Clamp(FRotator::NormalizeAxis(View.Pitch), -60.f, 40.f), View.Yaw, 0.f).Vector();
	// out of the hand in front of the chest, but never through a wall
	const FVector From = Thrower->GetActorLocation() + FVector(0.f, 0.f, Thrower->GetSimpleCollisionHalfHeight() * 0.35f);
	FVector Start = From + Forward.GetSafeNormal2D() * 52.f;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(BFThrowDrone), false, Thrower);
	FHitResult Hit;
	if (GetWorld()->SweepSingleByChannel(Hit, From, Start, FQuat::Identity, ECC_WorldDynamic, FCollisionShape::MakeSphere(11.f), Params))
	{
		Start = Hit.Location;
	}
	const FVector Velocity = Forward * 520.f + FVector(0.f, 0.f, 170.f) + Thrower->GetVelocity() * 0.6f;
	ABFDrone* Drone = Kit->Launch(Start, View.Yaw, Velocity);
	if (Drone)
	{
		LastDevice = Drone;
		if (const UBFGadgetLibrary* Library = UBFGadgetLibrary::Get())
		{
			UBFGadgetLibrary::PlayQuietAt(Thrower, Library->DroneThrow, Start, 0.8f);
		}
	}
	return Drone;
}

void UBFObservationTool::RequestThrow()
{
	ABFPlayerController* Player = GetPlayer();
	const UBFDroneKit* Kit = GetKit();
	if (!Player || GetSide() != EBFSide::Attack || Device)
	{
		return;
	}
	if (!Kit || Kit->Count(EBFDroneState::Carried) == 0)
	{
		Player->ShowNotice(LOCTEXT("NoneCarried", "NON HAI ALTRI DRONI CON TE"), EBFNotice::Info);
		return;
	}
	Server_Throw();
}

void UBFObservationTool::Server_Throw_Implementation()
{
	ThrowDrone();
}

// ---------------------------------------------------------------------------------------------
// keys
// ---------------------------------------------------------------------------------------------
void UBFObservationTool::BindKeys(UEnhancedInputComponent* Input)
{
	if (!Input)
	{
		return;
	}
	if (!Keys)
	{
		Keys = UBFInputConfig::Create(this);
	}
	Input->BindAction(Keys->DeviceMove, ETriggerEvent::Triggered, this, &UBFObservationTool::Input_Move);
	Input->BindAction(Keys->DeviceLook, ETriggerEvent::Triggered, this, &UBFObservationTool::Input_Look);
	Input->BindAction(Keys->DeviceJump, ETriggerEvent::Started, this, &UBFObservationTool::Input_Jump);
	Input->BindAction(Keys->DeviceBoost, ETriggerEvent::Started, this, &UBFObservationTool::Input_BoostOn);
	Input->BindAction(Keys->DeviceBoost, ETriggerEvent::Completed, this, &UBFObservationTool::Input_BoostOff);
	Input->BindAction(Keys->DeviceScan, ETriggerEvent::Started, this, &UBFObservationTool::Input_ScanOn);
	Input->BindAction(Keys->DeviceScan, ETriggerEvent::Completed, this, &UBFObservationTool::Input_ScanOff);
	Input->BindAction(Keys->DevicePrevious, ETriggerEvent::Started, this, &UBFObservationTool::Input_Previous);
	Input->BindAction(Keys->DeviceNext, ETriggerEvent::Started, this, &UBFObservationTool::Input_Next);
	Input->BindAction(Keys->DeviceClose, ETriggerEvent::Started, this, &UBFObservationTool::Input_Close);
	Input->BindAction(Keys->Ping, ETriggerEvent::Started, this, &UBFObservationTool::Input_Ping);
	Input->BindAction(Keys->Wheel, ETriggerEvent::Started, this, &UBFObservationTool::Input_WheelOn);
	Input->BindAction(Keys->Wheel, ETriggerEvent::Completed, this, &UBFObservationTool::Input_WheelOff);
	Input->BindAction(Keys->DevicePage, ETriggerEvent::Started, this, &UBFObservationTool::Input_Page);
	Input->BindAction(Keys->Pause, ETriggerEvent::Started, this, &UBFObservationTool::Input_Pause);
	Input->BindAction(Keys->Confirm, ETriggerEvent::Started, this, &UBFObservationTool::Input_Confirm);
}

void UBFObservationTool::TakeKeys()
{
	const ABFPlayerController* Player = GetPlayer();
	const ULocalPlayer* Local = Player ? Player->GetLocalPlayer() : nullptr;
	if (UEnhancedInputLocalPlayerSubsystem* Subsystem = Local && Keys ? Local->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>() : nullptr)
	{
		Subsystem->ClearAllMappings();
		Subsystem->AddMappingContext(Keys->DeviceContext, 0);
	}
}

void UBFObservationTool::Input_Move(const FInputActionValue& Value)
{
	if (ABFDrone* Drone = Cast<ABFDrone>(Device.Get()))
	{
		Drone->Drive(Value.Get<FVector2D>());
	}
}

void UBFObservationTool::Input_Look(const FInputActionValue& Value)
{
	ABFPlayerController* Player = GetPlayer();
	if (Player && Player->GetCommsTool()->IsWheelOpen())
	{
		Player->GetCommsTool()->MoveWheel(Value.Get<FVector2D>());
		return;
	}
	if (!Player || !HasSignal())
	{
		return;
	}
	const UBFGameUserSettings* Settings = UBFGameUserSettings::Get();
	const FVector2D Axis = Value.Get<FVector2D>() * (Settings ? Settings->MouseSensitivity : 1.f);
	if (Device->IsA<ABFDrone>())
	{
		Player->AddYawInput(Axis.X);
		Player->AddPitchInput(Axis.Y);
	}
	else
	{
		// the degrees the controller gives the operator for the same movement of the hand (its input scales: 2.5, -2.5)
		Server_Turn(Axis.X * 2.5f, Axis.Y * -2.5f);
	}
}

void UBFObservationTool::Server_Turn_Implementation(float Right, float Up)
{
	if (ABFSecurityCamera* Camera = Cast<ABFSecurityCamera>(Device.Get()))
	{
		Camera->Turn(Right, Up);
	}
}

void UBFObservationTool::Input_Jump(const FInputActionValue& Value)
{
	if (ABFDrone* Drone = Cast<ABFDrone>(Device.Get()))
	{
		Drone->Hop();
	}
}

void UBFObservationTool::Input_BoostOn(const FInputActionValue& Value)
{
	if (ABFDrone* Drone = Cast<ABFDrone>(Device.Get()))
	{
		Drone->SetBoostHeld(true);
	}
}

void UBFObservationTool::Input_BoostOff(const FInputActionValue& Value)
{
	if (ABFDrone* Drone = Cast<ABFDrone>(Device.Get()))
	{
		Drone->SetBoostHeld(false);
	}
}

void UBFObservationTool::Input_Close(const FInputActionValue& Value)
{
	Toggle();
}

void UBFObservationTool::Input_Pause(const FInputActionValue& Value)
{
	if (ABFPlayerController* Player = GetPlayer())
	{
		Player->TogglePauseMenu();
	}
}

void UBFObservationTool::Input_Ping(const FInputActionValue& Value)
{
	if (ABFPlayerController* Player = GetPlayer())
	{
		Player->GetCommsTool()->RequestPing();
	}
}

void UBFObservationTool::Input_WheelOn(const FInputActionValue& Value)
{
	if (ABFPlayerController* Player = GetPlayer())
	{
		Player->GetCommsTool()->OpenWheel();
	}
}

void UBFObservationTool::Input_WheelOff(const FInputActionValue& Value)
{
	if (ABFPlayerController* Player = GetPlayer())
	{
		Player->GetCommsTool()->CloseWheel();
	}
}

void UBFObservationTool::Input_Page(const FInputActionValue& Value)
{
	if (ABFPlayerController* Player = GetPlayer(); Player && Player->GetCommsTool()->IsWheelOpen())
	{
		Player->GetCommsTool()->TurnPage();
	}
}

void UBFObservationTool::Input_Confirm(const FInputActionValue& Value)
{
	if (ABFPlayerController* Player = GetPlayer())
	{
		Player->ConfirmPlayAgain();
	}
}

// ---------------------------------------------------------------------------------------------
// identifying
// ---------------------------------------------------------------------------------------------
void UBFObservationTool::SetScanHeld(bool bHeld)
{
	bScanHeld = bHeld;
	if (!bHeld)
	{
		bScanSpent = false;
		Scan = 0.f;
	}
}

void UBFObservationTool::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	SwitchAge += DeltaTime;
	IdentifiedAlpha = FMath::Max(0.f, IdentifiedAlpha - DeltaTime * 0.8f);

	const IBFObservationDevice* Current = Cast<IBFObservationDevice>(Device.Get());
	if (!Current || !Current->IsDeviceWorking())
	{
		ScanTarget = nullptr;
		Scan = 0.f;
		return;
	}
	AActor* Target = BFVision::FindEnemy(GetWorld(), Current->GetEyeTransform(), GetSide(), ScanHalfAngle, ScanRange, Device);
	if (Target != ScanTarget.Get())
	{
		ScanTarget = Target;
		Scan = 0.f;
	}
	if (!Target || !bScanHeld || bScanSpent)
	{
		Scan = 0.f;
		return;
	}
	Scan = FMath::Min(1.f, Scan + DeltaTime / ScanSeconds);
	if (Scan >= 1.f)
	{
		Scan = 0.f;
		bScanSpent = true;
		IdentifiedAlpha = 1.f;
		PlayUI(SoundIdentified);
		Server_Identify(Target);
	}
}

void UBFObservationTool::Server_Identify_Implementation(AActor* Target)
{
	const IBFObservationDevice* Current = Cast<IBFObservationDevice>(Device.Get());
	ABFMatchState* Match = ABFMatchState::Get(this);
	if (!Current || !Match || !Current->IsDeviceWorking() || BFVision::SideOf(Target) != BFMatch::Opponent(GetSide())
		|| !BFVision::IsActive(Target) || !BFVision::CanSee(GetWorld(), Current->GetEyeTransform().GetLocation(), Target, Device))
	{
		return;
	}
	Match->Mark(Target, GetSide());
	const APawn* Seen = Cast<APawn>(Target);
	if (ABFPlayerController* Enemy = Seen ? Cast<ABFPlayerController>(Seen->GetController()) : nullptr)
	{
		Enemy->Client_Identified();
	}
	else if (ABFBotController* Bot = Seen ? Cast<ABFBotController>(Seen->GetController()) : nullptr)
	{
		Bot->NoteIdentified(Current->GetEyeTransform().GetLocation());
	}
}

#undef LOCTEXT_NAMESPACE
