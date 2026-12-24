#pragma once

// Shared by the mission tests: a throw-away world with the real game mode and bots on both sides, no models.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Breachfall.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/DamageEvents.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Game/BFGameMode.h"
#include "Game/BFMatchState.h"
#include "Game/BFPlayerState.h"
#include "Gadgets/BFDrone.h"
#include "Gadgets/BFDroneKit.h"
#include "Gadgets/BFSecurityCamera.h"
#include "Gadgets/BFVision.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerStart.h"
#include "GameFramework/WorldSettings.h"
#include "HAL/IConsoleManager.h"
#include "Player/BFCharacter.h"
#include "Weapons/BFWeaponComponent.h"
#include "World/BFBomb.h"
#include "World/BFBreakableGlass.h"
#include "World/BFDoor.h"
#include "World/BFMapInfo.h"
#include "World/BFRopeWall.h"
#include "World/BFRoute.h"
#include "World/BFWall.h"

namespace BFMissionTest
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter;

	/** The player's ZEFIRO, whole and full, in the hands of a bot (they choose their weapon at random, and shoot softer). */
	inline void PlayerRifle(UBFWeaponComponent* Weapon)
	{
		Weapon->Give(TEXT("ZEFIRO"), TEXT("SCINTILLA"));
		Weapon->SetDamageScale(1.f);
		Weapon->HeadDamage = GetDefault<UBFWeaponComponent>()->HeadDamage;
		Weapon->Arm();
	}

	/** The actors of a map that matter to the rules, copied into another world: walls, furniture, doors, windows, starts,
	 *  routes, cameras. Nothing of the original is touched, and no lights or sky are needed. */
	inline void CopyMap(UWorld* To, const TCHAR* Map)
	{
		UPackage* Package = LoadPackage(nullptr, Map, LOAD_None);
		const UWorld* From = Package ? UWorld::FindWorldInPackage(Package) : nullptr;
		if (!From || !From->PersistentLevel)
		{
			return;
		}
		for (AActor* Actor : From->PersistentLevel->Actors)
		{
			if (Actor && (Actor->IsA<AStaticMeshActor>() || Actor->IsA<APlayerStart>() || Actor->IsA<ABFRoute>() || Actor->IsA<ABFSecurityCamera>()
				|| Actor->IsA<ABFDoor>() || Actor->IsA<ABFBreakableGlass>() || Actor->IsA<ABFWall>() || Actor->IsA<ABFBomb>() || Actor->IsA<ABFRopeWall>()
				|| Actor->IsA<ABFMapInfo>()))
			{
				FActorSpawnParameters Params;
				Params.Template = Actor;
				Params.Name = Actor->GetFName();
				Params.NameMode = FActorSpawnParameters::ESpawnActorNameMode::Requested;
				Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
				To->SpawnActor(Actor->GetClass(), nullptr, nullptr, Params); // where the original is
			}
		}
	}

	/** A mission on a bare floor, 40 m wide: attackers far to the south, defenders to the north. Or in the copy of a map. */
	struct FScopedMission
	{
		UGameInstance* Instance = nullptr;
		UWorld* World = nullptr;
		ABFGameMode* Mode = nullptr;
		ABFMatchState* Match = nullptr;
		IConsoleVariable* Bodies = nullptr;

		explicit FScopedMission(bool bFreeze = true, const TCHAR* Map = nullptr, const TCHAR* Options = nullptr)
		{
			Bodies = IConsoleManager::Get().FindConsoleVariable(TEXT("bf.Bodies"));
			Bodies->Set(false);
			Instance = NewObject<UGameInstance>(GEngine);
			Instance->AddToRoot();
			Instance->InitializeStandalone(TEXT("BFTestMission"));
			World = Instance->GetWorld();
			World->GetWorldSettings()->DefaultGameMode = ABFGameMode::StaticClass();
			FURL URL;
			URL.AddOption(TEXT("Side=Defense")); // nobody joins: every operator is a bot
			if (Options)
			{
				URL.AddOption(Options);
			}
			if (!Options || !FCString::Strstr(Options, TEXT("Team=")))
			{
				URL.AddOption(TEXT("Team=2")); // two against two, unless the test asks for more
			}
			World->SetGameMode(URL);
			World->InitializeActorsForPlay(URL);
			Mode = World->GetAuthGameMode<ABFGameMode>();
			Match = World->GetGameState<ABFMatchState>();

			if (Map)
			{
				CopyMap(World, Map);
			}
			else
			{
				Box(FVector(0.f, 0.f, -50.f), FVector(4000.f, 4000.f, 100.f));
				Start(TEXT("Attack"), FVector(-1500.f, -100.f, 95.f));
				Start(TEXT("Attack"), FVector(-1500.f, 100.f, 95.f));
				Start(TEXT("Drone"), FVector(-1000.f, -100.f, 15.f));
				Start(TEXT("Drone"), FVector(-1000.f, 100.f, 15.f));
				Start(TEXT("Defense"), FVector(1000.f, -200.f, 95.f));
				Start(TEXT("Defense"), FVector(1000.f, 200.f, 95.f));
			}
			if (Mode)
			{
				Mode->bFreezeBots = bFreeze;
			}
			World->BeginPlay();
		}

		~FScopedMission()
		{
			Instance->Shutdown();
			GEngine->DestroyWorldContext(World);
			World->DestroyWorld(false);
			Instance->RemoveFromRoot();
			Bodies->Set(true);
		}

		void Start(FName Tag, const FVector& Location) const
		{
			World->SpawnActor<APlayerStart>(Location, FRotator::ZeroRotator)->PlayerStartTag = Tag;
		}

		AStaticMeshActor* Box(const FVector& Centre, const FVector& Size) const
		{
			AStaticMeshActor* Actor = World->SpawnActorDeferred<AStaticMeshActor>(AStaticMeshActor::StaticClass(), FTransform(FRotator::ZeroRotator, Centre, Size / 100.f));
			Actor->GetStaticMeshComponent()->SetMobility(EComponentMobility::Movable); // a static one cannot get its mesh once the game is on
			Actor->GetStaticMeshComponent()->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
			Actor->FinishSpawning(FTransform(FRotator::ZeroRotator, Centre, Size / 100.f));
			return Actor;
		}

		/** Lets the world go on; Each runs before every step. */
		void Run(float Seconds, TFunctionRef<void()> Each = [] {}, float Step = 0.05f) const
		{
			const double End = World->GetTimeSeconds() + Seconds;
			while (World->GetTimeSeconds() < End - 0.001)
			{
				Each();
				World->Tick(LEVELTICK_All, Step);
				++GFrameCounter; // the engine ticks each object once per frame
			}
		}

		TArray<ABFCharacter*> Operators(EBFSide Side) const
		{
			TArray<ABFCharacter*> Found;
			for (TActorIterator<ABFCharacter> It(World); It; ++It)
			{
				if (It->GetSide() == Side)
				{
					Found.Add(*It);
				}
			}
			return Found;
		}

		TArray<ABFDrone*> Drones() const
		{
			TArray<ABFDrone*> Found;
			for (TActorIterator<ABFDrone> It(World); It; ++It)
			{
				Found.Add(*It);
			}
			return Found;
		}
	};
}

#endif // WITH_DEV_AUTOMATION_TESTS
