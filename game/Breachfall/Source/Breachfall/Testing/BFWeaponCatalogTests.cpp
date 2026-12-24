// Tests of the weapon catalogue loaded from Content/Data/armi.json. Run with tools/test.ps1.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Game/BFOperators.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Weapons/BFWeaponCatalog.h"

namespace BFWeaponCatalogTest
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter;

	void CheckZefiroFallback(FAutomationTestBase& Test, const TArray<FBFWeaponData>& Weapons, const TCHAR* Label)
	{
		if (!Test.TestEqual(FString::Printf(TEXT("%s: falls back to one weapon"), Label), Weapons.Num(), 1))
		{
			return;
		}
		const FBFWeaponData& Only = Weapons[0];
		const FBFWeaponData Expected = BFWeaponCatalog::DefaultZefiro();
		Test.TestEqual(FString::Printf(TEXT("%s: fallback is ZEFIRO"), Label), Only.Name, Expected.Name);
		Test.TestEqual(FString::Printf(TEXT("%s: RPM"), Label), Only.RoundsPerMinute, Expected.RoundsPerMinute);
		Test.TestEqual(FString::Printf(TEXT("%s: damage"), Label), Only.Damage, Expected.Damage);
		Test.TestEqual(FString::Printf(TEXT("%s: magazine"), Label), Only.MagazineSize, Expected.MagazineSize);
		Test.TestEqual(FString::Printf(TEXT("%s: reserve"), Label), Only.ReserveSize, Expected.ReserveSize);
		Test.TestEqual(FString::Printf(TEXT("%s: reload"), Label), Only.ReloadSeconds, Expected.ReloadSeconds);
		Test.TestEqual(FString::Printf(TEXT("%s: falloff start"), Label), Only.FalloffStartM, Expected.FalloffStartM);
		Test.TestEqual(FString::Printf(TEXT("%s: falloff end"), Label), Only.FalloffEndM, Expected.FalloffEndM);
		Test.TestEqual(FString::Printf(TEXT("%s: min damage percent"), Label), Only.MinDamagePercent, Expected.MinDamagePercent);
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBFWeaponCatalogCountTest, "Breachfall.Weapons.CatalogHasEighteenWeapons", BFWeaponCatalogTest::Flags)
bool FBFWeaponCatalogCountTest::RunTest(const FString& Parameters)
{
	TestFalse(TEXT("Real armi.json loaded without fallback"), BFWeaponCatalog::UsedFallback());
	const TArray<FBFWeaponData>& All = BFWeaponCatalog::All();
	TestEqual(TEXT("Eighteen weapons in catalog"), All.Num(), 18);

	const FBFWeaponData* Zefiro = BFWeaponCatalog::Find(TEXT("ZEFIRO"));
	if (!TestNotNull(TEXT("Find ZEFIRO"), Zefiro))
	{
		return false;
	}
	TestEqual(TEXT("Case-insensitive lookup"), BFWeaponCatalog::Find(TEXT("zefiro")), Zefiro);
	TestEqual(TEXT("ZEFIRO RPM"), Zefiro->RoundsPerMinute, 690.f);
	TestEqual(TEXT("ZEFIRO damage"), Zefiro->Damage, 36.f);
	TestEqual(TEXT("ZEFIRO magazine"), Zefiro->MagazineSize, 30);
	TestEqual(TEXT("ZEFIRO reserve"), Zefiro->ReserveSize, 120);
	TestEqual(TEXT("ZEFIRO reload"), Zefiro->ReloadSeconds, 2.2f);
	TestEqual(TEXT("ZEFIRO falloff start (cm)"), Zefiro->GetFalloffStartCm(), 2500.f);
	TestEqual(TEXT("ZEFIRO falloff end (cm)"), Zefiro->GetFalloffEndCm(), 4500.f);
	TestEqual(TEXT("ZEFIRO min damage factor"), Zefiro->GetMinDamageFactor(), 0.6f);
	TestNull(TEXT("Unknown weapon returns null"), BFWeaponCatalog::Find(TEXT("NON_ESISTE")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBFWeaponCatalogOperatorsTest, "Breachfall.Weapons.CatalogGivesThreePrimariesAndOnePistol", BFWeaponCatalogTest::Flags)
bool FBFWeaponCatalogOperatorsTest::RunTest(const FString& Parameters)
{
	const TArray<FName> Specialists = BFOperators::Specialists(EBFSide::None);
	TestEqual(TEXT("Five specialist operators"), Specialists.Num(), 5);

	for (const FName Callsign : Specialists)
	{
		const TArray<FBFWeaponData> Loadout = BFWeaponCatalog::ForOperator(Callsign);
		int32 Primaries = 0;
		int32 Pistols = 0;
		for (const FBFWeaponData& Weapon : Loadout)
		{
			Weapon.IsPistol() ? ++Pistols : ++Primaries;
		}
		TestEqual(FString::Printf(TEXT("%s has 4 weapons"), *Callsign.ToString()), Loadout.Num(), 4);
		TestEqual(FString::Printf(TEXT("%s has 3 primaries"), *Callsign.ToString()), Primaries, 3);
		TestEqual(FString::Printf(TEXT("%s has 1 pistol"), *Callsign.ToString()), Pistols, 1);
	}
	TestEqual(TEXT("Unknown operator has no weapons"), BFWeaponCatalog::ForOperator(TEXT("NESSUNO")).Num(), 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBFWeaponCatalogFallbackTest, "Breachfall.Weapons.CatalogHandlesMissingAndBrokenFiles", BFWeaponCatalogTest::Flags)
bool FBFWeaponCatalogFallbackTest::RunTest(const FString& Parameters)
{
	AddExpectedMessage(TEXT("Weapon catalog:"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 3);

	const FString TempDir = FPaths::ProjectSavedDir() / TEXT("Temp/BFWeaponCatalogTest");
	IFileManager::Get().MakeDirectory(*TempDir, true);

	TArray<FBFWeaponData> Weapons;

	// 1. Missing file.
	const FString MissingPath = TempDir / TEXT("nonexistent_armi.json");
	IFileManager::Get().Delete(*MissingPath, false, true, true);
	TestFalse(TEXT("Missing file reports failure"), BFWeaponCatalog::LoadFromFile(MissingPath, Weapons));
	BFWeaponCatalogTest::CheckZefiroFallback(*this, Weapons, TEXT("Missing file"));

	// 2. Broken JSON file.
	const FString BrokenPath = TempDir / TEXT("broken_armi.json");
	FFileHelper::SaveStringToFile(TEXT("{ \"armi\": [ not valid json "), *BrokenPath, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
	TestFalse(TEXT("Broken JSON reports failure"), BFWeaponCatalog::LoadFromFile(BrokenPath, Weapons));
	BFWeaponCatalogTest::CheckZefiroFallback(*this, Weapons, TEXT("Broken JSON"));

	// 3. Valid JSON without the 'armi' array.
	const FString EmptyPath = TempDir / TEXT("empty_armi.json");
	FFileHelper::SaveStringToFile(TEXT("{ \"altro\": 123 }"), *EmptyPath, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
	TestFalse(TEXT("Missing 'armi' array reports failure"), BFWeaponCatalog::LoadFromFile(EmptyPath, Weapons));
	BFWeaponCatalogTest::CheckZefiroFallback(*this, Weapons, TEXT("Missing 'armi'"));

	IFileManager::Get().DeleteDirectory(*TempDir, false, true);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
