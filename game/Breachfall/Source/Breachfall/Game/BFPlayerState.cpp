#include "Game/BFPlayerState.h"

#include "Gadgets/BFDroneKit.h"
#include "Game/BFOperators.h"
#include "GameFramework/PlayerController.h"
#include "Net/UnrealNetwork.h"
#include "Weapons/BFWeaponCatalog.h"

ABFPlayerState::ABFPlayerState()
{
	Drones = CreateDefaultSubobject<UBFDroneKit>(TEXT("Drones"));
}

void ABFPlayerState::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ABFPlayerState, Side);
	DOREPLIFETIME(ABFPlayerState, Weapon);
	DOREPLIFETIME(ABFPlayerState, Callsign);
	DOREPLIFETIME(ABFPlayerState, Team);
	DOREPLIFETIME(ABFPlayerState, bOut);
	DOREPLIFETIME(ABFPlayerState, ReturnTime);
	DOREPLIFETIME(ABFPlayerState, bLocked);
	DOREPLIFETIME(ABFPlayerState, Entry);
	DOREPLIFETIME(ABFPlayerState, bDefuser);
	DOREPLIFETIME(ABFPlayerState, Kills);
	DOREPLIFETIME(ABFPlayerState, Deaths);
	DOREPLIFETIME(ABFPlayerState, Assists);
	DOREPLIFETIME(ABFPlayerState, bReverseFire);
}

void ABFPlayerState::Enlist(EBFSide NewSide, FName NewCallsign)
{
	if (!HasAuthority())
	{
		return;
	}
	Side = NewSide;
	Callsign = NewCallsign;
	RecallWeapon();
	bOut = false;
	ReturnTime = 0.0;
	bDefuser = false;
	bLocked = false;
	Entry = 0;
	Drones->Issue(Side == EBFSide::Attack ? UBFDroneKit::DronesPerOperator : 0);
	ForceNetUpdate();
}

void ABFPlayerState::Choose(FName NewCallsign)
{
	Callsign = NewCallsign;
	RecallWeapon();
}

void ABFPlayerState::RecallWeapon()
{
	const int32 Count = BFWeaponCatalog::Primaries(Callsign).Num();
	const uint8* Last = Favourites.Find(BFOperators::Base(Callsign));
	const bool bBot = !Cast<APlayerController>(GetOwner());
	Weapon = static_cast<uint8>(FMath::Clamp(Last ? static_cast<int32>(*Last) : bBot ? FMath::RandRange(0, Count - 1) : 0, 0, Count - 1));
}

void ABFPlayerState::SetWeapon(int32 NewWeapon)
{
	if (HasAuthority() && NewWeapon >= 0 && NewWeapon < BFWeaponCatalog::Primaries(Callsign).Num())
	{
		Weapon = static_cast<uint8>(NewWeapon);
		Favourites.Add(BFOperators::Base(Callsign), Weapon);
	}
}

FName ABFPlayerState::GetPrimary() const
{
	const TArray<FBFWeaponData> Mine = BFWeaponCatalog::Primaries(Callsign);
	return Mine[FMath::Min<int32>(Weapon, Mine.Num() - 1)].Name;
}
