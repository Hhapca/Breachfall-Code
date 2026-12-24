// Gameplay tests: doors, light switches, glass, scatter, clock, stances, footsteps, settings, sounds.
// Actors are spawned in a small throw-away game world. Run with tools/test.ps1.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Audio/BFSoundLibrary.h"
#include "Camera/CameraTypes.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Game/BFGameUserSettings.h"
#include "GameFramework/Character.h"
#include "GameFramework/DamageType.h"
#include "Kismet/GameplayStatics.h"
#include "Player/BFCharacter.h"
#include "Player/BFCharacterMovement.h"
#include "World/BFBreakableGlass.h"
#include "World/BFDoor.h"
#include "World/BFLamp.h"
#include "World/BFLightSwitch.h"
#include "World/BFScatter.h"
#include "World/BFWallClock.h"

namespace BFTest
{
	/** A small game world that lives as long as the scope. */
	struct FScopedGameWorld
	{
		UWorld* World = nullptr;

		FScopedGameWorld()
		{
			World = UWorld::CreateWorld(EWorldType::Game, false, TEXT("BFTestWorld"));
			FWorldContext& Context = GEngine->CreateNewWorldContext(EWorldType::Game);
			Context.SetCurrentWorld(World);
			World->InitializeActorsForPlay(FURL());
		}

		~FScopedGameWorld()
		{
			GEngine->DestroyWorldContext(World);
			World->DestroyWorld(false);
		}

		template <typename T>
		T* Spawn(const FVector& Location = FVector::ZeroVector, const FRotator& Rotation = FRotator::ZeroRotator)
		{
			FActorSpawnParameters Params;
			Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			return World->SpawnActor<T>(T::StaticClass(), Location, Rotation, Params);
		}
	};

	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBFDoorSwingTest, "Breachfall.World.DoorSwingDirection", BFTest::Flags)
bool FBFDoorSwingTest::RunTest(const FString& Parameters)
{
	const FTransform Door(FRotator(0.f, 0.f, 0.f), FVector(100.f, 200.f, 0.f));
	TestEqual(TEXT("User on the +Y side: the leaf swings away to -Y"), ABFDoor::ComputeSwingDirection(Door, FVector(100.f, 300.f, 0.f)), -1);
	TestEqual(TEXT("User on the -Y side: the leaf swings away to +Y"), ABFDoor::ComputeSwingDirection(Door, FVector(100.f, 100.f, 0.f)), 1);

	// rotated door: local +Y now points to world -X
	const FTransform Turned(FRotator(0.f, 90.f, 0.f), FVector::ZeroVector);
	TestEqual(TEXT("Rotated door, user at world -X (local +Y)"), ABFDoor::ComputeSwingDirection(Turned, FVector(-100.f, 0.f, 0.f)), -1);
	TestEqual(TEXT("Rotated door, user at world +X (local -Y)"), ABFDoor::ComputeSwingDirection(Turned, FVector(100.f, 0.f, 0.f)), 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBFDoorInteractTest, "Breachfall.World.DoorOpensAwayFromUser", BFTest::Flags)
bool FBFDoorInteractTest::RunTest(const FString& Parameters)
{
	BFTest::FScopedGameWorld Scope;
	ABFDoor* Door = Scope.Spawn<ABFDoor>();
	ACharacter* User = Scope.Spawn<ACharacter>(FVector(40.f, 150.f, 100.f));
	if (!TestNotNull(TEXT("Door"), Door) || !TestNotNull(TEXT("User"), User))
	{
		return false;
	}
	TestFalse(TEXT("Starts closed"), Door->IsOpen());
	Door->Interact(User);
	TestEqual(TEXT("Opens away from the user"), Door->GetOpenState(), -1);
	Door->Interact(User);
	TestFalse(TEXT("Second use closes it"), Door->IsOpen());
	Door->Interact(nullptr);
	TestFalse(TEXT("No user, no change"), Door->IsOpen());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBFLightSwitchTest, "Breachfall.World.LightSwitchControlsLamps", BFTest::Flags)
bool FBFLightSwitchTest::RunTest(const FString& Parameters)
{
	BFTest::FScopedGameWorld Scope;
	ABFLamp* LampA = Scope.Spawn<ABFLamp>(FVector(0.f, 0.f, 280.f));
	ABFLamp* LampB = Scope.Spawn<ABFLamp>(FVector(300.f, 0.f, 280.f));
	ABFLightSwitch* Switch = Scope.Spawn<ABFLightSwitch>(FVector(0.f, 0.f, 130.f));
	if (!TestNotNull(TEXT("Lamp A"), LampA) || !TestNotNull(TEXT("Lamp B"), LampB) || !TestNotNull(TEXT("Switch"), Switch))
	{
		return false;
	}
	Switch->Lamps = { LampA, LampB };
	TestTrue(TEXT("Lamps start on"), LampA->IsLightOn() && LampB->IsLightOn());

	Switch->Interact(nullptr);
	TestFalse(TEXT("Switch is off"), Switch->IsOn());
	TestFalse(TEXT("Lamp A off"), LampA->IsLightOn());
	TestFalse(TEXT("Lamp B off"), LampB->IsLightOn());

	Switch->Interact(nullptr);
	TestTrue(TEXT("Both back on"), LampA->IsLightOn() && LampB->IsLightOn());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBFGlassTest, "Breachfall.World.GlassShattersOnDamage", BFTest::Flags)
bool FBFGlassTest::RunTest(const FString& Parameters)
{
	BFTest::FScopedGameWorld Scope;
	ABFBreakableGlass* Glass = Scope.Spawn<ABFBreakableGlass>(FVector(0.f, 0.f, 150.f));
	if (!TestNotNull(TEXT("Glass"), Glass))
	{
		return false;
	}
	TestFalse(TEXT("Starts whole"), Glass->IsBroken());
	TestTrue(TEXT("Whole pane blocks"), Glass->Pane->IsCollisionEnabled());

	const FHitResult Hit(Glass, Glass->Pane, Glass->GetActorLocation() + FVector(-0.3f, 10.f, 20.f), FVector(-1.f, 0.f, 0.f));
	UGameplayStatics::ApplyPointDamage(Glass, 40.f, FVector(1.f, 0.f, 0.f), Hit, nullptr, nullptr, UDamageType::StaticClass());

	TestTrue(TEXT("Broken after a hit"), Glass->IsBroken());
	TestEqual(TEXT("Every shard spawned"), Glass->GetShardCount(), Glass->ShardCount);
	TestFalse(TEXT("Pane hidden"), Glass->Pane->IsVisible());
	TestFalse(TEXT("Pane no longer blocks"), Glass->Pane->IsCollisionEnabled());

	UGameplayStatics::ApplyPointDamage(Glass, 40.f, FVector(1.f, 0.f, 0.f), Hit, nullptr, nullptr, UDamageType::StaticClass());
	TestEqual(TEXT("Breaking twice adds nothing"), Glass->GetShardCount(), Glass->ShardCount);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBFScatterTest, "Breachfall.World.ScatterRespectsExclusions", BFTest::Flags)
bool FBFScatterTest::RunTest(const FString& Parameters)
{
	UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	BFTest::FScopedGameWorld Scope;
	ABFScatter* Scatter = Scope.Spawn<ABFScatter>();
	if (!TestNotNull(TEXT("Cube mesh"), Cube) || !TestNotNull(TEXT("Scatter"), Scatter))
	{
		return false;
	}
	FBFRect Area;
	Area.Min = FVector2D(-500.0, -500.0);
	Area.Max = FVector2D(500.0, 500.0);
	FBFRect Hole;
	Hole.Min = FVector2D(-150.0, -150.0);
	Hole.Max = FVector2D(150.0, 150.0);
	Scatter->Meshes = { Cube, Cube };
	Scatter->Areas = { Area };
	Scatter->Exclusions = { Hole };
	Scatter->Count = 300;
	Scatter->Rebuild();
	TestEqual(TEXT("All instances placed"), Scatter->GetInstanceCount(), 300);

	int32 Inside = 0;
	int32 Outside = 0;
	for (const UHierarchicalInstancedStaticMeshComponent* Layer : Scatter->MeshLayers)
	{
		for (int32 Index = 0; Layer && Index < Layer->GetInstanceCount(); ++Index)
		{
			FTransform Instance;
			Layer->GetInstanceTransform(Index, Instance, false);
			const FVector2D Point(Instance.GetLocation().X, Instance.GetLocation().Y);
			Inside += Hole.Contains(Point) ? 1 : 0;
			Outside += Area.Contains(Point) ? 0 : 1;
		}
	}
	TestEqual(TEXT("Nothing inside the exclusion"), Inside, 0);
	TestEqual(TEXT("Nothing outside the area"), Outside, 0);

	const int32 Before = Scatter->GetInstanceCount();
	Scatter->Rebuild();
	TestEqual(TEXT("Rebuilding does not duplicate"), Scatter->GetInstanceCount(), Before);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBFClockTest, "Breachfall.World.WallClockAngles", BFTest::Flags)
bool FBFClockTest::RunTest(const FString& Parameters)
{
	const FVector Three = ABFWallClock::HandAnglesFor(FDateTime(2026, 1, 1, 3, 0, 0));
	TestEqual(TEXT("3:00 hour hand"), Three.X, 90.0, 0.001);
	TestEqual(TEXT("3:00 minute hand"), Three.Y, 0.0, 0.001);

	const FVector Evening = ABFWallClock::HandAnglesFor(FDateTime(2026, 1, 1, 18, 30, 15));
	TestEqual(TEXT("18:30:15 hour hand (12-hour dial)"), Evening.X, 195.125, 0.001);
	TestEqual(TEXT("18:30:15 minute hand"), Evening.Y, 181.5, 0.001);
	TestEqual(TEXT("18:30:15 second hand"), Evening.Z, 90.0, 0.001);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBFStanceTest, "Breachfall.Movement.Stances", BFTest::Flags)
bool FBFStanceTest::RunTest(const FString& Parameters)
{
	const ABFCharacter* Operator = GetDefault<ABFCharacter>();
	const UBFCharacterMovement* Move = Cast<UBFCharacterMovement>(Operator->GetCharacterMovement());
	if (!TestNotNull(TEXT("The operator uses the three-stance movement"), Move))
	{
		return false;
	}
	const float Standing = 92.f;
	TestTrue(TEXT("Prone capsule < crouch capsule < standing"), Move->ProneHalfHeight < Move->CrouchHalfHeight && Move->CrouchHalfHeight < Standing);
	TestTrue(TEXT("Eye heights ordered"), Operator->EyeHeightProne < Operator->EyeHeightCrouched && Operator->EyeHeightCrouched < Operator->EyeHeightStanding);

	const float ProneEye = Move->ProneHalfHeight + Operator->EyeHeightProne;
	const float CrouchEye = Move->CrouchHalfHeight + Operator->EyeHeightCrouched;
	TestTrue(TEXT("Prone eye 15-45 cm above the floor"), ProneEye >= 15.f && ProneEye <= 45.f);
	TestTrue(TEXT("Crouched eye 80-120 cm above the floor"), CrouchEye >= 80.f && CrouchEye <= 120.f);
	TestTrue(TEXT("Prone capsule fits under a 75 cm table"), Move->ProneHalfHeight * 2.f < 75.f);
	TestTrue(TEXT("Crawling is slower than crouching"), Operator->ProneSpeed < Operator->CrouchSpeed && Move->MaxProneSpeed <= Operator->CrouchSpeed);
	TestTrue(TEXT("Stamina lasts a few seconds of sprint"), Operator->SprintEndurance >= 4.f && Operator->SprintEndurance <= 15.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBFFootstepCadenceTest, "Breachfall.Movement.FootstepCadence", BFTest::Flags)
bool FBFFootstepCadenceTest::RunTest(const FString& Parameters)
{
	const ABFCharacter* Operator = GetDefault<ABFCharacter>();
	float Previous = 0.f;
	for (const float Speed : { Operator->ProneSpeed, Operator->SlowWalkSpeed, Operator->CrouchSpeed, Operator->WalkSpeed, Operator->SprintSpeed })
	{
		const float Stride = ABFCharacter::StrideLengthForSpeed(Speed);
		const float StepsPerSecond = Speed / Stride;
		TestTrue(*FString::Printf(TEXT("Cadence at %.0f cm/s is human (1.4-3.2 steps/s)"), Speed), StepsPerSecond >= 1.39f && StepsPerSecond <= 3.21f);
		TestTrue(*FString::Printf(TEXT("Stride grows with speed (%.0f cm/s)"), Speed), Stride > Previous);
		Previous = Stride;
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBFSettingsTest, "Breachfall.Settings.Defaults", BFTest::Flags)
bool FBFSettingsTest::RunTest(const FString& Parameters)
{
	const UBFGameUserSettings* Defaults = GetDefault<UBFGameUserSettings>();
	TestEqual(TEXT("Default preset is Realistica"), Defaults->GraphicsPreset, 1);
	TestEqual(TEXT("Default sensitivity"), Defaults->MouseSensitivity, 1.f);
	TestTrue(TEXT("Default FOV in the menu range"), Defaults->FieldOfView >= 70.f && Defaults->FieldOfView <= 100.f);
	TestFalse(TEXT("Crouch toggles by default"), Defaults->bHoldToCrouch);

	TSet<FString> Names;
	for (int32 Preset = 0; Preset < UBFGameUserSettings::NumGraphicsPresets; ++Preset)
	{
		Names.Add(UBFGameUserSettings::GetGraphicsPresetName(Preset).ToString());
	}
	TestEqual(TEXT("Four distinct preset names"), Names.Num(), 4);
	for (const int32 Height : { 1080, 1440, 2160 })
	{
		float Before = 101.f;
		for (int32 Preset = 0; Preset < UBFGameUserSettings::NumGraphicsPresets; ++Preset)
		{
			const float Scale = UBFGameUserSettings::GetDrawnScale(Preset, Height);
			TestTrue(*FString::Printf(TEXT("A lighter preset never draws more points (%d lines, preset %d: %.0f)"), Height, Preset, Scale), Scale <= Before && Scale >= 50.f);
			Before = Scale;
		}
	}
	UBFGameUserSettings* Old = NewObject<UBFGameUserSettings>();
	Old->GraphicsPreset = 3;
	Old->SetResolutionScaleValueEx(87.f);
	Old->KeepDrawnScale();
	float Share = 0.f, Value = 0.f, Least = 0.f, Most = 0.f;
	Old->GetResolutionScaleInformationEx(Share, Value, Least, Most);
	TestTrue(*FString::Printf(TEXT("Settings of an older version draw as much as their preset (%.0f)"), Value), Value <= 62.5f);
	TestNotNull(TEXT("The engine uses the Breachfall settings class"), UBFGameUserSettings::Get());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBFSoundLibraryTest, "Breachfall.Content.SoundLibrary", BFTest::Flags)
bool FBFSoundLibraryTest::RunTest(const FString& Parameters)
{
	const UBFSoundLibrary* Library = UBFSoundLibrary::Get();
	if (!TestNotNull(TEXT("Sound library loads from the project settings"), Library))
	{
		return false;
	}
	TestTrue(TEXT("Every project surface has sounds"), Library->Surfaces.Num() >= 10);
	for (const FBFSurfaceSounds& Surface : Library->Surfaces)
	{
		TestTrue(*FString::Printf(TEXT("%s has footsteps"), *Surface.Surface.ToString()), Surface.Footsteps.Num() > 0);
		TestTrue(*FString::Printf(TEXT("%s has impacts"), *Surface.Surface.ToString()), Surface.Impacts.Num() > 0);
	}
	const FBFSurfaceSounds* Wood = Library->FindSurfaceByName(TEXT("Wood"));
	TestTrue(TEXT("Wood found by name"), Wood && Wood->Surface == FName(TEXT("Wood")));
	TestTrue(TEXT("Door sounds"), Library->DoorOpen.Num() > 0 && Library->DoorClose.Num() > 0);
	TestTrue(TEXT("Glass sounds"), Library->GlassBreak.Num() > 0 && Library->GlassDebris.Num() > 0);
	TestTrue(TEXT("Switch sounds"), Library->SwitchOn.Num() > 0 && Library->SwitchOff.Num() > 0);
	TestTrue(TEXT("Body sounds"), Library->Cloth.Num() > 0 && Library->MeleeSwing.Num() > 0);
	TestNotNull(TEXT("Outdoor ambience"), Library->AmbienceOutdoor.Get());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBFLeanDirectionTest, "Breachfall.Movement.LeanTurnsTowardsTheKey", BFTest::Flags)
bool FBFLeanDirectionTest::RunTest(const FString& Parameters)
{
	BFTest::FScopedGameWorld Scope;
	ABFCharacter* Operator = Scope.Spawn<ABFCharacter>(FVector(0.f, 0.f, 500.f));
	if (!TestNotNull(TEXT("Operator"), Operator))
	{
		return false;
	}
	// looking north (+X), the right hand is east (+Y)
	auto Lean = [Operator](int32 Direction)
	{
		Operator->SetLeanInput(Direction);
		for (int32 Frame = 0; Frame < 90; ++Frame)
		{
			Operator->Tick(1.f / 60.f);
		}
		FMinimalViewInfo View;
		Operator->CalcCamera(1.f / 60.f, View);
		View.Location -= Operator->GetActorLocation();
		return View;
	};
	const FMinimalViewInfo Upright = Lean(0);
	const FMinimalViewInfo Right = Lean(1);
	const FMinimalViewInfo Left = Lean(-1);
	TestTrue(TEXT("E moves the eye to the right"), Right.Location.Y > Upright.Location.Y + 25.f);
	TestTrue(TEXT("Q moves the eye to the left"), Left.Location.Y < Upright.Location.Y - 25.f);
	// a negative roll of the view turns the picture to the right
	TestTrue(TEXT("E turns the picture to the right, like the body"), Right.Rotation.Roll < Upright.Rotation.Roll - 2.f);
	TestTrue(TEXT("Q turns the picture to the left, like the body"), Left.Rotation.Roll > Upright.Rotation.Roll + 2.f);
	TestTrue(TEXT("The horizon stays almost level"), FMath::Abs(Right.Rotation.Roll) < 8.f);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
