// Tests of the rifle: body-shot damage falloff over distance and headshots. Run with tools/test.ps1.

#include "Testing/BFTestMission.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Weapons/BFWeaponCatalog.h"

namespace BFWeaponTest
{
	/** Into the action: the attackers are on the map, the clock of the round runs. */
	inline void ToAction(const BFMissionTest::FScopedMission& Mission)
	{
		Mission.Mode->SetTimeLeft(0.05f);
		Mission.Run(0.6f);
	}

	/** Fires a horizontal body shot at the target's trunk from exactly Distance centimetres away. */
	inline bool ShootBodyAt(UBFWeaponComponent* Rifle, const ABFCharacter* Target, float Distance)
	{
		const float HalfHeight = Target->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
		const float Scale = HalfHeight / 92.f;
		const FVector Feet = Target->GetActorLocation() - FVector(0.f, 0.f, HalfHeight);
		const FVector Chest = Feet + FVector(0.f, 0.f, 120.f * Scale);
		return Rifle->Shoot(Chest - FVector::ForwardVector * Distance, FVector::ForwardVector);
	}

	/** Fires a horizontal headshot from exactly Distance centimetres away. */
	inline bool ShootHeadAt(UBFWeaponComponent* Rifle, const ABFCharacter* Target, float Distance)
	{
		const float HalfHeight = Target->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
		const float Scale = HalfHeight / 92.f;
		const FVector Feet = Target->GetActorLocation() - FVector(0.f, 0.f, HalfHeight);
		const FVector Head = Feet + FVector(0.f, 0.f, 170.f * Scale) + Target->GetActorForwardVector() * 5.f;
		return Rifle->Shoot(Head - FVector::ForwardVector * Distance, FVector::ForwardVector);
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBFWeaponFalloffTuningTest, "Breachfall.Weapon.FalloffTuning", BFMissionTest::Flags)
bool FBFWeaponFalloffTuningTest::RunTest(const FString& Parameters)
{
	const UBFWeaponComponent* Rifle = GetDefault<UBFWeaponComponent>();
	TestEqual(TEXT("Full damage up to 25 m"), Rifle->FalloffStart, 2500.f);
	TestEqual(TEXT("Lowest damage from 45 m"), Rifle->FalloffEnd, 4500.f);
	TestEqual(TEXT("60% kept at 45 m and beyond"), Rifle->MinDamageFactor, 0.6f);

	TestEqual(TEXT("Factor at 0 m"), Rifle->GetDamageFactor(0.f), 1.f, 0.001f);
	TestEqual(TEXT("Factor at 10 m"), Rifle->GetDamageFactor(1000.f), 1.f, 0.001f);
	TestEqual(TEXT("Factor at 25 m"), Rifle->GetDamageFactor(2500.f), 1.f, 0.001f);
	TestEqual(TEXT("Factor halfway at 35 m"), Rifle->GetDamageFactor(3500.f), 0.8f, 0.001f);
	TestEqual(TEXT("Factor at 45 m"), Rifle->GetDamageFactor(4500.f), 0.6f, 0.001f);
	TestEqual(TEXT("Factor beyond 45 m (60 m)"), Rifle->GetDamageFactor(6000.f), 0.6f, 0.001f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBFWeaponFalloffShotTest, "Breachfall.Weapon.DamageFallsOffWithDistance", BFMissionTest::Flags)
bool FBFWeaponFalloffShotTest::RunTest(const FString& Parameters)
{
	BFMissionTest::FScopedMission Mission;
	BFWeaponTest::ToAction(Mission);
	const TArray<ABFCharacter*> Attackers = Mission.Operators(EBFSide::Attack);
	const TArray<ABFCharacter*> Defenders = Mission.Operators(EBFSide::Defense);
	if (!TestTrue(TEXT("Attackers and two defenders"), Attackers.Num() > 0 && Defenders.Num() >= 2))
	{
		return false;
	}

	UBFWeaponComponent* Rifle = Attackers[0]->Weapon;
	BFMissionTest::PlayerRifle(Rifle);
	const float Full = Rifle->Damage;

	// Move both defenders to clear lanes well inside the default 40 m floor.
	ABFCharacter* First = Defenders[0];
	ABFCharacter* Second = Defenders[1];
	First->SetActorLocation(FVector(0.f, 1200.f, First->GetActorLocation().Z), false, nullptr, ETeleportType::TeleportPhysics);
	Second->SetActorLocation(FVector(0.f, 1600.f, Second->GetActorLocation().Z), false, nullptr, ETeleportType::TeleportPhysics);

	auto CheckBodyShot = [&](ABFCharacter* Target, float Distance, float Expected, const TCHAR* Label)
	{
		const float Before = Target->GetHealth();
		TestTrue(Label, BFWeaponTest::ShootBodyAt(Rifle, Target, Distance));
		TestEqual(Label, Before - Target->GetHealth(), Expected, 0.05f);
	};

	// First defender: 10 m (100%) and 25 m (100%) -> 72 total (stays up even for light build).
	CheckBodyShot(First, 1000.f, Full, TEXT("10 m body shot deals full damage"));
	CheckBodyShot(First, 2500.f, Full, TEXT("25 m body shot still deals full damage"));

	// Second defender: 35 m (80%), 45 m (60%), 60 m (60%) -> 72 total (stays up even for light build).
	CheckBodyShot(Second, 3500.f, Full * 0.8f, TEXT("35 m body shot deals 80% damage"));
	CheckBodyShot(Second, 4500.f, Full * 0.6f, TEXT("45 m body shot deals 60% damage"));
	CheckBodyShot(Second, 6000.f, Full * 0.6f, TEXT("60 m body shot stays at 60% damage"));

	// Headshot at 50 m is still unaffected by falloff and takes the target out at once.
	TestFalse(TEXT("First defender is still standing"), First->IsDown());
	TestTrue(TEXT("50 m headshot hits"), BFWeaponTest::ShootHeadAt(Rifle, First, 5000.f));
	TestTrue(TEXT("50 m headshot takes the target out immediately"), First->IsOut());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBFWeaponSideRecoilTest, "Breachfall.Weapon.SideRecoilPatternResets", BFMissionTest::Flags)
bool FBFWeaponSideRecoilTest::RunTest(const FString& Parameters)
{
	const UBFWeaponComponent* Defaults = GetDefault<UBFWeaponComponent>();
	TestEqual(TEXT("No side recoil before the first shot"), Defaults->GetSideRecoil(0), 0.f);

	// The full 30-shot burst is deterministic across repetitions and preserves the old average strength.
	TArray<float> FirstPass;
	FirstPass.Reserve(Defaults->MagazineSize);
	float SumAbs = 0.f;
	float SumSigned = 0.f;
	for (int32 Shot = 1; Shot <= Defaults->MagazineSize; ++Shot)
	{
		const float Side = Defaults->GetSideRecoil(Shot);
		FirstPass.Add(Side);
		SumAbs += FMath::Abs(Side);
		SumSigned += Side;
	}
	bool bSameSequence = true;
	for (int32 Shot = 1; Shot <= Defaults->MagazineSize; ++Shot)
	{
		bSameSequence &= FMath::IsNearlyEqual(Defaults->GetSideRecoil(Shot), FirstPass[Shot - 1], KINDA_SMALL_NUMBER);
	}
	TestTrue(TEXT("Side recoil sequence is identical every burst"), bSameSequence);
	TestTrue(TEXT("Side recoil varies from shot to shot"), !FMath::IsNearlyEqual(FirstPass[0], FirstPass[1], 0.001f));

	const float AvgAbs = SumAbs / Defaults->MagazineSize;
	const float AvgSigned = SumSigned / Defaults->MagazineSize;
	TestEqual(TEXT("Average side recoil strength matches the old formula"), AvgAbs, Defaults->RecoilSide * 0.557f, Defaults->RecoilSide * 0.02f);
	TestEqual(TEXT("Average signed side drift matches the old formula"), AvgSigned, Defaults->RecoilSide * 0.071f, Defaults->RecoilSide * 0.02f);

	// The burst counter grows while firing and restarts whenever firing stops.
	BFMissionTest::FScopedMission Mission;
	BFWeaponTest::ToAction(Mission);
	const TArray<ABFCharacter*> Attackers = Mission.Operators(EBFSide::Attack);
	if (!TestTrue(TEXT("At least one attacker"), Attackers.Num() > 0))
	{
		return false;
	}
	UBFWeaponComponent* Rifle = Attackers[0]->Weapon;
	// Keep the frozen bot controller from releasing the trigger on every tick while the test holds it.
	if (AController* Bot = Attackers[0]->GetController())
	{
		Bot->SetActorTickEnabled(false);
	}
	BFMissionTest::PlayerRifle(Rifle);
	TestEqual(TEXT("Burst starts at zero"), Rifle->GetBurst(), 0);

	Rifle->SetTrigger(true);
	Mission.Run(0.35f);
	const int32 ShotsFired = Rifle->GetBurst();
	TestTrue(FString::Printf(TEXT("Burst advances while firing (%d)"), ShotsFired), ShotsFired >= 2);
	Rifle->SetTrigger(false);
	TestEqual(TEXT("Releasing the trigger restarts the burst"), Rifle->GetBurst(), 0);

	Rifle->SetTrigger(true);
	Mission.Run(0.35f);
	TestTrue(TEXT("Burst advances again on the next trigger pull"), Rifle->GetBurst() >= 2);
	Rifle->Disarm();
	TestEqual(TEXT("Disarming restarts the burst"), Rifle->GetBurst(), 0);

	Rifle->Arm();
	Rifle->SetTrigger(true);
	Mission.Run(0.35f);
	TestTrue(TEXT("Burst advances after re-arming"), Rifle->GetBurst() >= 2);
	Rifle->Holster(true);
	TestEqual(TEXT("Holstering restarts the burst"), Rifle->GetBurst(), 0);

	Rifle->Holster(false);
	Rifle->SetTrigger(true);
	Mission.Run(0.35f);
	TestTrue(TEXT("Burst advances after unholstering"), Rifle->GetBurst() >= 2);
	Rifle->Reload();
	TestEqual(TEXT("Reloading restarts the burst"), Rifle->GetBurst(), 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBFWeaponSwapTest, "Breachfall.Weapon.EachOperatorCarriesTheirWeapons", BFMissionTest::Flags)
bool FBFWeaponSwapTest::RunTest(const FString& Parameters)
{
	BFMissionTest::FScopedMission Mission;
	BFWeaponTest::ToAction(Mission);
	for (TActorIterator<ABFCharacter> It(Mission.World); It; ++It)
	{
		const ABFPlayerState* State = It->GetPlayerState<ABFPlayerState>();
		const FName Mine = State ? State->GetPrimary() : NAME_None;
		TestEqual(TEXT("The weapon chosen is in the hands"), It->Weapon->GetWeaponName().ToString(), Mine.ToString());
		TestTrue(TEXT("And it is one of the operator's"), BFWeaponCatalog::Primaries(It->GetCallsign()).ContainsByPredicate([Mine](const FBFWeaponData& One) { return One.Name == Mine; }));
	}
	TestEqual(TEXT("A recruit has a main weapon"), BFWeaponCatalog::Primaries(TEXT("RECLUTA 2"))[0].Name, FName(TEXT("ZEFIRO")));
	TestFalse(TEXT("And a pistol"), BFWeaponCatalog::Pistol(TEXT("RECLUTA 2")).IsNone());

	const TArray<ABFCharacter*> Attackers = Mission.Operators(EBFSide::Attack);
	if (!TestTrue(TEXT("An attacker"), Attackers.Num() > 0))
	{
		return false;
	}
	Attackers[0]->GetController()->SetActorTickEnabled(false);
	UBFWeaponComponent* Weapon = Attackers[0]->Weapon;
	BFMissionTest::PlayerRifle(Weapon);
	Weapon->SetTrigger(true);
	Mission.Run(0.35f);
	Weapon->SetTrigger(false);
	const int32 Left = Weapon->GetMagazine();
	TestTrue(TEXT("Some rounds are gone"), Left < 30);

	Weapon->Reload();
	Weapon->Swap(true);
	TestTrue(TEXT("The pistol comes out"), Weapon->IsSidearmOut() && Weapon->IsSwapping());
	TestFalse(TEXT("The reload is lost"), Weapon->IsReloading());
	TestEqual(TEXT("The pistol's own rounds"), Weapon->GetMagazine(), 17);
	Weapon->SetTrigger(true);
	Mission.Run(0.2f);
	TestEqual(TEXT("No shot while the weapon changes"), Weapon->GetMagazine(), 17);
	Weapon->SetTrigger(false);
	Mission.Run(0.6f);
	Weapon->SetTrigger(true);
	Mission.Run(1.f);
	TestEqual(TEXT("One shot for one pull"), Weapon->GetMagazine(), 16);
	Weapon->SetTrigger(false);
	Weapon->Swap(false);
	Mission.Run(0.6f);
	TestFalse(TEXT("The main weapon again"), Weapon->IsSidearmOut());
	TestEqual(TEXT("With the rounds it had"), Weapon->GetMagazine(), Left);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBFWeaponPelletTest, "Breachfall.Weapon.PelletsHurtAsOneShot", BFMissionTest::Flags)
bool FBFWeaponPelletTest::RunTest(const FString& Parameters)
{
	BFMissionTest::FScopedMission Mission;
	BFWeaponTest::ToAction(Mission);
	const TArray<ABFCharacter*> Attackers = Mission.Operators(EBFSide::Attack);
	const TArray<ABFCharacter*> Defenders = Mission.Operators(EBFSide::Defense);
	if (!TestTrue(TEXT("Both sides"), Attackers.Num() > 0 && Defenders.Num() > 0))
	{
		return false;
	}
	UBFWeaponComponent* Weapon = Attackers[0]->Weapon;
	Weapon->Give(TEXT("TUONO"), TEXT("MACIGNO"));
	Weapon->SetDamageScale(1.f);
	TestEqual(TEXT("Nine pellets"), Weapon->Pellets, 9);
	TestFalse(TEXT("Not automatic"), Weapon->bAutomatic);

	ABFCharacter* Target = Defenders[0];
	const float HalfHeight = Target->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	const FVector Chest = Target->GetActorLocation() + FVector(0.f, 0.f, (120.f / 92.f - 1.f) * HalfHeight);
	TestTrue(TEXT("A metre and a half away it hits"), Weapon->ShootAll(Chest - FVector::ForwardVector * 150.f, FVector::ForwardVector, 0.f));
	TestTrue(TEXT("All the pellets together put a heavy one on the floor"), Target->IsDowned());
	TestFalse(TEXT("But the last pellets do not finish them there"), Target->IsOut());
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
