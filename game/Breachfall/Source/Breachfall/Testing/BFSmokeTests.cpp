// Automated tests for Breachfall. Run them with tools/test.ps1 (headless editor, no window).

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Components/CapsuleComponent.h"
#include "Game/BFGameMode.h"
#include "Input/BFInputConfig.h"
#include "InputAction.h"
#include "InputMappingContext.h"
#include "Misc/PackageName.h"
#include "UObject/Package.h"
#include "Player/BFCharacter.h"
#include "Player/BFPlayerController.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBFSmokeGameModeTest, "Breachfall.Smoke.GameModeDefaults",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)
bool FBFSmokeGameModeTest::RunTest(const FString& Parameters)
{
	const ABFGameMode* GameMode = GetDefault<ABFGameMode>();
	TestNotNull(TEXT("Game mode CDO"), GameMode);
	TestTrue(TEXT("Default pawn is the Breachfall operator"),
		GameMode->DefaultPawnClass && GameMode->DefaultPawnClass->IsChildOf(ABFCharacter::StaticClass()));
	TestTrue(TEXT("Player controller is the Breachfall controller"),
		GameMode->PlayerControllerClass && GameMode->PlayerControllerClass->IsChildOf(ABFPlayerController::StaticClass()));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBFSmokeInputTest, "Breachfall.Smoke.InputMapping",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)
bool FBFSmokeInputTest::RunTest(const FString& Parameters)
{
	UBFInputConfig* Config = UBFInputConfig::Create(GetTransientPackage());
	if (!TestNotNull(TEXT("Input config"), Config) || !TestNotNull(TEXT("Mapping context"), Config->Context.Get()))
	{
		return false;
	}

	const TArray<FEnhancedActionKeyMapping>& Mappings = Config->Context->GetMappings();
	TestEqual(TEXT("Number of default key mappings"), Mappings.Num(), 29);
	TestEqual(TEXT("Number of key mappings on a drone or a camera"), Config->DeviceContext->GetMappings().Num(), 18);

	auto HasKey = [&Mappings](const UInputAction* Action, const FKey& Key)
	{
		return Mappings.ContainsByPredicate([Action, &Key](const FEnhancedActionKeyMapping& M) { return M.Action == Action && M.Key == Key; });
	};
	TestTrue(TEXT("W moves"), HasKey(Config->Move, EKeys::W));
	TestTrue(TEXT("Mouse looks"), HasKey(Config->Look, EKeys::Mouse2D));
	TestTrue(TEXT("Q leans left"), HasKey(Config->LeanLeft, EKeys::Q));
	TestTrue(TEXT("E leans right"), HasKey(Config->LeanRight, EKeys::E));
	TestTrue(TEXT("Shift sprints"), HasKey(Config->Sprint, EKeys::LeftShift));
	TestTrue(TEXT("C crouches"), HasKey(Config->Crouch, EKeys::C));
	TestTrue(TEXT("Right mouse aims"), HasKey(Config->Aim, EKeys::RightMouseButton));
	TestTrue(TEXT("Z goes prone"), HasKey(Config->Prone, EKeys::Z));
	TestTrue(TEXT("F interacts"), HasKey(Config->Interact, EKeys::F));
	TestTrue(TEXT("V is melee"), HasKey(Config->Melee, EKeys::V));
	TestTrue(TEXT("Left mouse fires"), HasKey(Config->Fire, EKeys::LeftMouseButton));
	TestTrue(TEXT("R reloads"), HasKey(Config->Reload, EKeys::R));
	TestTrue(TEXT("5 opens drones and cameras"), HasKey(Config->Devices, EKeys::Five));
	TestTrue(TEXT("6 throws a drone"), HasKey(Config->ThrowDrone, EKeys::Six));
	TestTrue(TEXT("Esc pauses"), HasKey(Config->Pause, EKeys::Escape));
	TestTrue(TEXT("P pauses"), HasKey(Config->Pause, EKeys::P));
	TestTrue(TEXT("Pause also works while paused"), Config->Pause->bTriggerWhenPaused);
	TestEqual(TEXT("Move is a 2D axis"), Config->Move->ValueType, EInputActionValueType::Axis2D);

	// the same hand on a drone: space jumps, shift accelerates, 5 goes back
	const TArray<FEnhancedActionKeyMapping>& Device = Config->DeviceContext->GetMappings();
	auto DeviceHasKey = [&Device](const UInputAction* Action, const FKey& Key)
	{
		return Device.ContainsByPredicate([Action, &Key](const FEnhancedActionKeyMapping& M) { return M.Action == Action && M.Key == Key; });
	};
	TestTrue(TEXT("W drives the drone"), DeviceHasKey(Config->DeviceMove, EKeys::W));
	TestTrue(TEXT("The drone jumps with the space bar"), DeviceHasKey(Config->DeviceJump, EKeys::SpaceBar));
	TestTrue(TEXT("The drone accelerates with Shift"), DeviceHasKey(Config->DeviceBoost, EKeys::LeftShift));
	TestTrue(TEXT("Left mouse identifies"), DeviceHasKey(Config->DeviceScan, EKeys::LeftMouseButton));
	TestTrue(TEXT("Q is the previous camera"), DeviceHasKey(Config->DevicePrevious, EKeys::Q));
	TestTrue(TEXT("E is the next camera"), DeviceHasKey(Config->DeviceNext, EKeys::E));
	TestTrue(TEXT("5 goes back to the operator"), DeviceHasKey(Config->DeviceClose, EKeys::Five));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBFMovementTuningTest, "Breachfall.Movement.Tuning",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)
bool FBFMovementTuningTest::RunTest(const FString& Parameters)
{
	const ABFCharacter* Operator = GetDefault<ABFCharacter>();
	TestTrue(TEXT("Sprint is faster than walk"), Operator->SprintSpeed > Operator->WalkSpeed);
	TestTrue(TEXT("Walk is faster than crouch"), Operator->WalkSpeed > Operator->CrouchSpeed);
	TestTrue(TEXT("Walk is faster than slow walk"), Operator->WalkSpeed > Operator->SlowWalkSpeed);
	TestTrue(TEXT("Aiming narrows the field of view"), Operator->AimFOV < Operator->HipFOV);

	const float HalfHeight = Operator->GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight();
	const float EyeAboveGround = HalfHeight + Operator->EyeHeightStanding;
	TestTrue(TEXT("Standing eye height is human (150-175 cm)"), EyeAboveGround >= 150.f && EyeAboveGround <= 175.f);
	TestTrue(TEXT("Realistic walking speed (2.5-4 m/s)"), Operator->WalkSpeed >= 250.f && Operator->WalkSpeed <= 400.f);
	TestTrue(TEXT("Realistic sprint speed (4.5-7 m/s)"), Operator->SprintSpeed >= 450.f && Operator->SprintSpeed <= 700.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBFContentTest, "Breachfall.Content.TestRange",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)
bool FBFContentTest::RunTest(const FString& Parameters)
{
	TestTrue(TEXT("Map /Game/Maps/L_TestRange exists"), FPackageName::DoesPackageExist(TEXT("/Game/Maps/L_TestRange")));
	TestTrue(TEXT("Master surface material exists"), FPackageName::DoesPackageExist(TEXT("/Game/Materials/M_BF_Surface")));
	TestTrue(TEXT("Painted material exists"), FPackageName::DoesPackageExist(TEXT("/Game/Materials/M_BF_Paint")));
	TestTrue(TEXT("Glass material exists"), FPackageName::DoesPackageExist(TEXT("/Game/Materials/M_BF_Glass")));
	TestTrue(TEXT("Emissive material exists"), FPackageName::DoesPackageExist(TEXT("/Game/Materials/M_BF_Emissive")));
	TestTrue(TEXT("Sound library exists"), FPackageName::DoesPackageExist(TEXT("/Game/Audio/DA_SoundLibrary")));
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
