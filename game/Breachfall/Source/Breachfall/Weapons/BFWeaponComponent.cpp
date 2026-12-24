#include "Weapons/BFWeaponComponent.h"

#include "AI/BFBotController.h"
#include "Audio/BFSoundLibrary.h"
#include "Breachfall.h"
#include "Camera/PlayerCameraManager.h"
#include "Characters/BFOperatorBody.h"
#include "Components/PrimitiveComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Gadgets/BFDrone.h"
#include "Gadgets/BFGadgetLibrary.h"
#include "Gadgets/BFSecurityCamera.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/DamageType.h"
#include "Game/BFMatchState.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Net/UnrealNetwork.h"
#include "PhysicalMaterials/PhysicalMaterial.h"
#include "Player/BFCharacter.h"
#include "Weapons/BFImpactEffect.h"
#include "Weapons/BFWeaponCatalog.h"
#include "World/BFBreakableGlass.h"
#include "World/BFHostage.h"
#include "World/BFWall.h"

#define LOCTEXT_NAMESPACE "BFWeapon"

UBFWeaponComponent::UBFWeaponComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	SetIsReplicatedByDefault(true);
}

void UBFWeaponComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(UBFWeaponComponent, bArmed);
	DOREPLIFETIME(UBFWeaponComponent, Primary);
	DOREPLIFETIME(UBFWeaponComponent, Sidearm);
	DOREPLIFETIME(UBFWeaponComponent, bSidearmOut);
	DOREPLIFETIME_CONDITION(UBFWeaponComponent, Magazine, COND_OwnerOnly);
	DOREPLIFETIME_CONDITION(UBFWeaponComponent, Reserve, COND_OwnerOnly);
}

ABFCharacter* UBFWeaponComponent::GetOperator() const
{
	return Cast<ABFCharacter>(GetOwner());
}

const FBFWeaponData* UBFWeaponComponent::DataOf(FName Weapon)
{
	return Weapon.IsNone() ? nullptr : BFWeaponCatalog::Find(Weapon);
}

FText UBFWeaponComponent::GetWeaponName() const
{
	const FName Now = bSidearmOut ? Sidearm : Primary;
	return FText::FromName(Now.IsNone() ? FName(TEXT("ZEFIRO")) : Now);
}

FText UBFWeaponComponent::GetOtherName() const
{
	return Sidearm.IsNone() ? FText::GetEmpty() : FText::FromName(bSidearmOut ? Primary : Sidearm);
}

void UBFWeaponComponent::Give(FName NewPrimary, FName NewSidearm)
{
	if (!GetOwner()->HasAuthority())
	{
		return;
	}
	Primary = NewPrimary;
	Sidearm = NewSidearm;
	bSidearmOut = false;
	Apply();
	if (bArmed)
	{
		Arm();
	}
}

void UBFWeaponComponent::SetDamageScale(float Scale)
{
	DamageScale = Scale;
	Apply();
}

void UBFWeaponComponent::OnRep_Weapon()
{
	Apply();
}

void UBFWeaponComponent::Apply()
{
	const FBFWeaponData* Found = DataOf(bSidearmOut ? Sidearm : Primary);
	const FBFWeaponData Data = Found ? *Found : BFWeaponCatalog::DefaultZefiro();
	MagazineSize = Data.MagazineSize;
	ReserveSize = Data.ReserveSize;
	bAutomatic = Data.bAutomatic;
	Pellets = Data.Pellets;
	ShotPitch = Data.ShotPitch;
	RoundsPerMinute = Data.RoundsPerMinute;
	Damage = Data.Damage * DamageScale;
	FalloffStart = Data.GetFalloffStartCm();
	FalloffEnd = Data.GetFalloffEndCm();
	MinDamageFactor = Data.GetMinDamageFactor();
	ReloadSeconds = Data.ReloadSeconds;
	HipSpread = Data.HipSpread;
	AimSpread = Data.AimSpread;
	AimSeconds = Data.AimSeconds;
	RaiseSeconds = Data.RaiseSeconds;
	PassForce = Data.PassForce;
	PassDepth = Data.PassDepth;
	RecoilUp = Data.RecoilUp;
	RecoilSide = Data.RecoilSide;
}

void UBFWeaponComponent::Arm()
{
	if (GetOwner()->HasAuthority())
	{
		bArmed = true;
		bSidearmOut = false;
		Apply();
		Magazine = MagazineSize;
		Reserve = ReserveSize;
		const FBFWeaponData* Pistol = DataOf(Sidearm);
		OtherMagazine = Pistol ? Pistol->MagazineSize : 0;
		OtherReserve = Pistol ? Pistol->ReserveSize : 0;
	}
}

void UBFWeaponComponent::Disarm()
{
	bTrigger = false;
	Burst = 0;
	ReloadLeft = 0.f;
	SwapLeft = 0.f;
	PulledAt = -1.0;
	if (GetOwner()->HasAuthority())
	{
		bArmed = false;
	}
}

void UBFWeaponComponent::Holster(bool bAway)
{
	bTrigger = false;
	Burst = 0;
	ReloadLeft = 0.f;
	SwapLeft = 0.f;
	PulledAt = -1.0;
	if (GetOwner()->HasAuthority())
	{
		bArmed = !bAway;
	}
}

void UBFWeaponComponent::SetTrigger(bool bHeld)
{
	const ABFCharacter* Operator = GetOperator();
	const bool bWas = bTrigger;
	bTrigger = bHeld && bArmed && !(Operator && Operator->IsWorking());
	if (bTrigger && !bWas)
	{
		PulledAt = GetWorld()->GetTimeSeconds();
	}
	if (!bTrigger)
	{
		bClicked = false;
		Burst = 0;
	}
}

float UBFWeaponComponent::GetSpread() const
{
	const ABFCharacter* Operator = GetOperator();
	if (!Operator)
	{
		return HipSpread;
	}
	// from the hip to the sight little by little: a shot too early goes wide. On the move even the sight is less sure
	const float Speed = static_cast<float>(Operator->GetVelocity().Size2D());
	const float Hip = (HipSpread + 1.5f * FMath::Clamp(Speed / 330.f, 0.f, 1.5f) + 1.2f * Heat) * (Operator->GetStance() == EBFStance::Standing ? 1.f : 0.75f);
	const float Aimed = AimSpread + 0.28f * Heat + 0.45f * FMath::Clamp((Speed - 60.f) / 200.f, 0.f, 1.f);
	float Spread = FMath::Lerp(Hip, FMath::Min(Aimed, Hip), FMath::SmoothStep(0.f, 1.f, Operator->GetAimAlpha()));
	if (Operator->GetCharacterMovement()->IsFalling())
	{
		Spread += 3.f;
	}
	return Spread;
}

float UBFWeaponComponent::GetDamageFactor(float Distance) const
{
	if (Distance <= FalloffStart)
	{
		return 1.f;
	}
	if (FalloffEnd <= FalloffStart)
	{
		return MinDamageFactor;
	}
	const float Alpha = FMath::Clamp((Distance - FalloffStart) / (FalloffEnd - FalloffStart), 0.f, 1.f);
	return FMath::Lerp(1.f, MinDamageFactor, Alpha);
}

float UBFWeaponComponent::GetSideRecoil(int32 Shot) const
{
	if (Shot <= 0)
	{
		return 0.f;
	}
	// Fixed balanced offsets replacing FRandRange(-0.6, 0.6): mean 0, mean |x| = 0.30, matching the old 30-shot average.
	static constexpr float Pattern[] = { -0.15f, -0.45f, 0.30f, 0.55f, -0.30f, 0.05f, -0.55f, 0.15f, 0.45f, -0.05f };
	const float Kick = Pattern[(Shot - 1) % UE_ARRAY_COUNT(Pattern)];
	return RecoilSide * (FMath::Sin(Shot * 0.55f) * 0.8f + Kick);
}

void UBFWeaponComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	Heat = FMath::Max(0.f, Heat - DeltaTime * 2.4f);

	if (SwapLeft > 0.f)
	{
		SwapLeft = FMath::Max(0.f, SwapLeft - DeltaTime);
		return;
	}
	if (ReloadLeft > 0.f)
	{
		ReloadLeft -= DeltaTime;
		if (ReloadLeft <= 0.f)
		{
			ReloadLeft = 0.f;
			if (GetOwner()->HasAuthority())
			{
				const int32 Taken = FMath::Min(MagazineSize - Magazine, Reserve);
				Magazine += Taken;
				Reserve -= Taken;
			}
		}
		return;
	}
	const ABFCharacter* Operator = GetOperator();
	const double Now = GetWorld()->GetTimeSeconds();
	// one shot a pull: a quick click just before the weapon is ready still counts
	const bool bWanted = bAutomatic ? bTrigger : PulledAt >= 0.0 && (bTrigger || Now - PulledAt < 0.15 + RaiseSeconds);
	if (!bWanted || !bArmed || !Operator || !Operator->GetController())
	{
		return;
	}
	if (Now < NextShot || !Operator->IsWeaponUp())
	{
		return; // still coming up from a sprint, or both hands on a sill
	}
	if (Magazine <= 0)
	{
		PulledAt = -1.0;
		if (!bClicked)
		{
			bClicked = true;
			if (const UBFGadgetLibrary* Library = UBFGadgetLibrary::Get())
			{
				UBFGadgetLibrary::PlayQuietAt(this, Library->DryFire, Operator->GetActorLocation(), 0.7f);
			}
			Reload();
		}
		return;
	}
	NextShot = FMath::Max(NextShot, Now - DeltaTime) + 60.0 / RoundsPerMinute;
	PulledAt = -1.0;
	FireOnce();
}

void UBFWeaponComponent::FireOnce()
{
	ABFCharacter* Operator = GetOperator();
	FVector From;
	FRotator View;
	const APlayerController* Player = Cast<APlayerController>(Operator->GetController());
	if (Player && Player->PlayerCameraManager && Operator->IsLocalPlayer())
	{
		// what the player sees, lean included
		From = Player->PlayerCameraManager->GetCameraLocation();
		View = Player->PlayerCameraManager->GetCameraRotation();
	}
	else
	{
		Operator->GetActorEyesViewPoint(From, View);
	}
	// a single bullet goes off the line here; the pellets of a shotgun open up on the server
	const float Spread = GetSpread();
	const FVector Direction = Pellets > 1 ? View.Vector() : FMath::VRandCone(View.Vector(), FMath::DegreesToRadians(Spread));
	Heat = FMath::Min(1.f, Heat + 0.24f);
	++Burst;
	if (Player)
	{
		// the first shots climb most; long bursts follow a fixed side pattern
		const float Climb = RecoilUp * (Burst <= 2 ? 1.25f : Burst < 9 ? 1.f : 0.62f) * FMath::FRandRange(0.85f, 1.15f);
		const float Drift = GetSideRecoil(Burst);
		Operator->AddRecoil(Climb * (Operator->IsAiming() ? 1.f : 1.25f), Drift);
	}
	Server_Fire(From, Direction, Pellets > 1 ? Spread : 0.f);
}

void UBFWeaponComponent::Server_Fire_Implementation(FVector_NetQuantize From, FVector_NetQuantizeNormal Direction, float Spread)
{
	const ABFCharacter* Operator = GetOperator();
	if (!Operator || Operator->IsDown() || Operator->IsWorking() || !bArmed || SwapLeft > 0.f || Magazine <= 0)
	{
		return;
	}
	--Magazine;
	// the eye the client reports has to be near the one the server knows
	FVector Eye;
	FRotator Unused;
	Operator->GetActorEyesViewPoint(Eye, Unused);
	const FVector Start = FVector::Dist(Eye, From) < 120.f ? FVector(From) : Eye;
	if (Pellets > 1 ? ShootAll(Start, Direction, FMath::Clamp(Spread, AimSpread, 12.f)) : Shoot(Start, Direction))
	{
		Client_Hit(bLastBullet);
	}
	PassClose(Start, LastEnd);
	Multicast_Shot(LastEnd);
	ABFBotController::HearShot(GetWorld(), Operator->GetActorLocation(), Operator->GetSide());
}

void UBFWeaponComponent::PassClose(const FVector& From, const FVector& To) const
{
	const ABFCharacter* Shooter = GetOperator();
	for (TActorIterator<ABFCharacter> It(GetWorld()); It; ++It)
	{
		if (Shooter && *It != Shooter && !It->IsDown() && It->GetSide() == BFMatch::Opponent(Shooter->GetSide()))
		{
			const FVector Head = It->GetActorLocation() + FVector(0.0, 0.0, 50.0);
			const double Distance = FVector::Dist(FMath::ClosestPointOnSegment(Head, From, To), Head);
			if (Distance < 130.0 && FVector::Dist(From, Head) > 200.0)
			{
				It->FeelBullet(static_cast<float>(1.0 - Distance / 130.0));
			}
		}
	}
}

bool UBFWeaponComponent::Shoot(const FVector& From, const FVector& Direction)
{
	return Trace(From, Direction, nullptr);
}

bool UBFWeaponComponent::ShootAll(const FVector& From, const FVector& Direction, float Spread)
{
	ABFCharacter* Shooter = GetOperator();
	TMap<ABFCharacter*, FPellets> Struck;
	bool bAny = false;
	bool bLast = false;
	for (int32 Pellet = 0; Pellet < FMath::Max(Pellets, 1); ++Pellet)
	{
		bAny |= Trace(From, FMath::VRandCone(Direction, FMath::DegreesToRadians(Spread)), &Struck);
		bLast |= bLastBullet;
	}
	const ABFMatchState* Match = ABFMatchState::Get(this);
	const bool bHeadsOnly = Match && Match->GetRules().bHeadshotsOnly;
	for (TPair<ABFCharacter*, FPellets>& One : Struck)
	{
		const float Dealt = One.Value.Head + (bHeadsOnly ? 0.f : One.Value.Body);
		if (Dealt <= 0.f)
		{
			continue;
		}
		One.Value.Hit.BoneName = One.Value.Head > 0.f ? FName(TEXT("head")) : NAME_None;
		UGameplayStatics::ApplyPointDamage(One.Key, Dealt, Direction.GetSafeNormal(), One.Value.Hit, Shooter ? Shooter->GetController() : nullptr, Shooter, UDamageType::StaticClass());
		bLast |= One.Key->IsDown();
	}
	bLastBullet = bLast;
	return bAny;
}

float UBFWeaponComponent::GetPassable(FName Surface)
{
	// from one face to the other of the whole thing: most of a cupboard or of a sofa is air and stuffing
	if (Surface == TEXT("Wood") || Surface == TEXT("Plaster"))
	{
		return 55.f;
	}
	if (Surface == TEXT("Glass"))
	{
		return 30.f;
	}
	if (Surface == TEXT("Metal"))
	{
		return 2.5f; // a sheet, not a plate
	}
	return Surface == TEXT("Default") ? 80.f : 0.f; // cloth, stuffing, things of every day; nothing through stone and earth
}

bool UBFWeaponComponent::FindExit(const FHitResult& Hit, const FVector& Along, FName Surface, FVector& OutExit) const
{
	const float Deepest = GetPassable(Surface) * PassDepth;
	UPrimitiveComponent* Thing = Hit.GetComponent();
	if (Deepest <= 0.f || !Thing || Thing->Bounds.SphereRadius > 600.f)
	{
		return false; // floors, ground and the shell of the house
	}
	// back from the other side, on this thing only: what is met first is its far face
	FHitResult Back;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(BFExit), true);
	const FVector Far = Hit.ImpactPoint + Along * (Deepest + 1.f);
	if (!Thing->LineTraceComponent(Back, Far, Hit.ImpactPoint + Along * 0.1f, Params) || Back.bStartPenetrating)
	{
		return false;
	}
	OutExit = Back.ImpactPoint;
	return true;
}

bool UBFWeaponComponent::Trace(const FVector& From, const FVector& Direction, TMap<ABFCharacter*, FPellets>* Gather)
{
	UWorld* World = GetWorld();
	ABFCharacter* Shooter = GetOperator();
	const FVector Along = Direction.GetSafeNormal();
	const FVector End = From + Along * Range;
	LastEnd = End;
	bLastBullet = false;

	FCollisionQueryParams Params(SCENE_QUERY_STAT(BFBullet), true, Shooter);
	Params.bReturnPhysicalMaterial = true;
	FVector Start = From;
	float Force = Damage;
	int32 Passed = 0;
	for (int32 Layer = 0; Layer < 10; ++Layer)
	{
		FHitResult Hit;
		if (!World->LineTraceSingleByChannel(Hit, Start, End, BFCollision::Projectile, Params))
		{
			return false;
		}
		AActor* Target = Hit.GetActor();
		if (ABFCharacter* Operator = Cast<ABFCharacter>(Target))
		{
			FVector Point;
			bool bHead = false;
			bool bLegs = false;
			if (!Operator->ResolveBullet(From, Along, Point, bHead, &bLegs))
			{
				Params.AddIgnoredActor(Operator); // past the shoulder: inside the capsule but not on the body
				continue;
			}
			LastEnd = Point;
			Hit.ImpactPoint = Point;
			Hit.BoneName = bHead ? FName(TEXT("head")) : NAME_None; // the operator tells the head from the rest by this
			const float Hurt = Force * GetDamageFactor(FVector::Dist(From, Point)) * (bLegs ? LegsFactor : 1.f);
			if (Gather)
			{
				FPellets& Sum = Gather->FindOrAdd(Operator);
				(bHead ? Sum.Head : Sum.Body) += bHead ? Hurt * PelletHeadFactor : Hurt;
				Sum.Hit = Hit;
				Multicast_Impact(Point, -Along, TEXT("Cloth"), nullptr);
				return true;
			}
			const float Dealt = bHead ? HeadDamage : Hurt;
			UGameplayStatics::ApplyPointDamage(Operator, Dealt, Along, Hit, Shooter ? Shooter->GetController() : nullptr, Shooter, UDamageType::StaticClass());
			Multicast_Impact(Point, -Along, TEXT("Cloth"), nullptr);
			bLastBullet = Operator->IsDown();
			return true;
		}
		LastEnd = Hit.ImpactPoint;
		if (ABFWall* Wall = Cast<ABFWall>(Target))
		{
			// plasterboard: a hole in, a larger one out, and on with less force; the steel of a reinforcement stops it
			const FName Surface = Wall->GetSurfaceAt(Hit.ImpactPoint);
			FVector Exit;
			const bool bThrough = Wall->Shot(Hit, Along, Exit, Force, Pellets > 1);
			Multicast_Impact(Hit.ImpactPoint, Hit.ImpactNormal, Surface, Surface == TEXT("Metal") ? Hit.GetComponent() : nullptr);
			if (!bThrough || Passed >= MaxPassed)
			{
				return false;
			}
			Multicast_Impact(Exit, Along, Wall->GetSurfaceAt(Exit), nullptr);
			Params.AddIgnoredActor(Wall);
			Start = Exit;
			Force *= PassForce;
			++Passed;
			continue;
		}
		if (Target)
		{
			UGameplayStatics::ApplyPointDamage(Target, Force, Along, Hit, Shooter ? Shooter->GetController() : nullptr, Shooter, UDamageType::StaticClass());
			if (Target->IsA<ABFHostage>())
			{
				Multicast_Impact(Hit.ImpactPoint, -Along, TEXT("Cloth"), nullptr);
				return true;
			}
			if (Target->IsA<ABFBreakableGlass>())
			{
				Params.AddIgnoredActor(Target); // a window pane does not stop a bullet
				Start = Hit.ImpactPoint;
				Force *= 0.9f;
				continue;
			}
			if (Target->IsA<ABFDrone>() || Target->IsA<ABFSecurityCamera>())
			{
				bLastBullet = true;
				return true; // they show their own end
			}
		}
		UPrimitiveComponent* On = Hit.GetComponent();
		if (On && On->IsSimulatingPhysics())
		{
			On->AddImpulseAtLocation(Along * 2600.f, Hit.ImpactPoint);
		}
		const FName Surface = UBFSoundLibrary::SurfaceNameOf(Hit.PhysMaterial.Get());
		Multicast_Impact(Hit.ImpactPoint, Hit.ImpactNormal, Surface, On);
		// a door, a table, a sofa: through and on with less force
		FVector Exit;
		if (Passed >= MaxPassed || !FindExit(Hit, Along, Surface, Exit))
		{
			return false;
		}
		Multicast_Impact(Exit, Along, Surface, On);
		Params.AddIgnoredComponent(On);
		Start = Exit;
		Force *= PassForce;
		++Passed;
	}
	return false;
}

void UBFWeaponComponent::Multicast_Impact_Implementation(FVector_NetQuantize Location, FVector_NetQuantizeNormal Normal, FName Surface, UPrimitiveComponent* On)
{
	if (Surface == TEXT("Cloth"))
	{
		ABFImpactEffect::SpawnBurst(GetWorld(), Location, Normal, EBFImpact::Cloth);
		return;
	}
	ABFImpactEffect::BulletHit(GetWorld(), Location, Normal, Surface, On);
}

void UBFWeaponComponent::Multicast_Shot_Implementation(FVector_NetQuantize End)
{
	const ABFCharacter* Operator = GetOperator();
	const UBFGadgetLibrary* Library = UBFGadgetLibrary::Get();
	OnShot.Broadcast();
	if (!Operator || !Library)
	{
		return;
	}
	USoundBase* Sound = UBFSoundLibrary::Pick(Library->Shots);
	FVector Muzzle = Operator->Body->GetMuzzle().GetLocation();
	if (Operator->IsLocalPlayer())
	{
		UBFGadgetLibrary::Play2D(this, Sound, 0.85f, ShotPitch);
		const APlayerController* Player = CastChecked<APlayerController>(Operator->GetController());
		const FRotationMatrix View(Player->PlayerCameraManager->GetCameraRotation());
		Muzzle = Player->PlayerCameraManager->GetCameraLocation() + View.GetUnitAxis(EAxis::X) * 70.f
			+ View.GetUnitAxis(EAxis::Y) * (Operator->IsAiming() ? 0.f : 9.f) - View.GetUnitAxis(EAxis::Z) * (Operator->IsAiming() ? 6.f : 10.f);
	}
	else
	{
		UBFGadgetLibrary::PlayLoudAt(this, Sound, Muzzle, 1.f, ShotPitch);
	}
	ABFImpactEffect::SpawnTracer(GetWorld(), Muzzle, End);
}

void UBFWeaponComponent::PlayShotSound() const
{
	if (const UBFGadgetLibrary* Library = UBFGadgetLibrary::Get())
	{
		UBFGadgetLibrary::Play2D(this, UBFSoundLibrary::Pick(Library->Shots), 0.55f, ShotPitch);
	}
}

void UBFWeaponComponent::Client_Hit_Implementation(bool bLast)
{
	if (ABFCharacter* Operator = GetOperator())
	{
		Operator->ShowHitMarker(bLast);
		// a tick for a hit, a lower one when the target is out of the fight: the eyes are busy
		if (const UBFGadgetLibrary* Library = UBFGadgetLibrary::Get(); Library && Operator->IsLocalPlayer())
		{
			UBFGadgetLibrary::Play2D(this, Library->DryFire, bLast ? 0.5f : 0.3f, bLast ? 1.15f : 1.9f);
		}
	}
}

void UBFWeaponComponent::Reload()
{
	if (bArmed && ReloadLeft <= 0.f && SwapLeft <= 0.f && Magazine < MagazineSize && Reserve > 0)
	{
		Server_Reload();
	}
}

void UBFWeaponComponent::Server_Reload_Implementation()
{
	if (bArmed && ReloadLeft <= 0.f && SwapLeft <= 0.f && Magazine < MagazineSize && Reserve > 0)
	{
		Multicast_Reload();
	}
}

void UBFWeaponComponent::Swap(bool bToSidearm)
{
	const ABFCharacter* Operator = GetOperator();
	if (bArmed && SwapLeft <= 0.f && bToSidearm != bSidearmOut && !Sidearm.IsNone() && Operator && !Operator->IsDown() && !Operator->IsWorking())
	{
		Server_Swap(bToSidearm);
	}
}

void UBFWeaponComponent::Server_Swap_Implementation(bool bToSidearm)
{
	const ABFCharacter* Operator = GetOperator();
	if (!bArmed || SwapLeft > 0.f || bToSidearm == bSidearmOut || Sidearm.IsNone() || !Operator || Operator->IsDown() || Operator->IsWorking())
	{
		return;
	}
	bSidearmOut = bToSidearm;
	::Swap(Magazine, OtherMagazine);
	::Swap(Reserve, OtherReserve);
	Apply();
	Multicast_Swap();
}

void UBFWeaponComponent::Multicast_Swap_Implementation()
{
	// a reload left half way is lost, and the trigger has to be pulled again
	SwapLeft = SwapSeconds;
	ReloadLeft = 0.f;
	bTrigger = false;
	bClicked = false;
	PulledAt = -1.0;
	Burst = 0;
	Heat = 0.f;
	NextShot = 0.0;
	OnSwapped.Broadcast();
	const ABFCharacter* Operator = GetOperator();
	const UBFSoundLibrary* Sounds = UBFSoundLibrary::Get();
	if (Operator && Sounds)
	{
		UBFSoundLibrary::PlayAt(this, UBFSoundLibrary::Pick(Sounds->Cloth), Operator->GetActorLocation(), 0.8f, 1.1f, Operator->IsLocalPlayer());
	}
}

void UBFWeaponComponent::Multicast_Reload_Implementation()
{
	ReloadLeft = ReloadSeconds;
	Burst = 0;
	OnReloadStarted.Broadcast();
	const ABFCharacter* Operator = GetOperator();
	const UBFGadgetLibrary* Library = UBFGadgetLibrary::Get();
	if (Operator && Library)
	{
		Operator->IsLocalPlayer() ? UBFGadgetLibrary::Play2D(this, Library->Reload, 0.6f)
			: UBFGadgetLibrary::PlayQuietAt(this, Library->Reload, Operator->GetActorLocation(), 0.9f);
	}
}

#undef LOCTEXT_NAMESPACE
