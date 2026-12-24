// Lobby and interface tests: flat style, main menu and settings panel build, menu game mode,
// lobby operators and the lobby content. Run with tools/test.ps1.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Components/SkeletalMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Framework/Application/SlateApplication.h"
#include "Game/BFGameUserSettings.h"
#include "Game/BFMenuGameMode.h"
#include "HAL/FileManager.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "Player/BFMenuPlayerController.h"
#include "UI/BFStyle.h"
#include "UI/SBFHud.h"
#include "UI/SBFMainMenu.h"
#include "UI/SBFMenuFilm.h"
#include "UI/SBFPauseMenu.h"
#include "World/BFLobbyOperator.h"

namespace BFMenuTest
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter;

	struct FScopedWorld
	{
		UWorld* World = nullptr;

		FScopedWorld()
		{
			World = UWorld::CreateWorld(EWorldType::Game, false, TEXT("BFMenuTestWorld"));
			FWorldContext& Context = GEngine->CreateNewWorldContext(EWorldType::Game);
			Context.SetCurrentWorld(World);
			World->InitializeActorsForPlay(FURL());
		}

		~FScopedWorld()
		{
			GEngine->DestroyWorldContext(World);
			World->DestroyWorld(false);
		}
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBFFlatStyleTest, "Breachfall.UI.FlatStyle", BFMenuTest::Flags)
bool FBFFlatStyleTest::RunTest(const FString& Parameters)
{
	// no frosted glass: surfaces that carry text are (almost) opaque, the accent is a solid colour
	TestTrue(TEXT("Bars are opaque"), BFStyle::Bar().A >= 0.9f);
	TestTrue(TEXT("Panels are opaque"), BFStyle::Panel().A >= 0.9f && BFStyle::PanelHover().A >= 0.9f);
	TestEqual(TEXT("Accent is solid"), BFStyle::Accent().A, 1.f);
	TestTrue(TEXT("Text is light on dark"), BFStyle::Ink().GetLuminance() > 0.7f && BFStyle::Panel().GetLuminance() < 0.05f);
	TestTrue(TEXT("Hex is converted from sRGB"), FMath::IsNearlyEqual(BFStyle::Hex(0x808080).R, 0.2158f, 0.01f));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBFMenuWidgetsTest, "Breachfall.UI.MenusBuild", BFMenuTest::Flags)
bool FBFMenuWidgetsTest::RunTest(const FString& Parameters)
{
	if (!FSlateApplication::IsInitialized())
	{
		AddInfo(TEXT("Slate is not running: widget construction skipped"));
		return true;
	}
	TSharedRef<SBFMainMenu> Menu = SNew(SBFMainMenu);
	TestEqual(TEXT("Main menu without a squad has no name plates"), Menu->GetNumPlates(), 0);
	TestEqual(TEXT("The menu opens on GIOCA"), Menu->GetTab(), static_cast<int32>(SBFMainMenu::Tab_Play));
	Menu->SelectTab(SBFMainMenu::Tab_Play - 1);
	TestEqual(TEXT("Sections wrap around"), Menu->GetTab(), static_cast<int32>(SBFMainMenu::Tab_Career));
	Menu->SelectTab(SBFMainMenu::Tab_Count);
	TestEqual(TEXT("Sections wrap around forwards"), Menu->GetTab(), static_cast<int32>(SBFMainMenu::Tab_Play));

	TSharedRef<SBFPauseMenu> Pause = SNew(SBFPauseMenu).InLobby(false);
	TSharedRef<SBFPauseMenu> Settings = SNew(SBFPauseMenu).InLobby(true);
	TestTrue(TEXT("Pause menu takes keyboard focus"), Pause->SupportsKeyboardFocus());
	TestTrue(TEXT("Settings panel takes keyboard focus"), Settings->SupportsKeyboardFocus());
	TestEqual(TEXT("Settings: 4 video, 3 controls, 1 audio"), Settings->GetNumOptions(), 8);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBFMissionDisplayTest, "Breachfall.UI.MissionDisplay", BFMenuTest::Flags)
bool FBFMissionDisplayTest::RunTest(const FString& Parameters)
{
	TestEqual(TEXT("+X is north"), SBFHud::Bearing(0.f), 0);
	TestEqual(TEXT("+Y is east"), SBFHud::Bearing(90.f), 90);
	TestEqual(TEXT("Turning left of north"), SBFHud::Bearing(-45.f), 315);
	TestEqual(TEXT("A full turn is north again"), SBFHud::Bearing(359.7f), 0);
	TestEqual(TEXT("315 degrees is nord-ovest"), SBFHud::DirectionName(315).ToString(), FString(TEXT("NO")));
	TestTrue(TEXT("No name between the main directions"), SBFHud::DirectionName(100).IsEmpty());
	if (FSlateApplication::IsInitialized())
	{
		// without a player it must stay hidden, not crash
		TSharedRef<SBFHud> Display = SNew(SBFHud);
		Display->SlatePrepass(1.f);
		TestTrue(TEXT("Builds without a player"), Display->GetChildren()->Num() > 0);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBFMenuSquadTest, "Breachfall.UI.MenuSquad", BFMenuTest::Flags)
bool FBFMenuSquadTest::RunTest(const FString& Parameters)
{
	if (!FSlateApplication::IsInitialized())
	{
		AddInfo(TEXT("Slate is not running: widget construction skipped"));
		return true;
	}
	BFMenuTest::FScopedWorld Scope;
	TArray<TWeakObjectPtr<ABFLobbyOperator>> Squad;
	for (int32 Index = 0; Index < 3; ++Index)
	{
		Squad.Add(Scope.World->SpawnActor<ABFLobbyOperator>());
	}
	int32 Focused = -100;
	TSharedRef<SBFMainMenu> Menu = SNew(SBFMainMenu)
		.Squad(Squad)
		.OnFocusOperator(FBFFocusOperator::CreateLambda([&Focused](int32 Index) { Focused = Index; }));
	TestEqual(TEXT("A plate for each operator"), Menu->GetNumPlates(), 3);
	Menu->SelectOperator(2);
	TestEqual(TEXT("The camera stays on the squad outside OPERATORI"), Focused, -100);
	Menu->SelectTab(SBFMainMenu::Tab_Operators);
	TestEqual(TEXT("OPERATORI moves the camera to the chosen operator"), Focused, 2);
	Menu->SelectOperator(3);
	TestEqual(TEXT("The list wraps around"), Focused, 0);
	Menu->SelectTab(SBFMainMenu::Tab_Play);
	TestEqual(TEXT("Leaving OPERATORI shows the whole squad"), Focused, static_cast<int32>(INDEX_NONE));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBFMenuFilmTest, "Breachfall.UI.MenuFilm", BFMenuTest::Flags)
bool FBFMenuFilmTest::RunTest(const FString& Parameters)
{
	// a file of its own in the packed game too (Content/Movies is copied as it is)
	const FString File = SBFMenuFilm::GetDefaultFile();
	TestTrue(FString::Printf(TEXT("The film of the menu is there: %s"), *File), IFileManager::Get().FileSize(*File) > 1000000);
	// the logo of the film, from its 380th to its 1536th point, has to be read beside the menu's column (512 points)
	for (const FVector2D& Screen : { FVector2D(1920.0, 1080.0), FVector2D(1728.0, 1080.0), FVector2D(2560.0, 1080.0) })
	{
		const float Shift = SBFMenuFilm::ShiftFor(Screen);
		const double Size = FMath::Max(1.0, (Screen.X - Shift) / 1920.0);
		TestTrue(FString::Printf(TEXT("The logo fits on %.0f x %.0f"), Screen.X, Screen.Y), Shift + 380.0 * Size > 512.0 && Shift + 1536.0 * Size < Screen.X);
	}
	if (!FSlateApplication::IsInitialized())
	{
		AddInfo(TEXT("Slate is not running: the film is not tried"));
		return true;
	}
	auto Wait = [](const TSharedRef<SBFMenuFilm>& Film, float Seconds)
	{
		for (float Time = 0.f; Time < Seconds; Time += 0.05f)
		{
			Film->Tick(FGeometry(), 0.0, 0.05f);
		}
	};
	const TSharedRef<SBFMenuFilm> Film = SNew(SBFMenuFilm);
	TestTrue(TEXT("The film hides the scene from the first frame"), Film->IsCovering() && !Film->HasFailed());
	Film->SetShown(false);
	TestFalse(TEXT("The scene is drawn again as soon as the film begins to leave"), Film->IsCovering());
	Wait(Film, 1.f);
	TestEqual(TEXT("Then it has left"), Film->GetRenderOpacity(), 0.f);
	Film->SetShown(true);
	TestFalse(TEXT("Coming back, the scene is drawn until the film hides it"), Film->IsCovering());
	Wait(Film, 1.f);
	TestTrue(TEXT("Back in front of the scene"), Film->IsCovering());

	const TSharedRef<SBFMenuFilm> Missing = SNew(SBFMenuFilm).File(TEXT("Z:/no/such/film.mp4"));
	TestTrue(TEXT("Without the film the squad stays behind the menu"), Missing->HasFailed() && !Missing->IsCovering() && !Missing->GetVisibility().IsVisible());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBFMenuKeysTest, "Breachfall.UI.MenuKeys", BFMenuTest::Flags)
bool FBFMenuKeysTest::RunTest(const FString& Parameters)
{
	if (!FSlateApplication::IsInitialized())
	{
		AddInfo(TEXT("Slate is not running: keys not tried"));
		return true;
	}
	auto Press = [](const TSharedRef<SWidget>& Widget, const FKey& Key)
	{
		return Widget->OnKeyDown(FGeometry(), FKeyEvent(Key, FModifierKeysState(), 0, false, 0, 0)).IsEventHandled();
	};

	// the hints at the bottom of the main menu
	BFMenuTest::FScopedWorld Scope;
	TArray<TWeakObjectPtr<ABFLobbyOperator>> Squad;
	for (int32 Index = 0; Index < 3; ++Index)
	{
		Squad.Add(Scope.World->SpawnActor<ABFLobbyOperator>());
	}
	int32 Deployed = 0;
	int32 Opened = 0;
	const TSharedRef<SBFMainMenu> Menu = SNew(SBFMainMenu)
		.Squad(Squad)
		.OnDeploy(FSimpleDelegate::CreateLambda([&Deployed]() { ++Deployed; }))
		.OnSettings(FSimpleDelegate::CreateLambda([&Opened]() { ++Opened; }));
	// in GIOCA up and down go through the kinds of match; left and right choose the side where the player chooses it
	// (in the ranked match it is drawn, then the rounds give it)
	if (UBFGameUserSettings* Saved = UBFGameUserSettings::Get())
	{
		const bool bDefenseBefore = Saved->bPlayDefense;
		const FString ModeBefore = Saved->PlayMode;
		const int32 QuickBefore = Saved->QuickGoal;
		const int32 ArcadeBefore = Saved->ArcadeKind;
		const FString TrainingBefore = Saved->TrainingRules;
		const FString CustomBefore = Saved->CustomRules;
		const int32 CustomSideBefore = Saved->CustomSide;

		// from the choices a new player has
		Saved->bPlayDefense = false;
		Saved->PlayMode = TEXT("Ranked");
		Saved->QuickGoal = 0;
		Saved->ArcadeKind = 0;
		Saved->TrainingRules.Reset();
		Saved->CustomRules.Reset();
		Saved->CustomSide = 2;
		const TSharedRef<SBFMainMenu> Choosing = SNew(SBFMainMenu);
		Choosing->SelectMode(EBFMode::Ranked);
		const EBFSide RankedSide = Choosing->GetSide();
		TestFalse(TEXT("Right in the ranked match is not taken"), Press(Choosing, EKeys::Right));
		TestEqual(TEXT("In the ranked match the side is not chosen"), Choosing->GetSide(), RankedSide);
		TestTrue(TEXT("The ranked match draws the side"), Choosing->GetDeployOptions().StartsWith(TEXT("Side=Random?Mode=Ranked")));
		TestTrue(TEXT("Up in GIOCA is taken"), Press(Choosing, EKeys::Up));
		TestEqual(TEXT("Up goes to the kind of match before"), Choosing->GetMode(), EBFMode::Unranked);
		TestTrue(TEXT("Down in GIOCA is taken"), Press(Choosing, EKeys::Down));
		Press(Choosing, EKeys::Down);
		Press(Choosing, EKeys::Down);
		TestEqual(TEXT("Down goes to the next ones"), Choosing->GetMode(), EBFMode::Training);
		TestEqual(TEXT("The choice is kept"), Saved->PlayMode, FString(TEXT("Training")));
		Press(Choosing, EKeys::Right);
		TestEqual(TEXT("Right chooses the defence"), Choosing->GetSide(), EBFSide::Defense);
		TestTrue(TEXT("The side is kept"), Saved->bPlayDefense);

		// the choices of the training go into the options of the map, and the game reads them back
		Choosing->StepChoice(SBFMainMenu::EChoice::Teams, -1);
		Choosing->StepChoice(SBFMainMenu::EChoice::Goal, 1);
		Choosing->StepChoice(SBFMainMenu::EChoice::Bots, 1);
		const FBFRules Back = FBFRules::FromOptions(Choosing->GetDeployOptions());
		TestTrue(TEXT("Training on the side chosen"), Choosing->GetDeployOptions().StartsWith(TEXT("Side=Defense?Mode=Training")));
		TestEqual(TEXT("Four against four"), static_cast<int32>(Back.TeamSize), 4);
		TestEqual(TEXT("For the area"), Back.Objective, EBFObjective::Area);
		TestEqual(TEXT("Against strong bots"), BFMatch::LevelOfSkill(Back.BotSkill), 2);
		TestTrue(TEXT("Round after round"), Back.IsEndless());
		const TSharedRef<SBFMainMenu> Later = SNew(SBFMainMenu);
		TestEqual(TEXT("The next menu opens on that side"), Later->GetSide(), EBFSide::Defense);
		TestEqual(TEXT("And on the training"), Later->GetMode(), EBFMode::Training);
		TestEqual(TEXT("With its choices"), static_cast<int32>(Later->GetRules().TeamSize), 4);
		Press(Choosing, EKeys::Left);
		TestEqual(TEXT("Left chooses the attack"), Choosing->GetSide(), EBFSide::Attack);

		// the custom match: every rule, and a side that can be drawn
		Choosing->SelectMode(EBFMode::Custom);
		Choosing->StepChoice(SBFMainMenu::EChoice::Rounds, 2);
		Choosing->StepChoice(SBFMainMenu::EChoice::Time, 1);
		Choosing->StepChoice(SBFMainMenu::EChoice::FriendlyFire, 1);
		const FBFRules Custom = FBFRules::FromOptions(Choosing->GetDeployOptions());
		TestEqual(TEXT("The first to four"), static_cast<int32>(Custom.RoundsToWin), 4);
		TestEqual(TEXT("Halves of three"), static_cast<int32>(Custom.RoundsPerHalf), 3);
		TestEqual(TEXT("Four minutes"), Custom.ActionSeconds, 240.f);
		TestTrue(TEXT("Friendly fire"), Custom.bFriendlyFire);
		const EBFSide Before = Choosing->GetSide();
		Press(Choosing, EKeys::Right);
		TestEqual(TEXT("In the custom match the side is a choice of its own"), Choosing->GetSide(), Before);
		Choosing->SelectArcade(1);
		Choosing->SelectMode(EBFMode::Arcade);
		TestEqual(TEXT("The arcade one against one"), static_cast<int32>(FBFRules::FromOptions(Choosing->GetDeployOptions()).TeamSize), 1);

		Saved->bPlayDefense = bDefenseBefore;
		Saved->PlayMode = ModeBefore;
		Saved->QuickGoal = QuickBefore;
		Saved->ArcadeKind = ArcadeBefore;
		Saved->TrainingRules = TrainingBefore;
		Saved->CustomRules = CustomBefore;
		Saved->CustomSide = CustomSideBefore;
	}
	Press(Menu, EKeys::E);
	TestEqual(TEXT("E opens the next section"), Menu->GetTab(), static_cast<int32>(SBFMainMenu::Tab_Operators));
	Press(Menu, EKeys::Down);
	TestEqual(TEXT("Down picks the next operator"), Menu->GetSelectedOperator(), 1);
	Press(Menu, EKeys::Up);
	TestEqual(TEXT("Up picks the previous one"), Menu->GetSelectedOperator(), 0);
	Press(Menu, EKeys::Q);
	TestEqual(TEXT("Q goes back to the section before"), Menu->GetTab(), static_cast<int32>(SBFMainMenu::Tab_Play));
	Press(Menu, EKeys::Enter);
	TestEqual(TEXT("Enter deploys"), Deployed, 1);
	Press(Menu, EKeys::O);
	Press(Menu, EKeys::Escape);
	TestEqual(TEXT("O and Esc open the settings"), Opened, 2);

	// the hints at the bottom of the settings, tried on the mouse sensitivity
	UBFGameUserSettings* Settings = UBFGameUserSettings::Get();
	if (!TestNotNull(TEXT("Game settings"), Settings))
	{
		return false;
	}
	const float SensitivityBefore = Settings->MouseSensitivity;
	constexpr int32 Sensitivity = 4;
	int32 Closed = 0;
	const TSharedRef<SBFPauseMenu> Pause = SNew(SBFPauseMenu).OnResume(FSimpleDelegate::CreateLambda([&Closed]() { ++Closed; }));
	for (int32 Step = 0; Step < Sensitivity; ++Step)
	{
		Press(Pause, EKeys::Down);
	}
	TestEqual(TEXT("Down moves along the options"), Pause->GetSelectedOption(), Sensitivity);
	Press(Pause, EKeys::R);
	TestEqual(TEXT("R puts back the initial value"), Pause->GetOptionValue(Sensitivity).ToString(), Pause->GetOptionDefault(Sensitivity).ToString());
	const float Initial = Settings->MouseSensitivity;
	Press(Pause, EKeys::Right);
	TestTrue(TEXT("Right raises the value"), Settings->MouseSensitivity > Initial);
	Press(Pause, EKeys::Left);
	TestTrue(TEXT("Left lowers it again"), FMath::IsNearlyEqual(Settings->MouseSensitivity, Initial, 0.001f));
	Press(Pause, EKeys::Escape);
	TestEqual(TEXT("Esc closes the page"), Closed, 1);
	Settings->MouseSensitivity = SensitivityBefore;
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBFMenuSymbolsTest, "Breachfall.UI.Symbols", BFMenuTest::Flags)
bool FBFMenuSymbolsTest::RunTest(const FString& Parameters)
{
	// the symbols the menus draw, made by tools/ui/make_icons.py
	const TCHAR* Names[] = { TEXT("logo_mark"), TEXT("wind_ring"), TEXT("wind_needle"), TEXT("role_assault"), TEXT("role_breach"),
		TEXT("role_defense"), TEXT("role_recon"), TEXT("role_support"), TEXT("slot_empty"), TEXT("plan_rifugio"), TEXT("plan_rifugio_entry"),
		TEXT("ico_arrow"), TEXT("ico_audio"), TEXT("ico_bell"), TEXT("ico_check"), TEXT("ico_chevron"), TEXT("ico_clock"), TEXT("ico_credit"),
		TEXT("ico_display"), TEXT("ico_gear"), TEXT("ico_info"), TEXT("ico_lock"), TEXT("ico_merit"), TEXT("ico_mouse"), TEXT("ico_plus"),
		TEXT("ico_star"), TEXT("ico_tag"), TEXT("ico_target"), TEXT("hud_stand"), TEXT("hud_crouch"), TEXT("hud_prone"), TEXT("hud_out"),
		TEXT("gad_drone"), TEXT("gad_camera"), TEXT("side_attack"), TEXT("ico_user") };
	for (const TCHAR* Name : Names)
	{
		TestTrue(FString::Printf(TEXT("Symbol %s exists"), Name), FPaths::FileExists(FPaths::ProjectContentDir() / TEXT("UI/Svg") / Name + TEXT(".svg")));
	}
	const TCHAR* Roles[] = { TEXT("ASSALTO"), TEXT("SFONDAMENTO"), TEXT("RICOGNIZIONE"), TEXT("SUPPORTO"), TEXT("DIFESA") };
	TSet<FName> Symbols;
	for (const TCHAR* Role : Roles)
	{
		Symbols.Add(BFStyle::RoleIcon(FText::FromString(Role)));
	}
	TestEqual(TEXT("Each role has its own symbol"), Symbols.Num(), 5);
	TestEqual(TEXT("Scirocco blows from the south-east"), BFStyle::WindBearing(FText::FromString(TEXT("SCIROCCO"))), 135.f);
	TestFalse(TEXT("The version is known"), BFStyle::GameVersion().IsEmpty());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBFMenuGameModeTest, "Breachfall.Lobby.MenuGameMode", BFMenuTest::Flags)
bool FBFMenuGameModeTest::RunTest(const FString& Parameters)
{
	const ABFMenuGameMode* Mode = GetDefault<ABFMenuGameMode>();
	TestNull(TEXT("No pawn in the lobby"), Mode->DefaultPawnClass.Get());
	TestTrue(TEXT("Lobby player controller"), Mode->PlayerControllerClass == ABFMenuPlayerController::StaticClass());
	TestEqual(TEXT("Deploy loads the refuge"), GetDefault<ABFMenuPlayerController>()->DeployMap, FString(TEXT("/Game/Maps/L_Rifugio")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBFLobbyOperatorTest, "Breachfall.Lobby.OperatorNameplate", BFMenuTest::Flags)
bool FBFLobbyOperatorTest::RunTest(const FString& Parameters)
{
	BFMenuTest::FScopedWorld Scope;
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	ABFLobbyOperator* Operator = Scope.World->SpawnActor<ABFLobbyOperator>(ABFLobbyOperator::StaticClass(), FVector(100.f, 50.f, 0.f), FRotator::ZeroRotator, Params);
	if (!TestNotNull(TEXT("Operator spawned"), Operator))
	{
		return false;
	}
	TestNotNull(TEXT("Has a body"), Operator->Body.Get());
	TestEqual(TEXT("Body does not block anything"), Operator->Body->GetCollisionEnabled(), ECollisionEnabled::NoCollision);
	TestNotNull(TEXT("Has a slot for the character"), Operator->Character.Get());
	TestNull(TEXT("No character without a class"), Operator->FindCharacterMesh(TEXT("Body")));

	// without a mesh the plate floats at standing height above the actor
	const FVector Plate = Operator->GetNameplateLocation();
	TestTrue(TEXT("Plate above the operator"), FMath::IsNearlyEqual(Plate.Z, 180.f + Operator->NameplateHeight, 0.1f));
	TestTrue(TEXT("Plate centred on the operator"), FMath::IsNearlyEqual(Plate.X, 100.f, 0.1f) && FMath::IsNearlyEqual(Plate.Y, 50.f, 0.1f));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBFLobbyContentTest, "Breachfall.Content.Lobby", BFMenuTest::Flags)
bool FBFLobbyContentTest::RunTest(const FString& Parameters)
{
	TestTrue(TEXT("Map /Game/Maps/L_Lobby exists"), FPackageName::DoesPackageExist(TEXT("/Game/Maps/L_Lobby")));
	TestTrue(TEXT("Male body exists"), FPackageName::DoesPackageExist(TEXT("/Game/Characters/Mannequins/Meshes/SKM_Manny_Simple")));
	TestTrue(TEXT("Female body exists"), FPackageName::DoesPackageExist(TEXT("/Game/Characters/Mannequins/Meshes/SKM_Quinn_Simple")));
	TestTrue(TEXT("Idle animation exists"), FPackageName::DoesPackageExist(TEXT("/Game/Characters/Mannequins/Anims/Unarmed/MM_Idle")));
	const TCHAR* Pictures[] = { TEXT("Map_Rifugio"), TEXT("Map_RifugioVecchio"), TEXT("Drones"), TEXT("Squad"), TEXT("News"), TEXT("Event"), TEXT("Camo_Ardesia"), TEXT("Portrait_Scirocco"),
		TEXT("Portrait_Maestrale"), TEXT("Portrait_Bora"), TEXT("Portrait_Libeccio"), TEXT("Portrait_Grecale") };
	for (const TCHAR* Picture : Pictures)
	{
		TestTrue(FString::Printf(TEXT("Picture %s exists"), Picture), FPackageName::DoesPackageExist(FString(TEXT("/Game/UI/T_UI_")) + Picture));
	}

	FString DefaultMap;
	GConfig->GetString(TEXT("/Script/EngineSettings.GameMapsSettings"), TEXT("GameDefaultMap"), DefaultMap, GEngineIni);
	TestTrue(TEXT("The game starts in the lobby"), DefaultMap.StartsWith(TEXT("/Game/Maps/L_Lobby")));
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
