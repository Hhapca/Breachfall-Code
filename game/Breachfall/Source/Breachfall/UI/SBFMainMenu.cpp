#include "UI/SBFMainMenu.h"

#include "Engine/Texture2D.h"
#include "Game/BFCareer.h"
#include "Game/BFGameMode.h"
#include "Game/BFGameUserSettings.h"
#include "Game/BFOperators.h"
#include "GameFramework/PlayerController.h"
#include "UI/BFRankEmblem.h"
#include "UI/BFStyle.h"
#include "Widgets/Layout/SGridPanel.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SSpacer.h"
#include "Widgets/Layout/SWidgetSwitcher.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SCanvas.h"
#include "Widgets/SNullWidget.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"
#include "World/BFLobbyOperator.h"

#define LOCTEXT_NAMESPACE "BFMainMenu"

using namespace BFStyle;

namespace BFMainMenu
{
	constexpr float PageMargin = 48.f;
	constexpr float ColumnWidth = 464.f;
	constexpr float TopBarHeight = 68.f;
	constexpr float BottomBarHeight = 56.f;
	constexpr float TileGap = 12.f;
	constexpr float MapHeight = 232.f;
	constexpr float NewsHeight = 168.f;
	constexpr float PageSlideSeconds = 0.22f;
	constexpr float NewsSeconds = 8.f;
	constexpr float NewsFadeSeconds = 0.35f;

	/** A section of the top bar; Promise, Items and Milestone describe the ones that are not built yet. */
	struct FSection
	{
		FText Name;
		FText Promise;
		TArray<FText> Items;
		FText Milestone;
	};

	const TArray<FSection>& Sections()
	{
		static const TArray<FSection> All = {
			{ LOCTEXT("TabPlay", "GIOCA"), FText(), {}, FText() },
			{ LOCTEXT("TabOperators", "OPERATORI"), FText(), {}, FText() },
			{ LOCTEXT("TabArsenal", "ARSENALE"), LOCTEXT("ArsenalPromise", "Le armi di ogni operatore, da montare pezzo per pezzo."),
				{ LOCTEXT("Arsenal1", "Armi primarie e secondarie per ogni ruolo"), LOCTEXT("Arsenal2", "Mirini, volate, impugnature"), LOCTEXT("Arsenal3", "Poligono per provarle prima di schierarsi") },
				LOCTEXT("ArsenalMilestone", "ARRIVA CON L'OBIETTIVO O3 · ARMI") },
			{ LOCTEXT("TabPass", "PASS"), LOCTEXT("PassPromise", "Cento gradi di ricompense a ogni stagione."),
				{ LOCTEXT("Pass1", "Una ricompensa a ogni grado"), LOCTEXT("Pass2", "Divise e mimetiche della stagione"), LOCTEXT("Pass3", "Sfide settimanali di squadra") },
				LOCTEXT("PassMilestone", "ARRIVA CON L'OBIETTIVO O8 · META-GIOCO") },
			{ LOCTEXT("TabMarket", "MERCATO"), LOCTEXT("MarketPromise", "Solo oggetti estetici: nessun vantaggio in partita."),
				{ LOCTEXT("Market1", "Divise, mimetiche, emblemi"), LOCTEXT("Market2", "Vetrina nuova ogni settimana"), LOCTEXT("Market3", "Acquisti con il Merito guadagnato giocando") },
				LOCTEXT("MarketMilestone", "ARRIVA CON L'OBIETTIVO O8 · META-GIOCO") },
			{ LOCTEXT("TabCareer", "CARRIERA"), LOCTEXT("CareerPromise", "Il tuo stato di servizio, missione dopo missione."),
				{ LOCTEXT("Career1", "Statistiche per operatore e per mappa"), LOCTEXT("Career2", "Gradi e medaglie"), LOCTEXT("Career3", "Cronologia delle partite") },
				LOCTEXT("CareerMilestone", "ARRIVA CON L'OBIETTIVO O8 · META-GIOCO") } };
		return All;
	}

	/** What the operator card says; the ratings (1 to 3) are the ones the operators will play with (O5, O7). */
	struct FProfile
	{
		FText Motto;
		FText Uniform;
		int32 Protection = 2;
		int32 Mobility = 2;
	};

	FProfile WordsOf(const FText& Callsign)
	{
		const FString Key = Callsign.ToString();
		if (Key == TEXT("SCIROCCO"))
		{
			return { LOCTEXT("SciroccoMotto", "Apre la strada: muri, porte e finestre non sono ostacoli."),
				LOCTEXT("SciroccoUniform", "Giubbotto antiproiettile ed elmetto color sabbia, pantaloni cargo"), 3, 1 };
		}
		if (Key == TEXT("MAESTRALE"))
		{
			return { LOCTEXT("MaestraleMotto", "Gli occhi della squadra: trova gli accessi e segnala il nemico."),
				LOCTEXT("MaestraleUniform", "Giacca imbottita, cuffie con microfono, niente elmetto"), 1, 3 };
		}
		if (Key == TEXT("BORA"))
		{
			return { LOCTEXT("BoraMotto", "La punta dell'assalto: entra nelle stanze e detta il ritmo."),
				LOCTEXT("BoraUniform", "Completo mimetico grigio, gilet portapiastre nero, visore notturno"), 2, 2 };
		}
		if (Key == TEXT("LIBECCIO"))
		{
			return { LOCTEXT("LibeccioMotto", "Tiene in piedi la squadra: munizioni, cure e collegamento radio."),
				LOCTEXT("LibeccioUniform", "Mimetica urbana, ginocchiere, antenna radio e basco rosso"), 2, 2 };
		}
		if (Key == TEXT("GRECALE"))
		{
			return { LOCTEXT("GrecaleMotto", "Difende la posizione: rinforzi, barricate e angoli coperti."),
				LOCTEXT("GrecaleUniform", "Giubbotto verde salvia, mimetica grigia, elmetto antisommossa"), 3, 1 };
		}
		return FProfile();
	}

	/** The words of the menu, with the build of the squad's list. */
	FProfile ProfileOf(const FText& Callsign)
	{
		FProfile Profile = WordsOf(Callsign);
		if (const FBFOperatorInfo* One = BFOperators::Find(FName(*Callsign.ToString())))
		{
			Profile.Protection = One->Armor;
			Profile.Mobility = One->Speed;
		}
		return Profile;
	}

	/** A place to play in, as the card under the kinds of match shows it. L_TestRange is not one: it is for the tests only. */
	struct FMapCard
	{
		const TCHAR* File = TEXT("");    // /Game/Maps/<File>
		FText Name;
		FText About;                     // the match with the bombs, in a line
		const TCHAR* Picture = TEXT(""); // /Game/UI/T_UI_<Picture>
		FName Plan;
		FName Entry;
	};

	const TArray<FMapCard>& Maps()
	{
		static const TArray<FMapCard> All = {
			{ TEXT("L_Rifugio"), LOCTEXT("MapRefuge", "RIFUGIO CERVO BIANCO"), LOCTEXT("TextRefugeDusk", "Verso sera: tre piani, due ordigni per round"),
				TEXT("Map_Rifugio"), TEXT("plan_rifugio"), TEXT("plan_rifugio_entry") },
			{ TEXT("L_RifugioVecchio"), LOCTEXT("MapOldRefuge", "VECCHIO RIFUGIO"), LOCTEXT("TextOldRefuge", "Di giorno: legno e pietra, due ordigni per round"),
				TEXT("Map_RifugioVecchio"), TEXT("plan_rifugio"), TEXT("plan_rifugio_entry") } };
		return All;
	}

	struct FNewsItem
	{
		FText Kind;
		FText Title;
		FText Detail;
		const TCHAR* Picture = TEXT(""); // /Game/UI/T_UI_<Picture>
		FText Answer;                    // what a click says; empty: it opens the operators
	};

	const TArray<FNewsItem>& NewsItems()
	{
		static const TArray<FNewsItem> All = {
			{ LOCTEXT("NewsDronesKind", "NOVITÀ"), LOCTEXT("NewsDrones", "DRONI E TELECAMERE"), LOCTEXT("NewsDronesText", "Un minuto per trovare i difensori, poi si entra"), TEXT("Drones"),
				LOCTEXT("NewsDronesToast", "Schierati per provarli: 5 apre droni e telecamere, 6 lancia il secondo drone") },
			{ LOCTEXT("NewsUniformsKind", "NOVITÀ"), LOCTEXT("NewsUniforms", "CINQUE NUOVE DIVISE"), LOCTEXT("NewsUniformsText", "Ogni operatore ha la sua: guardale da vicino"), TEXT("Squad"), FText() },
			{ LOCTEXT("NewsHouseKind", "AGGIORNAMENTO"), LOCTEXT("NewsHouse", "PORTE, LUCI E VETRI VERI"), LOCTEXT("NewsHouseText", "Si aprono, si spengono, si rompono"), TEXT("News"),
				LOCTEXT("NewsHouseToast", "Schierati per provarle: F apre le porte e accende le luci, V rompe i vetri") },
			{ LOCTEXT("NewsEventKind", "IN ARRIVO"), LOCTEXT("NewsEvent", "OPERAZIONE CREPUSCOLO"), LOCTEXT("NewsEventText", "Il primo evento a tempo, con ricompense doppie"), TEXT("Event"),
				LOCTEXT("NewsEventToast", "Gli eventi a tempo arrivano con il meta-gioco (O8)") } };
		return All;
	}

	/** Time left until the challenges change: the next midnight of the computer's clock. */
	FText ResetCountdown()
	{
		const int32 Left = FMath::Max(0, 86400 - static_cast<int32>(FDateTime::Now().GetTimeOfDay().GetTotalSeconds()));
		return FText::FromString(FString::Printf(TEXT("%02d:%02d:%02d"), Left / 3600, (Left / 60) % 60, Left % 60));
	}

	TSharedRef<SWidget> Divider()
	{
		return SNew(SBox)
			.Padding(FMargin(16.f, 0.f))
			.VAlign(VAlign_Center)
			[
				Solid(Line(), 1.f, 28.f)
			];
	}
}

void SBFMainMenu::Construct(const FArguments& InArgs)
{
	using namespace BFMainMenu;
	Owner = InArgs._Owner;
	OnDeploy = InArgs._OnDeploy;
	OnSettings = InArgs._OnSettings;
	OnFocusOperator = InArgs._OnFocusOperator;
	SquadInView = InArgs._SquadInView;
	Choices.SetNum(static_cast<int32>(EBFMode::Custom) + 1);
	for (int32 Index = 0; Index < Choices.Num(); ++Index)
	{
		Choices[Index] = FBFRules::For(static_cast<EBFMode>(Index));
	}
	if (const UBFGameUserSettings* Saved = UBFGameUserSettings::Get())
	{
		Side = Saved->bPlayDefense ? EBFSide::Defense : EBFSide::Attack;
		const int64 Kept = StaticEnum<EBFMode>()->GetValueByNameString(Saved->PlayMode);
		Mode = Kept == INDEX_NONE ? EBFMode::Ranked : static_cast<EBFMode>(Kept);
		QuickGoal = FMath::Clamp(Saved->QuickGoal, 0, 3);
		MapIndex = FMath::Max(0, BFMainMenu::Maps().IndexOfByPredicate([Saved](const BFMainMenu::FMapCard& Card) { return Saved->PlayMap == Card.File; }));
		Choices[static_cast<int32>(EBFMode::Arcade)] = FBFRules::Arcade(Saved->ArcadeKind);
		// rules written by another version that do not read back as their kind of match are left out
		for (const TPair<EBFMode, FString>& Rules : { TPair<EBFMode, FString>(EBFMode::Training, Saved->TrainingRules), TPair<EBFMode, FString>(EBFMode::Custom, Saved->CustomRules) })
		{
			const FBFRules Read = FBFRules::FromOptions(Rules.Value);
			if (!Rules.Value.IsEmpty() && Read.Mode == Rules.Key)
			{
				Choices[static_cast<int32>(Rules.Key)] = Read;
			}
		}
		CustomSide = Saved->CustomSide == 0 ? EBFSide::Attack : Saved->CustomSide == 1 ? EBFSide::Defense : EBFSide::None;
	}
	Career = UBFCareer::Load();

	// the widgets keep the address of each portrait: the array must not grow after this
	Members.Reserve(InArgs._Squad.Num());
	for (const TWeakObjectPtr<ABFLobbyOperator>& Operator : InArgs._Squad)
	{
		FMember& Member = Members.AddDefaulted_GetRef();
		Member.Operator = Operator;
		if (Operator.IsValid())
		{
			Member.Callsign = Operator->Callsign;
			Member.Role = Operator->SquadRole;
			Member.Level = Operator->Level;
			const FString Name = Operator->Callsign.ToString();
			LoadPicture(Member.Portrait, TEXT("Portrait_") + Name.Left(1) + Name.Mid(1).ToLower(), 1.f);
		}
	}
	MapPictures.SetNum(BFMainMenu::Maps().Num());
	for (int32 Index = 0; Index < MapPictures.Num(); ++Index)
	{
		LoadPicture(MapPictures[Index], BFMainMenu::Maps()[Index].Picture, ColumnWidth / MapHeight);
	}
	MapPicture = MapPictures[MapIndex];
	LoadPicture(CamoPicture, TEXT("Camo_Ardesia"), 92.f / 56.f);
	NewsPictures.SetNum(NewsItems().Num());
	for (int32 Index = 0; Index < NewsPictures.Num(); ++Index)
	{
		LoadPicture(NewsPictures[Index], NewsItems()[Index].Picture, ColumnWidth / NewsHeight);
	}

	ChildSlot
	[
		SNew(SOverlay)
		// dark gradients where text sits on the scene: the column, the key hints
		+ SOverlay::Slot().HAlign(HAlign_Left)
		[
			SNew(SBox).WidthOverride(900.f)
			[
				SNew(SBFScrim).LeftToRight(true).Alphas({ 0.80f, 0.64f, 0.26f, 0.f })
			]
		]
		+ SOverlay::Slot().VAlign(VAlign_Bottom)
		[
			SNew(SBox).HeightOverride(220.f)
			[
				SNew(SBFScrim).Alphas({ 0.f, 0.42f, 0.84f })
			]
		]
		+ SOverlay::Slot()
		[
			MakePlates()
		]
		+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Top).Padding(FMargin(PageMargin, TopBarHeight + 24.f, 0.f, 0.f))
		[
			SAssignNew(Page, SBox).WidthOverride(ColumnWidth)
			[
				SNew(SWidgetSwitcher)
				.WidgetIndex_Lambda([this]() { return Tab == Tab_Career ? 3 : FMath::Min<int32>(Tab, Tab_Arsenal); })
				+ SWidgetSwitcher::Slot()
				[
					MakePlayPage()
				]
				+ SWidgetSwitcher::Slot()
				[
					MakeOperatorsPage()
				]
				+ SWidgetSwitcher::Slot()
				[
					MakeSoonPage()
				]
				+ SWidgetSwitcher::Slot()
				[
					MakeCareerPage()
				]
			]
		]
		+ SOverlay::Slot().VAlign(VAlign_Bottom)
		[
			MakeBottomBar()
		]
		+ SOverlay::Slot().VAlign(VAlign_Top)
		[
			MakeTopBar()
		]
		+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Bottom).Padding(FMargin(0.f, 0.f, 0.f, BottomBarHeight + 24.f))
		[
			SNew(SBFCut)
			.Fill(Hex(0x131D26, 0.98f))
			.Outline(Line())
			.Rail(Accent())
			.Padding(FMargin(18.f, 10.f, 22.f, 11.f))
			.Visibility_Lambda([this]() { return ToastTimeLeft > 0.f ? EVisibility::HitTestInvisible : EVisibility::Collapsed; })
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 10.f, 0.f)
				[
					IconImage("ico_info", 18.f, Accent())
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[
					SNew(STextBlock).Text_Lambda([this]() { return ToastText; }).Font(Strong(12)).ColorAndOpacity(Ink())
				]
			]
		]
	];
}

void SBFMainMenu::LoadPicture(FSlateBrush& Brush, const FString& Name, float Aspect, float Focus)
{
	Brush = FSlateColorBrush(Hex(0x16212B));
	const FString Path = FString::Printf(TEXT("/Game/UI/T_UI_%s.T_UI_%s"), *Name, *Name);
	UTexture2D* Texture = LoadObject<UTexture2D>(nullptr, *Path);
	if (!Texture)
	{
		return;
	}
	Pictures.Add(Texture);

	// not GetSurfaceWidth: while the editor is still preparing a texture that one gives the size of a square
	// stand-in, and the picture would be cut and stretched
	const FIntPoint Size = Texture->GetImportedSize();
	const float Width = FMath::Max(1.f, static_cast<float>(Size.X));
	const float Height = FMath::Max(1.f, static_cast<float>(Size.Y));
	Brush = FSlateBrush();
	Brush.SetResourceObject(Texture);
	Brush.DrawAs = ESlateBrushDrawType::Image;
	Brush.Tiling = ESlateBrushTileType::NoTile;
	Brush.SetImageSize(FVector2f(Width, Height));

	// "cover": the largest part of the picture that has the proportions of the tile
	const float Ratio = (Width / Height) / Aspect;
	const float SpanX = FMath::Min(1.f, 1.f / Ratio);
	const float SpanY = FMath::Min(1.f, Ratio);
	const float Left = 0.5f * (1.f - SpanX);
	const float Top = FMath::Clamp(Focus - SpanY * 0.5f, 0.f, 1.f - SpanY);
	Brush.SetUVRegion(FBox2f(FVector2f(Left, Top), FVector2f(Left + SpanX, Top + SpanY)));
}

// ---------------------------------------------------------------------------------------------
// top bar
// ---------------------------------------------------------------------------------------------
TSharedRef<SWidget> SBFMainMenu::MakeTopBar()
{
	using namespace BFMainMenu;
	TSharedRef<SHorizontalBox> Tabs = SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 6.f, 0.f)
		[
			KeyCap(LOCTEXT("KeyQ", "Q"))
		];
	for (int32 Index = 0; Index < Tab_Count; ++Index)
	{
		Tabs->AddSlot().AutoWidth()
		[
			MakeTab(Index)
		];
	}
	Tabs->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(6.f, 0.f, 0.f, 0.f)
	[
		KeyCap(LOCTEXT("KeyE", "E"))
	];

	// on narrower screens the name of the game goes first, then the party
	auto WideOnly = [this](float MinWidth)
	{
		return TAttribute<EVisibility>::CreateLambda([this, MinWidth]()
		{
			return ViewWidth >= MinWidth ? EVisibility::SelfHitTestInvisible : EVisibility::Collapsed;
		});
	};

	return SNew(SBox)
		.HeightOverride(TopBarHeight)
		[
			SNew(SOverlay)
			+ SOverlay::Slot()
			[
				Solid(Bar())
			]
			+ SOverlay::Slot().VAlign(VAlign_Bottom)
			[
				Solid(Line(), 0.f, 1.f)
			]
			+ SOverlay::Slot().Padding(FMargin(PageMargin, 0.f, 24.f, 0.f))
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[
					IconImage("logo_mark", 36.f, Accent())
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(12.f, 0.f, 0.f, 0.f)
				[
					SNew(STextBlock)
					.Text(LOCTEXT("Wordmark", "BREACHFALL"))
					.Font(Heading(20, 220))
					.ColorAndOpacity(Ink())
					.Visibility(WideOnly(1840.f))
				]
				+ SHorizontalBox::Slot().AutoWidth()
				[
					Divider()
				]
				+ SHorizontalBox::Slot().AutoWidth()
				[
					Tabs
				]
				+ SHorizontalBox::Slot().FillWidth(1.f)
				[
					SNew(SSpacer)
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[
					SNew(SBox).Visibility(WideOnly(1600.f))
					[
						MakeParty()
					]
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(10.f, 0.f, 0.f, 0.f)
				[
					MakeIconButton("ico_bell", [this]()
					{
						ShowNews(News + 1);
						ShowToast(LOCTEXT("BellToast", "Tre novità: le trovi nel riquadro sotto SCHIERATI"));
					}, true)
				]
				+ SHorizontalBox::Slot().AutoWidth()
				[
					Divider()
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[
					MakeCurrency("ico_merit", Accent(), LOCTEXT("MeritAmount", "12.450"), LOCTEXT("MeritToast", "Merito: si guadagna giocando"))
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(14.f, 0.f, 0.f, 0.f)
				[
					MakeCurrency("ico_credit", Hex(0xD6E2EC), LOCTEXT("CreditAmount", "850"), LOCTEXT("CreditToast", "Crediti: per gli oggetti estetici del Mercato"))
				]
				+ SHorizontalBox::Slot().AutoWidth()
				[
					Divider()
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[
					MakeProfile()
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(12.f, 0.f, 0.f, 0.f)
				[
					MakeIconButton("ico_gear", [this]() { OnSettings.ExecuteIfBound(); })
				]
			]
		];
}

TSharedRef<SWidget> SBFMainMenu::MakeTab(int32 Index)
{
	const TSharedRef<TWeakPtr<SWidget>> Weak = MakeShared<TWeakPtr<SWidget>>();
	const TAttribute<EVisibility> WhenActive = TAttribute<EVisibility>::CreateLambda([this, Index]()
	{
		return Tab == Index ? EVisibility::HitTestInvisible : EVisibility::Hidden;
	});
	const TSharedRef<SWidget> Button = Clickable(FSimpleDelegate::CreateLambda([this, Index]() { SelectTab(Index); }),
		SNew(SBox)
		.HeightOverride(BFMainMenu::TopBarHeight)
		[
			SNew(SOverlay)
			+ SOverlay::Slot()
			[
				SNew(SBFScrim).Color(Accent()).Alphas({ 0.f, 0.05f, 0.24f }).Visibility(WhenActive)
			]
			+ SOverlay::Slot().VAlign(VAlign_Bottom)
			[
				SNew(SBox).HeightOverride(3.f).Visibility(WhenActive)
				[
					Solid(Accent())
				]
			]
			+ SOverlay::Slot().VAlign(VAlign_Center).Padding(FMargin(17.f, 0.f))
			[
				SNew(STextBlock)
				.Text(BFMainMenu::Sections()[Index].Name)
				.Font(Heading(15, 90))
				.ColorAndOpacity_Lambda([this, Index, Weak]()
				{
					const TSharedPtr<SWidget> Pinned = Weak->Pin();
					return FSlateColor((Tab == Index || (Pinned && Pinned->IsHovered())) ? Ink() : Muted());
				})
			]
		]);
	*Weak = Button;
	return Button;
}

TSharedRef<SWidget> SBFMainMenu::MakeParty()
{
	// the player and the free places of the party
	TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox);
	if (Members.Num() > 0)
	{
		Row->AddSlot().AutoWidth().VAlign(VAlign_Center)
		[
			SNew(SBox).WidthOverride(38.f).HeightOverride(38.f)
			[
				SNew(SBFCut).Cut(8.f).Picture_Lambda([this]() -> const FSlateBrush* { return &Members[GetPlayersOperator()].Portrait; }).Outline(Accent())
			]
		];
	}
	for (int32 Index = 0; Index < 3; ++Index)
	{
		Row->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(5.f, 0.f, 0.f, 0.f)
		[
			Clickable(FSimpleDelegate::CreateLambda([this]() { ShowToast(LOCTEXT("PartySoon", "Inviti agli amici: arrivano con il multigiocatore (O9)")); }),
				SNew(SBox).WidthOverride(38.f).HeightOverride(38.f)
				[
					SNew(SBFCut).Cut(8.f).HoverFill(AccentSoft())
					[
						SNew(SOverlay)
						+ SOverlay::Slot()
						[
							SNew(SImage).Image(Icon("slot_empty")).ColorAndOpacity(Muted())
						]
						+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)
						[
							IconImage("ico_plus", 16.f, Muted())
						]
					]
				])
		];
	}
	return Row;
}

TSharedRef<SWidget> SBFMainMenu::MakeIconButton(FName Symbol, TFunction<void()> OnClick, bool bBadge)
{
	return Clickable(FSimpleDelegate::CreateLambda([OnClick]() { OnClick(); }),
		SNew(SBox).WidthOverride(40.f).HeightOverride(40.f)
		[
			SNew(SBFCut).Cut(8.f).HoverFill(Hex(0xCFE6F7, 0.10f))
			[
				SNew(SOverlay)
				+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)
				[
					IconImage(Symbol, 21.f, Hex(0xC9D6E1))
				]
				+ SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Top).Padding(FMargin(0.f, 8.f, 8.f, 0.f))
				[
					SNew(SBox).WidthOverride(9.f).HeightOverride(9.f).Visibility(bBadge ? EVisibility::HitTestInvisible : EVisibility::Collapsed)
					[
						SNew(SBFCut).Cut(4.f).Fill(Accent())
					]
				]
			]
		]);
}

TSharedRef<SWidget> SBFMainMenu::MakeCurrency(FName Symbol, const FLinearColor& Color, const FText& Amount, const FText& Toast)
{
	return Clickable(FSimpleDelegate::CreateLambda([this, Toast]() { ShowToast(Toast); }),
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 7.f, 0.f)
		[
			IconImage(Symbol, 19.f, Color)
		]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
		[
			SNew(STextBlock).Text(Amount).Font(Heading(16, 30)).ColorAndOpacity(Ink())
		]);
}

TSharedRef<SWidget> SBFMainMenu::MakeProfile()
{
	return Clickable(FSimpleDelegate::CreateLambda([this]() { SelectTab(Tab_Career); }),
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
		[
			SNew(SBox).WidthOverride(42.f).HeightOverride(42.f)
			[
				BFRankEmblem::Make(TAttribute<int32>::CreateLambda([this]() { return Career ? Career->GetRank().Tier : 2; }), 42.f)
			]
		]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(11.f, 0.f, 0.f, 0.f)
		[
			SNew(SBox).WidthOverride(124.f)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(STextBlock).Text(LOCTEXT("ProfileName", "COMANDANTE")).Font(Heading(13, 80)).ColorAndOpacity(Ink())
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 4.f, 0.f, 0.f)
				[
					Progress(TAttribute<float>::CreateLambda([this]() { return Career && Career->IsPlaced() ? Career->GetRank().GetProgress(Career->Points) : Career ? static_cast<float>(Career->Placement) / UBFCareer::PlacementMatches : 0.f; }), 3.f, Accent())
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 3.f, 0.f, 0.f)
				[
					SNew(STextBlock).Text_Lambda([this]()
					{
						if (!Career)
						{
							return FText::GetEmpty();
						}
						return Career->IsPlaced() ? FText::Format(LOCTEXT("ProfileRank", "{0} · {1} PUNTI"), Career->GetRank().GetFullName(), Grouped(Career->Points))
							: FText::Format(LOCTEXT("ProfilePlacing", "PIAZZAMENTO {0}/{1}"), Career->Placement, UBFCareer::PlacementMatches);
					}).Font(Caption(8, 60)).ColorAndOpacity(Muted())
				]
			]
		]);
}

// ---------------------------------------------------------------------------------------------
// GIOCA
// ---------------------------------------------------------------------------------------------
TSharedRef<SWidget> SBFMainMenu::MakePlayPage()
{
	const FMargin Gap(0.f, BFMainMenu::TileGap, 0.f, 0.f);
	auto Fits = [this](int32 Tile)
	{
		return TAttribute<EVisibility>::CreateLambda([this, Tile]() { return Tile < GetRoomForTiles() ? EVisibility::Visible : EVisibility::Collapsed; });
	};
	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()
		[
			MakeDeployCard()
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(Gap)
		[
			SNew(SBox).Visibility(Fits(0))
			[
				MakeNewsTile()
			]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(Gap)
		[
			SNew(SBox).Visibility(Fits(1))
			[
				MakePassTile()
			]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(Gap)
		[
			SNew(SBox).Visibility(Fits(2))
			[
				MakeChallengesTile()
			]
		];
}

TSharedRef<SWidget> SBFMainMenu::MakeDeployCard()
{
	const TSharedRef<SWidget> Map = SNew(SBox).HeightOverride(BFMainMenu::MapHeight)
		[
			SNew(SBFCut)
			.Cut(18.f)
			.Picture(&MapPicture)
			.Shade({ 0.60f, 0.14f, 0.10f, 0.58f, 0.93f })
			.Outline(Line())
			.Padding(FMargin(20.f, 14.f, 16.f, 14.f))
			[
				SNew(SOverlay)
				+ SOverlay::Slot().VAlign(VAlign_Top)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 8.f, 0.f)
					[
						IconImage("ico_target", 16.f, Accent())
					]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
					[
						ShadowText(TAttribute<FText>::CreateLambda([this]()
						{
							return FText::Format(LOCTEXT("ModeLine", "{0}  ·  {1}"), BFMatch::ModeName(Mode), GetRules().Describe());
						}), Caption(11, 150), Ink())
					]
				]
				+ SOverlay::Slot().VAlign(VAlign_Bottom)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()
					[
						ShadowText(TAttribute<FText>::CreateLambda([this]() { return BFMainMenu::Maps()[MapIndex].Name; }), Heading(26, 30), Ink())
					]
					+ SVerticalBox::Slot().AutoHeight()
					[
						ShadowText(TAttribute<FText>::CreateLambda([this]() { return GetMatchText(); }), Body(12), Hex(0xC3CED8))
					]
				]
				// another map
				+ SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Top)
				[
					Clickable(FSimpleDelegate::CreateLambda([this]() { SelectMap((MapIndex + 1) % BFMainMenu::Maps().Num()); }),
						SNew(SBFCut).Cut(7.f).Fill(Hex(0x0B1620, 0.62f)).HoverFill(Hex(0x17303F, 0.97f)).Outline(Line()).Padding(FMargin(11.f, 5.f, 8.f, 5.f))
						[
							SNew(SHorizontalBox)
							+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
							[
								SNew(STextBlock).Text(LOCTEXT("OtherMap", "CAMBIA MAPPA")).Font(Caption(9, 110)).ColorAndOpacity(Ink())
							]
							+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(6.f, 0.f, 0.f, 0.f)
							[
								IconImage("ico_chevron", 11.f, Accent())
							]
						])
				]
				// the real floor plan of the house (walls, windows, doors), with the way in
				+ SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Bottom)
				[
					SNew(SBox).WidthOverride(92.f).HeightOverride(92.f)
					[
						SNew(SOverlay)
						+ SOverlay::Slot()
						[
							SNew(SImage).Image_Lambda([this]() { return Icon(BFMainMenu::Maps()[MapIndex].Plan); }).ColorAndOpacity(Hex(0xEEF3F7, 0.86f))
						]
						+ SOverlay::Slot()
						[
							SNew(SImage).Image_Lambda([this]() { return Icon(BFMainMenu::Maps()[MapIndex].Entry); }).ColorAndOpacity(Accent())
						]
					]
				]
			]
		];

	const TSharedRef<SWidget> Label = SNew(SBox).HeightOverride(78.f).VAlign(VAlign_Center)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
			[
				SNew(STextBlock).Text(LOCTEXT("Deploy", "SCHIERATI")).Font(Heading(36, 60)).ColorAndOpacity(OnAccent())
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 14.f, 0.f)
			[
				KeyCap(LOCTEXT("KeyEnter", "INVIO"), true)
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				IconImage("ico_arrow", 34.f, OnAccent())
			]
		];

	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 6.f)
		[
			MakeModeGrid()
		]
		+ SVerticalBox::Slot().AutoHeight()
		[
			Map
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 6.f, 0.f, 0.f)
		[
			MakeModePanel()
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 6.f, 0.f, 0.f)
		[
			CutButton(18.f, true, FSimpleDelegate::CreateLambda([this]() { OnDeploy.ExecuteIfBound(); }), Label, FMargin(22.f, 0.f, 24.f, 0.f))
		];
}

TSharedRef<SWidget> SBFMainMenu::MakeSideCard(EBFSide Which)
{
	const bool bAttack = Which == EBFSide::Attack;
	auto IfChosen = [this, Which](const FLinearColor& Yes, const FLinearColor& No)
	{
		return TAttribute<FLinearColor>::CreateLambda([this, Which, Yes, No]() { return Side == Which ? Yes : No; });
	};
	auto TextIfChosen = [this, Which](const FLinearColor& Yes, const FLinearColor& No)
	{
		return TAttribute<FSlateColor>::CreateLambda([this, Which, Yes, No]() { return FSlateColor(Side == Which ? Yes : No); });
	};
	return Clickable(FSimpleDelegate::CreateLambda([this, Which]() { SelectSide(Which); }),
		SNew(SBox).HeightOverride(62.f)
		[
			SNew(SBFCut)
			.Cut(12.f)
			.Fill(IfChosen(Hex(0x14344A, 0.97f), Panel()))
			.HoverFill(Hex(0x17303F, 0.97f))
			.Outline(IfChosen(Hex(0x45B6F5, 0.75f), Line()))
			.Rail(IfChosen(Accent(), FLinearColor::Transparent))
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(18.f, 0.f, 13.f, 0.f)
				[
					IconImage(bAttack ? "side_attack" : "role_defense", 28.f, TextIfChosen(Accent(), Muted()))
				]
				+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()
					[
						SNew(STextBlock).Text(BFMatch::SideName(Which)).Font(Heading(17, 90)).ColorAndOpacity(TextIfChosen(Ink(), Hex(0xC3CED8)))
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 1.f, 0.f, 0.f)
					[
						SNew(STextBlock).Text(bAttack ? LOCTEXT("AttackHas", "2 DRONI") : LOCTEXT("DefenseHas", "6 TELECAMERE"))
						.Font(Caption(10, 130)).ColorAndOpacity(TextIfChosen(Hex(0xCFE2F0), Muted()))
					]
				]
			]
		]);
}

TSharedRef<SWidget> SBFMainMenu::MakeNewsTile()
{
	using namespace BFMainMenu;
	const TAttribute<FLinearColor> Fade = TAttribute<FLinearColor>::CreateLambda([this]()
	{
		return FLinearColor(1.f, 1.f, 1.f, FMath::Clamp(NewsTime / NewsFadeSeconds, 0.f, 1.f));
	});
	TSharedRef<SHorizontalBox> Dots = SNew(SHorizontalBox);
	for (int32 Index = 0; Index < NewsItems().Num(); ++Index)
	{
		Dots->AddSlot().AutoWidth().Padding(4.f, 0.f, 0.f, 0.f)
		[
			Clickable(FSimpleDelegate::CreateLambda([this, Index]() { ShowNews(Index); }),
				SNew(SBox).WidthOverride(26.f).HeightOverride(16.f).VAlign(VAlign_Center)
				[
					// the bar of the item on show fills up until the next one comes
					Progress(TAttribute<float>::CreateLambda([this, Index]() { return News == Index ? NewsTime / NewsSeconds : 0.f; }), 4.f, Accent())
				])
		];
	}

	const TSharedRef<SWidget> Tile = SNew(SBox).HeightOverride(NewsHeight)
		[
			SNew(SBFCut)
			.Cut(14.f)
			.Fill(Panel())
			.Picture_Lambda([this]() -> const FSlateBrush* { return &NewsPictures[News]; })
			.PictureTint(Fade)
			.Shade({ 0.42f, 0.12f, 0.50f, 0.90f })
			.Outline(Line())
			.HoverOutline(LineStrong())
			.Padding(FMargin(20.f, 14.f, 16.f, 14.f))
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth()
					[
						Chip(TAttribute<FText>::CreateLambda([this]() { return NewsItems()[News].Kind; }), Hex(0x070B0F, 0.88f), AccentHover())
					]
					+ SHorizontalBox::Slot().FillWidth(1.f)
					[
						SNew(SSpacer)
					]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
					[
						Dots
					]
				]
				+ SVerticalBox::Slot().FillHeight(1.f)
				[
					SNew(SSpacer)
				]
				+ SVerticalBox::Slot().AutoHeight()
				[
					ShadowText(TAttribute<FText>::CreateLambda([this]() { return NewsItems()[News].Title; }), Heading(21, 30), Ink())
				]
				+ SVerticalBox::Slot().AutoHeight()
				[
					ShadowText(TAttribute<FText>::CreateLambda([this]() { return NewsItems()[News].Detail; }), Body(12), Hex(0xC3CED8))
				]
			]
		];

	return Clickable(FSimpleDelegate::CreateLambda([this]()
	{
		const FText& Answer = NewsItems()[News].Answer;
		if (Answer.IsEmpty())
		{
			SelectTab(Tab_Operators);
		}
		else
		{
			ShowToast(Answer);
		}
	}), Tile);
}

TSharedRef<SWidget> SBFMainMenu::MakePassTile()
{
	return Clickable(FSimpleDelegate::CreateLambda([this]() { SelectTab(Tab_Pass); }),
		SNew(SBFCut)
		.Cut(14.f)
		.Fill(Panel())
		.HoverFill(PanelHover())
		.Outline(Line())
		.HoverOutline(LineStrong())
		.Padding(FMargin(20.f, 14.f, 20.f, 14.f))
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 8.f, 0.f)
					[
						IconImage("ico_tag", 17.f, Accent())
					]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
					[
						SNew(STextBlock).Text(LOCTEXT("PassTitle", "PASS DI SERVIZIO  ·  STAGIONE 1")).Font(Caption(11, 130)).ColorAndOpacity(Muted())
					]
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 3.f, 0.f, 7.f)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Bottom)
					[
						SNew(STextBlock).Text(LOCTEXT("PassGrade", "GRADO 14")).Font(Heading(21, 30)).ColorAndOpacity(Ink())
					]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Bottom).Padding(8.f, 0.f, 0.f, 4.f)
					[
						SNew(STextBlock).Text(LOCTEXT("PassOf", "SU 100")).Font(Caption(11, 80)).ColorAndOpacity(Faint())
					]
				]
				+ SVerticalBox::Slot().AutoHeight()
				[
					Segments(0.62f, 10, 5.f, Accent())
				]
			]
			// the next reward: a swatch of the camouflage itself
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(22.f, 0.f, 0.f, 0.f)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
				[
					SNew(SBox).WidthOverride(92.f).HeightOverride(56.f)
					[
						SNew(SBFCut).Cut(10.f).Picture(&CamoPicture).Outline(Hex(0xCFE6F7, 0.30f))
					]
				]
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 4.f, 0.f, 0.f)
				[
					SNew(STextBlock).Text(LOCTEXT("PassNext", "GRADO 15 · ARDESIA")).Font(Caption(8, 60)).ColorAndOpacity(Muted())
				]
			]
		]);
}

TSharedRef<SWidget> SBFMainMenu::MakeChallengesTile()
{
	return SNew(SBFCut)
		.Cut(14.f)
		.Fill(Panel())
		.Outline(Line())
		.Padding(FMargin(20.f, 14.f, 20.f, 8.f))
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 6.f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
				[
					SNew(STextBlock).Text(LOCTEXT("Challenges", "SFIDE DEL GIORNO")).Font(Caption(11, 130)).ColorAndOpacity(Muted())
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 6.f, 0.f)
				[
					IconImage("ico_clock", 14.f, Faint())
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[
					SNew(STextBlock).Text_Lambda([]() { return BFMainMenu::ResetCountdown(); }).Font(Mono(10)).ColorAndOpacity(Muted())
				]
			]
			+ SVerticalBox::Slot().AutoHeight()
			[
				MakeChallenge("role_breach", LOCTEXT("Challenge1", "Attraversa 5 porte senza correre"), 3, 5, 150)
			]
			+ SVerticalBox::Slot().AutoHeight()
			[
				MakeChallenge("ico_star", LOCTEXT("Challenge2", "Rompi 6 finestre"), 6, 6, 200)
			]
			+ SVerticalBox::Slot().AutoHeight()
			[
				MakeChallenge("role_recon", LOCTEXT("Challenge3", "Spegni le luci di entrambe le stanze"), 1, 2, 100)
			]
		];
}

TSharedRef<SWidget> SBFMainMenu::MakeChallenge(FName Symbol, const FText& Text, int32 Done, int32 Goal, int32 Reward)
{
	const bool bDone = Done >= Goal;
	return SNew(SBox).HeightOverride(37.f)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().FillHeight(1.f).VAlign(VAlign_Center)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 10.f, 0.f)
				[
					IconImage(bDone ? FName("ico_check") : Symbol, 16.f, bDone ? Ready() : Muted())
				]
				+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
				[
					SNew(STextBlock).Text(Text).Font(Body(11)).ColorAndOpacity(bDone ? Muted() : Ink()).OverflowPolicy(ETextOverflowPolicy::Ellipsis)
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(12.f, 0.f, 0.f, 0.f)
				[
					SNew(STextBlock)
					.Text(bDone ? LOCTEXT("ChallengeDone", "FATTA") : FText::Format(LOCTEXT("ChallengeCount", "{0}/{1}"), Done, Goal))
					.Font(Caption(11, 60))
					.ColorAndOpacity(bDone ? Ready() : Ink())
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(14.f, 0.f, 0.f, 0.f)
				[
					SNew(SBox).WidthOverride(48.f).HAlign(HAlign_Right)
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 5.f, 0.f)
						[
							IconImage("ico_merit", 13.f, bDone ? Faint() : Accent())
						]
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
						[
							SNew(STextBlock).Text(FText::AsNumber(Reward)).Font(Caption(11, 40)).ColorAndOpacity(bDone ? Faint() : Ink())
						]
					]
				]
			]
			+ SVerticalBox::Slot().AutoHeight()
			[
				Progress(static_cast<float>(Done) / FMath::Max(1, Goal), 2.f, bDone ? Hex(0x6FD69B, 0.55f) : Accent())
			]
		];
}

// ---------------------------------------------------------------------------------------------
// OPERATORI
// ---------------------------------------------------------------------------------------------
TSharedRef<SWidget> SBFMainMenu::MakeOperatorsPage()
{
	TSharedRef<SVerticalBox> Column = SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()
		[
			ShadowText(LOCTEXT("OperatorsTitle", "SQUADRA VENTI"), Heading(34, 40), Ink())
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 14.f)
		[
			ShadowText(LOCTEXT("OperatorsText", "Cinque operatori, ognuno con il nome di un vento"), Body(12), Hex(0xB4C1CD))
		];
	for (int32 Index = 0; Index < Members.Num(); ++Index)
	{
		Column->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 6.f)
		[
			MakeRosterRow(Index)
		];
	}
	if (Members.Num() > 0)
	{
		Column->AddSlot().AutoHeight().Padding(0.f, 8.f, 0.f, 0.f)
		[
			MakeOperatorCard()
		];
	}
	return Column;
}

TSharedRef<SWidget> SBFMainMenu::MakeRosterRow(int32 Index)
{
	const FMember& Member = Members[Index];
	auto IfSelected = [this, Index](const FLinearColor& Yes, const FLinearColor& No)
	{
		return TAttribute<FLinearColor>::CreateLambda([this, Index, Yes, No]() { return Selected == Index ? Yes : No; });
	};
	auto TextIfSelected = [this, Index](const FLinearColor& Yes, const FLinearColor& No)
	{
		return TAttribute<FSlateColor>::CreateLambda([this, Index, Yes, No]() { return FSlateColor(Selected == Index ? Yes : No); });
	};
	return Clickable(FSimpleDelegate::CreateLambda([this, Index]() { SelectOperator(Index); }),
		SNew(SBox).HeightOverride(68.f)
		[
			SNew(SBFCut)
			.Cut(12.f)
			.Fill(IfSelected(Hex(0x14344A, 0.97f), Panel()))
			.Outline(IfSelected(Hex(0x45B6F5, 0.75f), Line()))
			.Rail(IfSelected(Accent(), FLinearColor::Transparent))
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(9.f, 0.f, 0.f, 0.f)
				[
					SNew(SBox).WidthOverride(54.f).HeightOverride(54.f)
					[
						SNew(SBFCut).Cut(9.f).Picture(&Members[Index].Portrait).PictureTint(IfSelected(FLinearColor::White, FLinearColor(0.62f, 0.62f, 0.62f, 1.f)))
					]
				]
				+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center).Padding(16.f, 0.f, 0.f, 0.f)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()
					[
						SNew(STextBlock).Text(Member.Callsign).Font(Heading(17, 90)).ColorAndOpacity(Ink())
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 1.f, 0.f, 0.f)
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 7.f, 0.f)
						[
							IconImage(RoleIcon(Member.Role), 14.f, TextIfSelected(AccentHover(), Muted()))
						]
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
						[
							SNew(STextBlock).Text(Member.Role).Font(Caption(10, 130)).ColorAndOpacity(TextIfSelected(Hex(0xCFE2F0), Muted()))
						]
					]
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[
					SNew(STextBlock).Text(FText::Format(LOCTEXT("Level", "LV {0}"), Member.Level)).Font(Caption(11, 60)).ColorAndOpacity(TextIfSelected(Ink(), Muted()))
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(16.f, 0.f, 20.f, 0.f)
				[
					WindBadge(WindBearing(Member.Callsign), 32.f, TextIfSelected(Accent(), Faint()))
				]
			]
		]);
}

TSharedRef<SWidget> SBFMainMenu::MakeOperatorCard()
{
	using namespace BFMainMenu;
	auto Rating = [this](const FText& Label, int32 FProfile::* Value) -> TSharedRef<SWidget>
	{
		return SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				SNew(SBox).WidthOverride(112.f)
				[
					SNew(STextBlock).Text(Label).Font(Caption(10, 130)).ColorAndOpacity(Muted())
				]
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				SNew(SBox).WidthOverride(102.f)
				[
					Segments(TAttribute<float>::CreateLambda([this, Value]() { return (ProfileOf(Members[Selected].Callsign).*Value) / 3.f; }), 3, 6.f, Accent())
				]
			];
	};

	return SNew(SBFCut)
		.Cut(14.f)
		.Fill(Panel())
		.Outline(Line())
		.Padding(FMargin(20.f, 16.f, 20.f, 18.f))
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 14.f)
			[
				SNew(STextBlock)
				.Text_Lambda([this]() { return ProfileOf(Members[Selected].Callsign).Motto; })
				.Font(Strong(13))
				.ColorAndOpacity(Ink())
				.AutoWrapText(true)
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 8.f)
			[
				Rating(LOCTEXT("Protection", "PROTEZIONE"), &FProfile::Protection)
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 14.f)
			[
				Rating(LOCTEXT("Mobility", "MOBILITÀ"), &FProfile::Mobility)
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 12.f)
			[
				Solid(Line(), 0.f, 1.f)
			]
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(STextBlock).Text(LOCTEXT("Uniform", "DIVISA")).Font(Caption(10, 130)).ColorAndOpacity(Muted())
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 2.f, 0.f, 0.f)
			[
				SNew(STextBlock)
				.Text_Lambda([this]() { return ProfileOf(Members[Selected].Callsign).Uniform; })
				.Font(Body(12))
				.ColorAndOpacity(Hex(0xC3CED8))
				.AutoWrapText(true)
			]
		];
}

// ---------------------------------------------------------------------------------------------
// the sections still to come
// ---------------------------------------------------------------------------------------------
TSharedRef<SWidget> SBFMainMenu::MakeSoonPage()
{
	using namespace BFMainMenu;
	auto Section = [this]() -> const FSection& { return Sections()[FMath::Clamp<int32>(Tab, 0, Tab_Count - 1)]; };
	TSharedRef<SVerticalBox> Items = SNew(SVerticalBox);
	for (int32 Index = 0; Index < 3; ++Index)
	{
		Items->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 10.f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 12.f, 0.f)
			[
				IconImage("ico_chevron", 13.f, Accent())
			]
			+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
			[
				SNew(STextBlock)
				.Text_Lambda([Section, Index]() { return Section().Items.IsValidIndex(Index) ? Section().Items[Index] : FText::GetEmpty(); })
				.Font(Body(12))
				.ColorAndOpacity(Hex(0xC3CED8))
			]
		];
	}

	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 14.f)
		[
			ShadowText(TAttribute<FText>::CreateLambda([Section]() { return Section().Name; }), Heading(34, 40), Ink())
		]
		+ SVerticalBox::Slot().AutoHeight()
		[
			SNew(SBFCut)
			.Cut(18.f)
			.Fill(Panel())
			.Outline(Line())
			.Padding(FMargin(24.f, 22.f, 24.f, 20.f))
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 20.f, 18.f)
				[
					SNew(STextBlock)
					.Text_Lambda([Section]() { return Section().Promise; })
					.Font(Strong(14))
					.ColorAndOpacity(Ink())
					.AutoWrapText(true)
				]
				+ SVerticalBox::Slot().AutoHeight()
				[
					Items
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 6.f, 0.f, 14.f)
				[
					Solid(Line(), 0.f, 1.f)
				]
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 9.f, 0.f)
					[
						IconImage("ico_lock", 15.f, Muted())
					]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
					[
						SNew(STextBlock).Text_Lambda([Section]() { return Section().Milestone; }).Font(Caption(10, 120)).ColorAndOpacity(Muted())
					]
				]
			]
		];
}

// ---------------------------------------------------------------------------------------------
// GIOCA: the kinds of match, what each lets the player choose, and the rank
// ---------------------------------------------------------------------------------------------
const TArray<EBFMode>& SBFMainMenu::GetModes()
{
	static const TArray<EBFMode> Modes = { EBFMode::Quick, EBFMode::Unranked, EBFMode::Ranked, EBFMode::Arcade, EBFMode::Training, EBFMode::Custom };
	return Modes;
}

TSharedRef<SWidget> SBFMainMenu::MakeModeGrid()
{
	const TArray<EBFMode>& Modes = GetModes();
	TSharedRef<SVerticalBox> Grid = SNew(SVerticalBox);
	for (int32 Row = 0; Row * 2 + 1 < Modes.Num(); ++Row)
	{
		Grid->AddSlot().AutoHeight().Padding(0.f, Row > 0 ? 6.f : 0.f, 0.f, 0.f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f).Padding(0.f, 0.f, 3.f, 0.f)
			[
				MakeModeChip(Modes[Row * 2])
			]
			+ SHorizontalBox::Slot().FillWidth(1.f).Padding(3.f, 0.f, 0.f, 0.f)
			[
				MakeModeChip(Modes[Row * 2 + 1])
			]
		];
	}
	return Grid;
}

TSharedRef<SWidget> SBFMainMenu::MakeModeChip(EBFMode Which)
{
	auto IfChosen = [this, Which](const FLinearColor& Yes, const FLinearColor& No)
	{
		return TAttribute<FLinearColor>::CreateLambda([this, Which, Yes, No]() { return Mode == Which ? Yes : No; });
	};
	auto TextIfChosen = [this, Which](const FLinearColor& Yes, const FLinearColor& No)
	{
		return TAttribute<FSlateColor>::CreateLambda([this, Which, Yes, No]() { return FSlateColor(Mode == Which ? Yes : No); });
	};
	FName Symbol;
	switch (Which)
	{
	case EBFMode::Quick: Symbol = "mode_quick"; break;
	case EBFMode::Unranked: Symbol = "mode_unranked"; break;
	case EBFMode::Ranked: Symbol = "ico_star"; break;
	case EBFMode::Arcade: Symbol = "mode_arcade"; break;
	case EBFMode::Training: Symbol = "mode_training"; break;
	default: Symbol = "mode_custom"; break;
	}
	return Clickable(FSimpleDelegate::CreateLambda([this, Which]() { SelectMode(Which); }),
		SNew(SBox).HeightOverride(36.f)
		[
			SNew(SBFCut)
			.Cut(9.f)
			.Fill(IfChosen(Hex(0x14344A, 0.97f), Panel()))
			.HoverFill(Hex(0x17303F, 0.97f))
			.Outline(IfChosen(Hex(0x45B6F5, 0.75f), Line()))
			.Rail(IfChosen(Accent(), FLinearColor::Transparent))
			.Padding(FMargin(15.f, 0.f, 10.f, 0.f))
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 10.f, 0.f)
				[
					IconImage(Symbol, 16.f, TextIfChosen(Accent(), Muted()))
				]
				+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
				[
					SNew(STextBlock).Text(BFMatch::ModeName(Which)).Font(Heading(14, 80)).ColorAndOpacity(TextIfChosen(Ink(), Hex(0xC3CED8)))
				]
			]
		]);
}

TSharedRef<SWidget> SBFMainMenu::MakeModePanel()
{
	const FMargin Next(0.f, 4.f, 0.f, 0.f);
	auto Sides = [this]()
	{
		return SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f).Padding(0.f, 0.f, 3.f, 0.f)
			[
				MakeSideCard(EBFSide::Attack)
			]
			+ SHorizontalBox::Slot().FillWidth(1.f).Padding(3.f, 0.f, 0.f, 0.f)
			[
				MakeSideCard(EBFSide::Defense)
			];
	};
	// in the order of GetModes
	return SNew(SWidgetSwitcher)
		.WidgetIndex_Lambda([this]() { return FMath::Max(0, GetModes().IndexOfByKey(Mode)); })
		// VELOCE: the objective and the side
		+ SWidgetSwitcher::Slot()
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()
			[
				MakeChoiceRow(EChoice::Goal)
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 6.f, 0.f, 0.f)
			[
				Sides()
			]
		]
		// NON CLASSIFICATA: the rules of the ranked match, nothing at stake
		+ SWidgetSwitcher::Slot()
		[
			MakeUnrankedCard()
		]
		// CLASSIFICATA: the rank
		+ SWidgetSwitcher::Slot()
		[
			MakeRankCard()
		]
		// ARCADE: four ways to play, two by two
		+ SWidgetSwitcher::Slot()
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.f).Padding(0.f, 0.f, 3.f, 0.f)
				[
					MakeArcadeCard(0)
				]
				+ SHorizontalBox::Slot().FillWidth(1.f).Padding(3.f, 0.f, 0.f, 0.f)
				[
					MakeArcadeCard(3)
				]
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 6.f, 0.f, 0.f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.f).Padding(0.f, 0.f, 3.f, 0.f)
				[
					MakeArcadeCard(1)
				]
				+ SHorizontalBox::Slot().FillWidth(1.f).Padding(3.f, 0.f, 0.f, 0.f)
				[
					MakeArcadeCard(2)
				]
			]
		]
		// ALLENAMENTO: against the bots, round after round
		+ SWidgetSwitcher::Slot()
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()
			[
				MakeChoiceRow(EChoice::Goal)
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(Next)
			[
				MakeChoiceRow(EChoice::Teams)
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(Next)
			[
				MakeChoiceRow(EChoice::Bots)
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 6.f, 0.f, 0.f)
			[
				Sides()
			]
		]
		// PERSONALIZZATA: every rule
		+ SWidgetSwitcher::Slot()
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()
			[
				MakeChoiceRow(EChoice::Goal)
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(Next)
			[
				MakeChoiceRow(EChoice::Teams)
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(Next)
			[
				MakeChoiceRow(EChoice::Side)
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(Next)
			[
				MakeChoiceRow(EChoice::Rounds)
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(Next)
			[
				MakeChoiceRow(EChoice::Time)
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(Next)
			[
				MakeChoiceRow(EChoice::Bots)
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(Next)
			[
				MakeChoiceRow(EChoice::FriendlyFire)
			]
		];
}

TSharedRef<SWidget> SBFMainMenu::MakeChoiceRow(EChoice Choice)
{
	// the arrows and the value itself move the choice; the value sits between the arrows, always in the same place
	auto Step = [this, Choice](int32 Delta, const TSharedRef<SWidget>& Content)
	{
		return Clickable(FSimpleDelegate::CreateLambda([this, Choice, Delta]() { StepChoice(Choice, Delta); }), Content);
	};
	auto Arrow = [](FName Symbol)
	{
		return SNew(SBox).WidthOverride(30.f).HeightOverride(32.f).HAlign(HAlign_Center).VAlign(VAlign_Center)
			[
				IconImage(Symbol, 12.f, Hex(0x8FB8D3))
			];
	};
	return SNew(SBox).HeightOverride(32.f)
		[
			SNew(SBFCut)
			.Cut(8.f)
			.Fill(Panel())
			.Outline(Line())
			.Padding(FMargin(16.f, 0.f, 2.f, 0.f))
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
				[
					SNew(STextBlock).Text(GetChoiceName(Choice)).Font(Caption(10, 140)).ColorAndOpacity(Muted())
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[
					Step(-1, Arrow("ico_chevron_left"))
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[
					Step(1, SNew(SBox).WidthOverride(170.f).HeightOverride(32.f).HAlign(HAlign_Center).VAlign(VAlign_Center)
						[
							SNew(STextBlock).Text_Lambda([this, Choice]() { return GetChoiceValue(Choice); }).Font(Heading(14, 70)).ColorAndOpacity(Ink())
						])
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[
					Step(1, Arrow("ico_chevron"))
				]
			]
		];
}

TSharedRef<SWidget> SBFMainMenu::MakeArcadeCard(int32 Kind)
{
	auto IfChosen = [this, Kind](const FLinearColor& Yes, const FLinearColor& No)
	{
		return TAttribute<FLinearColor>::CreateLambda([this, Kind, Yes, No]() { return Choices[static_cast<int32>(EBFMode::Arcade)].ArcadeKind == Kind ? Yes : No; });
	};
	auto TextIfChosen = [this, Kind](const FLinearColor& Yes, const FLinearColor& No)
	{
		return TAttribute<FSlateColor>::CreateLambda([this, Kind, Yes, No]()
		{
			return FSlateColor(Choices[static_cast<int32>(EBFMode::Arcade)].ArcadeKind == Kind ? Yes : No);
		});
	};
	const FText Name = Kind == 0 ? LOCTEXT("ArcadeKills", "DEATHMATCH") : Kind == 1 ? LOCTEXT("ArcadeDuel", "1 CONTRO 1") : Kind == 2 ? LOCTEXT("ArcadeThree", "3 CONTRO 3")
		: LOCTEXT("ArcadeHeads", "SOLO TESTA");
	const FText Note = Kind == 0 ? LOCTEXT("ArcadeKillsNote", "75 ELIMINAZIONI") : Kind == 1 ? LOCTEXT("ArcadeDuelNote", "CHI VINCE CAMBIA")
		: Kind == 2 ? LOCTEXT("ArcadeThreeNote", "PRIMI A 3 ROUND") : LOCTEXT("ArcadeHeadsNote", "50 ELIMINAZIONI");
	return Clickable(FSimpleDelegate::CreateLambda([this, Kind]() { SelectArcade(Kind); }),
		SNew(SBox).HeightOverride(62.f)
		[
			SNew(SBFCut)
			.Cut(12.f)
			.Fill(IfChosen(Hex(0x14344A, 0.97f), Panel()))
			.HoverFill(Hex(0x17303F, 0.97f))
			.Outline(IfChosen(Hex(0x45B6F5, 0.75f), Line()))
			.Rail(IfChosen(Accent(), FLinearColor::Transparent))
			.Padding(FMargin(16.f, 0.f, 8.f, 0.f))
			[
				SNew(SBox).VAlign(VAlign_Center)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()
					[
						SNew(STextBlock).Text(Name).Font(Heading(16, 80)).ColorAndOpacity(TextIfChosen(Ink(), Hex(0xC3CED8)))
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 1.f, 0.f, 0.f)
					[
						SNew(STextBlock).Text(Note).Font(Caption(9, 110)).ColorAndOpacity(TextIfChosen(Hex(0xCFE2F0), Muted()))
					]
				]
			]
		]);
}

TSharedRef<SWidget> SBFMainMenu::MakeUnrankedCard()
{
	return SNew(SBox).HeightOverride(62.f)
		[
			SNew(SBFCut)
			.Cut(12.f)
			.Fill(Hex(0x14344A, 0.97f))
			.Outline(Hex(0x45B6F5, 0.75f))
			.Rail(Accent())
			.Padding(FMargin(18.f, 0.f, 18.f, 0.f))
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 14.f, 0.f)
				[
					IconImage("mode_unranked", 28.f, Accent())
				]
				+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()
					[
						SNew(STextBlock).Text(LOCTEXT("UnrankedTitle", "LE REGOLE DELLA CLASSIFICATA")).Font(Heading(17, 90)).ColorAndOpacity(Ink())
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 1.f, 0.f, 0.f)
					[
						SNew(STextBlock).Text(LOCTEXT("UnrankedLine", "SENZA PUNTI  ·  LATO SORTEGGIATO  ·  FUOCO AMICO")).Font(Caption(10, 130)).ColorAndOpacity(Hex(0xCFE2F0))
					]
				]
			]
		];
}

TSharedRef<SWidget> SBFMainMenu::MakeRankCard()
{
	return Clickable(FSimpleDelegate::CreateLambda([this]() { SelectTab(Tab_Career); }),
		SNew(SBox).HeightOverride(62.f)
		[
			SNew(SBFCut)
			.Cut(12.f)
			.Fill(Hex(0x14344A, 0.97f))
			.HoverFill(Hex(0x17303F, 0.97f))
			.Outline(Hex(0x45B6F5, 0.75f))
			.Rail(Accent())
			.Padding(FMargin(10.f, 0.f, 18.f, 0.f))
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 12.f, 0.f)
				[
					BFRankEmblem::Make(TAttribute<int32>::CreateLambda([this]() { return Career ? Career->GetRank().Tier : 2; }), 50.f)
				]
				+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()
					[
						SNew(STextBlock).Text_Lambda([this]()
						{
							return !Career || !Career->IsPlaced() ? LOCTEXT("RankPlacing", "PIAZZAMENTO") : Career->GetRank().GetFullName();
						}).Font(Heading(18, 80)).ColorAndOpacity(Ink())
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 1.f, 0.f, 4.f)
					[
						SNew(STextBlock).Text_Lambda([this]()
						{
							if (!Career)
							{
								return FText::GetEmpty();
							}
							return Career->IsPlaced()
								? FText::Format(LOCTEXT("RankLine", "{0} PUNTI · STAGIONE {1} · LATO SORTEGGIATO"), Grouped(Career->Points), Career->Season)
								: FText::Format(LOCTEXT("PlacingLine", "PARTITA {0} DI {1} · I PUNTI CONTANO DOPPIO"), Career->Placement + 1, UBFCareer::PlacementMatches);
						}).Font(Caption(9, 110)).ColorAndOpacity(Hex(0xCFE2F0))
					]
					+ SVerticalBox::Slot().AutoHeight()
					[
						Progress(TAttribute<float>::CreateLambda([this]()
						{
							return !Career ? 0.f : Career->IsPlaced() ? Career->GetRank().GetProgress(Career->Points)
								: static_cast<float>(Career->Placement) / UBFCareer::PlacementMatches;
						}), 3.f, Accent())
					]
				]
			]
		]);
}

// ---------------------------------------------------------------------------------------------
// CARRIERA
// ---------------------------------------------------------------------------------------------
TSharedRef<SWidget> SBFMainMenu::MakeCareerFigure(const FText& Label, TAttribute<FText> Value)
{
	return SNew(SBFCut)
		.Cut(8.f)
		.Fill(Raised())
		.Padding(FMargin(12.f, 8.f, 10.f, 9.f))
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(STextBlock).Text(Value).Font(Heading(22, 20)).ColorAndOpacity(Ink())
			]
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(STextBlock).Text(Label).Font(Caption(8, 120)).ColorAndOpacity(Muted())
			]
		];
}

TSharedRef<SWidget> SBFMainMenu::MakeCareerPage()
{
	const FMargin Gap(0.f, BFMainMenu::TileGap, 0.f, 0.f);
	auto Figure = [this](const FText& Label, TFunction<FText(const UBFCareer&)> Read)
	{
		return MakeCareerFigure(Label, TAttribute<FText>::CreateLambda([this, Read]() { return Career ? Read(*Career) : FText::GetEmpty(); }));
	};
	auto Percent = [](int32 Part, int32 Whole)
	{
		return Whole > 0 ? FText::FromString(FString::Printf(TEXT("%d%%"), FMath::RoundToInt32(100.f * Part / Whole))) : INVTEXT("—");
	};

	// the rank, large
	const TSharedRef<SWidget> Rank = SNew(SBFCut)
		.Cut(18.f)
		.Fill(Panel())
		.Outline(Line())
		.Rail(Accent())
		.Padding(FMargin(18.f, 16.f, 20.f, 16.f))
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 18.f, 0.f)
			[
				BFRankEmblem::Make(TAttribute<int32>::CreateLambda([this]() { return Career ? Career->GetRank().Tier : 2; }), 104.f)
			]
			+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(STextBlock).Text_Lambda([this]() { return Career ? FText::Format(LOCTEXT("Season", "CLASSIFICATA · STAGIONE {0}"), Career->Season) : FText::GetEmpty(); })
					.Font(Caption(10, 140)).ColorAndOpacity(Accent())
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 2.f, 0.f, 0.f)
				[
					SNew(STextBlock).Text_Lambda([this]() { return !Career || !Career->IsPlaced() ? LOCTEXT("CareerPlacing", "PIAZZAMENTO") : Career->GetRank().GetFullName(); })
					.Font(Heading(30, 60)).ColorAndOpacity(Ink())
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 2.f, 0.f, 8.f)
				[
					SNew(STextBlock).Text_Lambda([this]()
					{
						if (!Career)
						{
							return FText::GetEmpty();
						}
						if (!Career->IsPlaced())
						{
							return FText::Format(LOCTEXT("CareerPlacingLine", "{0} DI {1} PARTITE GIOCATE · POI IL GRADO"), Career->Placement, UBFCareer::PlacementMatches);
						}
						const FBFRank Now = Career->GetRank();
						return Now.Next < 0 ? FText::Format(LOCTEXT("CareerTop", "{0} PUNTI · GRADO MASSIMO"), Grouped(Career->Points))
							: FText::Format(LOCTEXT("CareerNext", "{0} PUNTI · {1} AL PROSSIMO GRADO"), Grouped(Career->Points), Grouped(Now.Next - Career->Points));
					}).Font(Caption(10, 110)).ColorAndOpacity(Hex(0xC3CED8))
				]
				+ SVerticalBox::Slot().AutoHeight()
				[
					Progress(TAttribute<float>::CreateLambda([this]()
					{
						return !Career ? 0.f : Career->IsPlaced() ? Career->GetRank().GetProgress(Career->Points)
							: static_cast<float>(Career->Placement) / UBFCareer::PlacementMatches;
					}), 4.f, Accent())
				]
			]
		];

	// the figures
	TSharedRef<SGridPanel> Grid = SNew(SGridPanel).FillColumn(0, 1.f).FillColumn(1, 1.f).FillColumn(2, 1.f);
	struct FFigure
	{
		FText Label;
		TFunction<FText(const UBFCareer&)> Read;
	};
	static const FNumberFormattingOptions TwoDigits = FNumberFormattingOptions().SetMinimumFractionalDigits(2).SetMaximumFractionalDigits(2);
	const TArray<FFigure> Figures = {
		{ LOCTEXT("Wins", "VITTORIE"), [](const UBFCareer& C) { return FText::AsNumber(C.Wins); } },
		{ LOCTEXT("Losses", "SCONFITTE"), [](const UBFCareer& C) { return FText::AsNumber(C.Losses); } },
		{ LOCTEXT("WinRate", "% VITTORIE"), [Percent](const UBFCareer& C) { return Percent(C.Wins, C.Wins + C.Losses); } },
		{ LOCTEXT("KillDeath", "UCCISIONI / MORTI"), [](const UBFCareer& C) { return C.Deaths > 0 ? FText::AsNumber(static_cast<float>(C.Kills) / C.Deaths, &TwoDigits) : FText::AsNumber(C.Kills); } },
		{ LOCTEXT("Rounds", "ROUND VINTI"), [Percent](const UBFCareer& C) { return Percent(C.RoundsWon, C.RoundsWon + C.RoundsLost); } },
		{ LOCTEXT("Best", "MIGLIOR PUNTEGGIO"), [](const UBFCareer& C) { return Grouped(C.BestPoints); } } };
	for (int32 Index = 0; Index < Figures.Num(); ++Index)
	{
		Grid->AddSlot(Index % 3, Index / 3).Padding(Index % 3 == 0 ? 0.f : 3.f, Index / 3 == 0 ? 0.f : 6.f, Index % 3 == 2 ? 0.f : 3.f, 0.f)
		[
			Figure(Figures[Index].Label, Figures[Index].Read)
		];
	}

	// the last matches
	TSharedRef<SVerticalBox> Recent = SNew(SVerticalBox);
	for (int32 Index = 0; Index < 5; ++Index)
	{
		auto Match = [this, Index]() -> const FBFCareerMatch* { return Career && Career->Recent.IsValidIndex(Index) ? &Career->Recent[Index] : nullptr; };
		Recent->AddSlot().AutoHeight().Padding(0.f, Index == 0 ? 0.f : 4.f, 0.f, 0.f)
		[
			SNew(SBox).HeightOverride(30.f).Visibility_Lambda([Match]() { return Match() ? EVisibility::Visible : EVisibility::Collapsed; })
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 10.f, 0.f)
				[
					SNew(SBox).WidthOverride(96.f)
					[
						SNew(SBFCut).Cut(6.f)
						.Fill_Lambda([Match]() { return Match() && Match()->bWon ? Accent() : Hex(0x5A2020); })
						.Padding(FMargin(8.f, 3.f))
						[
							SNew(STextBlock).Text_Lambda([Match]()
							{
								return !Match() ? FText::GetEmpty() : Match()->bAbandoned ? LOCTEXT("Left", "ABBANDONO") : Match()->bWon ? LOCTEXT("Won", "VITTORIA") : LOCTEXT("Lost", "SCONFITTA");
							}).Font(Caption(9, 110)).ColorAndOpacity_Lambda([Match]() { return FSlateColor(Match() && Match()->bWon ? OnAccent() : Ink()); })
						]
					]
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 14.f, 0.f)
				[
					SNew(STextBlock).Text_Lambda([Match]() { return Match() ? FText::Format(LOCTEXT("MatchScore", "{0} – {1}"), Match()->MyRounds, Match()->TheirRounds) : FText::GetEmpty(); })
					.Font(Heading(16, 20)).ColorAndOpacity(Ink())
				]
				+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
				[
					SNew(STextBlock).Text_Lambda([Match]() { return Match() ? FText::Format(LOCTEXT("MatchKills", "{0} UCC. · {1} MORTI"), Match()->Kills, Match()->Deaths) : FText::GetEmpty(); })
					.Font(Caption(9, 100)).ColorAndOpacity(Muted())
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[
					SNew(STextBlock).Text_Lambda([Match]()
					{
						return !Match() ? FText::GetEmpty() : FText::FromString(Match()->Change >= 0 ? FString::Printf(TEXT("+%d"), Match()->Change) : FString::Printf(TEXT("\u2212%d"), -Match()->Change));
					}).Font(Heading(17, 0)).ColorAndOpacity_Lambda([Match]() { return FSlateColor(Match() && Match()->Change >= 0 ? Ready() : Alert()); })
				]
			]
		];
	}
	Recent->AddSlot().AutoHeight()
	[
		SNew(STextBlock).Text(LOCTEXT("NoMatches", "Ancora nessuna partita classificata: la prima delle cinque di piazzamento ti aspetta."))
		.Font(Body(12)).ColorAndOpacity(Muted()).AutoWrapText(true)
		.Visibility_Lambda([this]() { return Career && Career->Recent.Num() > 0 ? EVisibility::Collapsed : EVisibility::Visible; })
	];

	// the ladder: the eight winds
	TSharedRef<SHorizontalBox> Ladder = SNew(SHorizontalBox);
	for (int32 Tier = 0; Tier < UBFCareer::TierCount; ++Tier)
	{
		Ladder->AddSlot().FillWidth(1.f).HAlign(HAlign_Center)
		[
			SNew(SBorder)
			.BorderImage(FStyleDefaults::GetNoBrush())
			.Padding(0.f)
			.ColorAndOpacity_Lambda([this, Tier]() { return FLinearColor(1.f, 1.f, 1.f, Career && Career->IsPlaced() && Career->GetRank().Tier == Tier ? 1.f : 0.45f); })
			[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
			[
				BFRankEmblem::Make(Tier, 40.f)
			]
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 3.f, 0.f, 0.f)
			[
				SNew(STextBlock).Text(UBFCareer::TierName(Tier)).Font(Caption(7, 60)).ColorAndOpacity(Hex(0xC3CED8))
			]
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
			[
				SNew(STextBlock).Text(Grouped(Tier * UBFCareer::PointsPerTier)).Font(Mono(8)).ColorAndOpacity(Muted())
			]
			]
		];
	}

	auto Tile = [](const FText& Title, const TSharedRef<SWidget>& Content)
	{
		return SNew(SBFCut)
			.Cut(14.f)
			.Fill(Panel())
			.Outline(Line())
			.Padding(FMargin(18.f, 12.f, 18.f, 14.f))
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 10.f)
				[
					SNew(STextBlock).Text(Title).Font(Caption(10, 140)).ColorAndOpacity(Muted())
				]
				+ SVerticalBox::Slot().AutoHeight()
				[
					Content
				]
			];
	};

	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 12.f)
		[
			ShadowText(LOCTEXT("CareerTitle", "CARRIERA"), Heading(34, 40), Ink())
		]
		+ SVerticalBox::Slot().AutoHeight()
		[
			Rank
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(Gap)
		[
			Tile(LOCTEXT("FiguresTitle", "NUMERI DELLA STAGIONE"), Grid)
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(Gap)
		[
			Tile(LOCTEXT("RecentTitle", "ULTIME PARTITE"), Recent)
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(Gap)
		[
			Tile(LOCTEXT("LadderTitle", "I GRADI: OTTO FORZE DEL VENTO"), Ladder)
		];
}

// ---------------------------------------------------------------------------------------------
// bottom bar and name plates
// ---------------------------------------------------------------------------------------------
TSharedRef<SWidget> SBFMainMenu::MakeBottomBar()
{
	using namespace BFMainMenu;
	const TAttribute<EVisibility> OnOperators = TAttribute<EVisibility>::CreateLambda([this]()
	{
		return Tab == Tab_Operators ? EVisibility::HitTestInvisible : EVisibility::Collapsed;
	});
	return SNew(SBox)
		.HeightOverride(BottomBarHeight)
		.Padding(FMargin(PageMargin, 0.f, 32.f, 0.f))
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				KeyHint({ LOCTEXT("HintEnter", "INVIO") }, LOCTEXT("ActDeploy", "SCHIERATI"))
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				SNew(SBox).Visibility(OnOperators)
				[
					KeyHint({ LOCTEXT("HintUp", "\u2191"), LOCTEXT("HintDown", "\u2193") }, LOCTEXT("ActOperator", "SCEGLI OPERATORE"))
				]
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				SNew(SBox).Visibility_Lambda([this]() { return Tab == Tab_Play ? EVisibility::HitTestInvisible : EVisibility::Collapsed; })
				[
					KeyHint({ LOCTEXT("HintUp", "\u2191"), LOCTEXT("HintDown", "\u2193") }, LOCTEXT("ActMode", "MODALITÀ"))
				]
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				SNew(SBox).Visibility_Lambda([this]() { return Tab == Tab_Play && ChoosesSide() ? EVisibility::HitTestInvisible : EVisibility::Collapsed; })
				[
					KeyHint({ LOCTEXT("HintLeft", "\u2190"), LOCTEXT("HintRight", "\u2192") }, LOCTEXT("ActSide", "ATTACCO O DIFESA"))
				]
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				KeyHint({ LOCTEXT("HintQ", "Q"), LOCTEXT("HintE", "E") }, LOCTEXT("ActSection", "CAMBIA SEZIONE"))
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				KeyHint({ LOCTEXT("HintO", "O") }, LOCTEXT("ActSettings", "IMPOSTAZIONI"))
			]
			+ SHorizontalBox::Slot().FillWidth(1.f)
			[
				SNew(SSpacer)
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				ShadowText(FText::Format(LOCTEXT("Build", "BREACHFALL {0}"), GameVersion()), Caption(10, 120), Hex(0x8494A2))
			]
		];
}

TSharedRef<SWidget> SBFMainMenu::MakePlates()
{
	TSharedRef<SCanvas> Canvas = SNew(SCanvas);
	for (int32 Index = 0; Index < Members.Num(); ++Index)
	{
		Canvas->AddSlot()
			.Position(TAttribute<FVector2D>::CreateLambda([this, Index]() { return Members[Index].PlatePosition; }))
			.Size(FVector2D(300.0, 90.0))
			.HAlign(HAlign_Center)
			.VAlign(VAlign_Bottom)
			[
				MakePlate(Index)
			];
	}
	return Canvas;
}

TSharedRef<SWidget> SBFMainMenu::MakePlate(int32 Index)
{
	const FMember& Member = Members[Index];
	// azure for the operator the player goes in with
	auto IfPlayers = [this, Index](const FLinearColor& Yes, const FLinearColor& No)
	{
		return TAttribute<FLinearColor>::CreateLambda([this, Index, Yes, No]() { return GetPlayersOperator() == Index ? Yes : No; });
	};
	auto TextIfPlayers = [this, Index](const FLinearColor& Yes, const FLinearColor& No)
	{
		return TAttribute<FSlateColor>::CreateLambda([this, Index, Yes, No]() { return FSlateColor(GetPlayersOperator() == Index ? Yes : No); });
	};

	return SNew(SBox)
		.Visibility_Lambda([this, Index]() { return Members[Index].bPlateVisible ? EVisibility::HitTestInvisible : EVisibility::Collapsed; })
		.HAlign(HAlign_Center)
		.VAlign(VAlign_Bottom)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(SBFCut)
				.Cut(10.f)
				.Fill(Hex(0x0A1016, 0.88f))
				.Outline(IfPlayers(Hex(0x45B6F5, 0.70f), Line()))
				.Rail(IfPlayers(Accent(), FLinearColor::Transparent))
				.Padding(FMargin(11.f, 6.f, 18.f, 7.f))
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 11.f, 0.f)
					[
						WindBadge(WindBearing(Member.Callsign), 32.f, TextIfPlayers(Accent(), Hex(0xC9D6E1)))
					]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight()
						[
							SNew(STextBlock).Text(Member.Callsign).Font(Heading(15, 110)).ColorAndOpacity(Ink())
						]
						+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 1.f, 0.f, 0.f)
						[
							SNew(SHorizontalBox)
							+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 5.f, 0.f)
							[
								IconImage(RoleIcon(Member.Role), 12.f, Muted())
							]
							+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
							[
								SNew(STextBlock).Text(FText::Format(LOCTEXT("PlateRole", "{0}  {1}"), Member.Role, Member.Level)).Font(Caption(9, 90)).ColorAndOpacity(Hex(0xB4C1CD))
							]
							+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(8.f, 0.f, 0.f, 0.f)
							[
								IconImage("ico_check", 12.f, Ready())
							]
						]
					]
				]
			]
			// a short stem towards the head
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
			[
				Solid(IfPlayers(Accent(), Hex(0xCFE6F7, 0.45f)), 1.f, 12.f)
			]
		];
}

// ---------------------------------------------------------------------------------------------
// behaviour
// ---------------------------------------------------------------------------------------------
void SBFMainMenu::SelectMode(EBFMode NewMode)
{
	Mode = NewMode;
	SaveChoices();
}

void SBFMainMenu::SelectMap(int32 Index)
{
	MapIndex = FMath::Clamp(Index, 0, BFMainMenu::Maps().Num() - 1);
	MapPicture = MapPictures[MapIndex];
	SaveChoices();
	Invalidate(EInvalidateWidgetReason::Paint);
}

FString SBFMainMenu::GetDeployMap() const
{
	return FString(TEXT("/Game/Maps/")) + BFMainMenu::Maps()[MapIndex].File;
}

void SBFMainMenu::SelectArcade(int32 Kind)
{
	Choices[static_cast<int32>(EBFMode::Arcade)] = FBFRules::Arcade(Kind);
	SaveChoices();
}

void SBFMainMenu::StepChoice(EChoice Choice, int32 Delta)
{
	FBFRules& Rules = Choices[static_cast<int32>(Mode)];
	auto Cycle = [Delta](int32 Value, int32 Count) { return ((Value + Delta) % Count + Count) % Count; };
	switch (Choice)
	{
	case EChoice::Goal:
		if (Mode == EBFMode::Quick)
		{
			// by turns, or one of the three objectives of the rounds
			QuickGoal = Cycle(QuickGoal, 4);
			Rules.Objective = QuickGoal > 0 ? static_cast<EBFObjective>(QuickGoal - 1) : EBFObjective::Bomb;
		}
		else
		{
			Rules.Objective = static_cast<EBFObjective>(Cycle(static_cast<int32>(Rules.Objective), 4));
		}
		break;
	case EChoice::Teams:
		Rules.TeamSize = static_cast<uint8>(1 + Cycle(Rules.TeamSize - 1, 5));
		break;
	case EChoice::Side:
	{
		const int32 Now = CustomSide == EBFSide::Attack ? 0 : CustomSide == EBFSide::Defense ? 1 : 2;
		const int32 Then = Cycle(Now, 3);
		CustomSide = Then == 0 ? EBFSide::Attack : Then == 1 ? EBFSide::Defense : EBFSide::None;
		break;
	}
	case EChoice::Rounds:
		Rules.RoundsToWin = static_cast<uint8>(1 + Cycle(FMath::Max<int32>(Rules.RoundsToWin, 1) - 1, 5));
		break;
	case EChoice::Time:
		Rules.ActionSeconds = 120.f + 60.f * Cycle(FMath::Clamp(FMath::RoundToInt32((Rules.ActionSeconds - 120.f) / 60.f), 0, 3), 4);
		break;
	case EChoice::Bots:
		Rules.BotSkill = BFMatch::SkillOfLevel(Cycle(BFMatch::LevelOfSkill(Rules.BotSkill), 4));
		break;
	case EChoice::FriendlyFire:
		Rules.bFriendlyFire = !Rules.bFriendlyFire;
		break;
	}
	if (Mode == EBFMode::Training || Mode == EBFMode::Custom)
	{
		// through the options and back, as the game will read them: what follows from a choice follows it here too
		// (the kills of a deathmatch grow with the teams, the halves with the rounds)
		Rules = FBFRules::FromOptions(Rules.ToOptions());
	}
	SaveChoices();
}

const FBFRules& SBFMainMenu::GetRules() const
{
	return Choices[FMath::Clamp(static_cast<int32>(Mode), 0, Choices.Num() - 1)];
}

FString SBFMainMenu::GetDeployOptions() const
{
	FBFRules Rules = GetRules();
	if (Mode == EBFMode::Quick && QuickGoal == 0)
	{
		Rules.Objective = static_cast<EBFObjective>(FMath::RandRange(0, 2)); // by turns: one of bomb, area, hostage
	}
	// the side is drawn in the matches of many rounds, chosen in the others
	FString SideOption;
	switch (Mode)
	{
	case EBFMode::Quick:
	case EBFMode::Training:
		SideOption = BFMatch::SideOption(Side);
		break;
	case EBFMode::Custom:
		SideOption = CustomSide == EBFSide::None ? FString(TEXT("Random")) : BFMatch::SideOption(CustomSide);
		break;
	default:
		SideOption = TEXT("Random");
		break;
	}
	return TEXT("Side=") + SideOption + TEXT("?") + Rules.ToOptions() + TEXT("?Pick=1");
}

FText SBFMainMenu::GetChoiceName(EChoice Choice) const
{
	switch (Choice)
	{
	case EChoice::Goal: return LOCTEXT("ChoiceGoal", "OBIETTIVO");
	case EChoice::Teams: return LOCTEXT("ChoiceTeams", "SQUADRE");
	case EChoice::Side: return LOCTEXT("ChoiceSide", "LATO DEL PRIMO ROUND");
	case EChoice::Rounds: return LOCTEXT("ChoiceRounds", "ROUND DA VINCERE");
	case EChoice::Time: return LOCTEXT("ChoiceTime", "DURATA DELL'AZIONE");
	case EChoice::Bots: return LOCTEXT("ChoiceBots", "BOT");
	default: return LOCTEXT("ChoiceFire", "FUOCO AMICO");
	}
}

FText SBFMainMenu::GetChoiceValue(EChoice Choice) const
{
	const FBFRules& Rules = GetRules();
	switch (Choice)
	{
	case EChoice::Goal:
		return Mode == EBFMode::Quick && QuickGoal == 0 ? LOCTEXT("GoalTurns", "A ROTAZIONE") : BFMatch::ObjectiveName(Rules.Objective);
	case EChoice::Teams:
		return FText::Format(LOCTEXT("TeamsValue", "{0} CONTRO {0}"), Rules.TeamSize);
	case EChoice::Side:
		return CustomSide == EBFSide::None ? LOCTEXT("SideDrawn", "SORTEGGIO") : BFMatch::SideName(CustomSide);
	case EChoice::Rounds:
		return Rules.IsDeathmatch() ? LOCTEXT("RoundsKills", "UNO, A ELIMINAZIONI") : FText::AsNumber(Rules.RoundsToWin);
	case EChoice::Time:
		return FText::Format(LOCTEXT("TimeValue", "{0} MINUTI"), FMath::RoundToInt32(Rules.ActionSeconds / 60.f));
	case EChoice::Bots:
		return BFMatch::SkillName(BFMatch::LevelOfSkill(Rules.BotSkill));
	default:
		return Rules.bFriendlyFire ? LOCTEXT("FireOn", "ATTIVO") : LOCTEXT("FireOff", "SPENTO");
	}
}

FText SBFMainMenu::GetMatchText() const
{
	const FBFRules& Rules = GetRules();
	if (Mode == EBFMode::Quick && QuickGoal == 0)
	{
		return LOCTEXT("TextTurns", "Ordigno, area sicura o ostaggio: cambia a ogni partita");
	}
	if (Mode == EBFMode::Arcade && Rules.ArcadeKind == 1)
	{
		return LOCTEXT("TextDuel", "Chi vince un round non può più usare quell'operatore");
	}
	if (Rules.bHeadshotsOnly)
	{
		return LOCTEXT("TextHeads", "Contano solo i colpi alla testa, il corpo non subisce danni");
	}
	switch (Rules.Objective)
	{
	case EBFObjective::Area: return LOCTEXT("TextArea", "Una stanza da prendere e tenere per dieci secondi");
	case EBFObjective::Hostage: return LOCTEXT("TextHostage", "Un ostaggio da portare fuori dalla casa, vivo");
	case EBFObjective::Deathmatch: return LOCTEXT("TextKills", "Tutta la casa: chi cade torna in gioco dopo cinque secondi");
	default: return BFMainMenu::Maps()[MapIndex].About;
	}
}

int32 SBFMainMenu::GetRoomForTiles() const
{
	// the rows of the training and of the custom match take the place of the pass
	return Mode == EBFMode::Training || Mode == EBFMode::Custom ? 1 : 2;
}

void SBFMainMenu::SaveChoices() const
{
	UBFGameUserSettings* Saved = UBFGameUserSettings::Get();
	if (!Saved)
	{
		return;
	}
	// written to disk when the player deploys
	Saved->PlayMode = StaticEnum<EBFMode>()->GetNameStringByValue(static_cast<int64>(Mode));
	Saved->QuickGoal = QuickGoal;
	Saved->PlayMap = BFMainMenu::Maps()[MapIndex].File;
	Saved->ArcadeKind = Choices[static_cast<int32>(EBFMode::Arcade)].ArcadeKind;
	Saved->TrainingRules = Choices[static_cast<int32>(EBFMode::Training)].ToOptions();
	Saved->CustomRules = Choices[static_cast<int32>(EBFMode::Custom)].ToOptions();
	Saved->CustomSide = CustomSide == EBFSide::Attack ? 0 : CustomSide == EBFSide::Defense ? 1 : 2;
}

void SBFMainMenu::SelectSide(EBFSide NewSide)
{
	Side = NewSide;
	if (UBFGameUserSettings* Saved = UBFGameUserSettings::Get())
	{
		Saved->bPlayDefense = Side == EBFSide::Defense; // written to disk when the player deploys
	}
}

int32 SBFMainMenu::GetPlayersOperator() const
{
	const TArray<FName> Names = ABFGameMode::GetOperators(Side);
	const int32 Index = Names.IsEmpty() ? INDEX_NONE : Members.IndexOfByPredicate([&Names](const FMember& One) { return One.Callsign.ToString() == Names[0].ToString(); });
	return FMath::Max(Index, 0);
}

void SBFMainMenu::SelectTab(int32 Index)
{
	Index = (Index % Tab_Count + Tab_Count) % Tab_Count;
	if (Index == Tab_Play)
	{
		ShowNews(0); // GIOCA always opens on the first piece of news
	}
	if (Index == Tab)
	{
		return;
	}
	Tab = Index;
	PageTime = 0.f;
	OnFocusOperator.ExecuteIfBound(Tab == Tab_Operators && Members.Num() > 0 ? Selected : static_cast<int32>(INDEX_NONE));
}

void SBFMainMenu::SelectOperator(int32 Index)
{
	if (Members.Num() == 0)
	{
		return;
	}
	Selected = (Index % Members.Num() + Members.Num()) % Members.Num();
	if (Tab == Tab_Operators)
	{
		OnFocusOperator.ExecuteIfBound(Selected);
	}
}

void SBFMainMenu::ShowNews(int32 Index)
{
	News = Index % BFMainMenu::NewsItems().Num();
	NewsTime = 0.f;
}

void SBFMainMenu::Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime)
{
	SCompoundWidget::Tick(AllottedGeometry, InCurrentTime, InDeltaTime);
	const FVector2D LocalSize = AllottedGeometry.GetLocalSize();
	ViewWidth = LocalSize.X;
	ToastTimeLeft = FMath::Max(0.f, ToastTimeLeft - InDeltaTime);

	NewsTime += InDeltaTime;
	if (NewsTime > BFMainMenu::NewsSeconds)
	{
		ShowNews(News + 1);
	}

	// the column slides in from the left when the section changes
	PageTime += InDeltaTime;
	const float Arrived = 1.f - FMath::Pow(1.f - FMath::Clamp(PageTime / BFMainMenu::PageSlideSeconds, 0.f, 1.f), 3.f);
	Page->SetRenderOpacity(Arrived);
	Page->SetRenderTransform(FSlateRenderTransform(FVector2f(-28.f * (1.f - Arrived), 0.f)));

	// name plates: project each head into the viewport, then into this widget's units (DPI scaled)
	APlayerController* PC = Owner.Get();
	int32 ViewX = 0;
	int32 ViewY = 0;
	if (PC)
	{
		PC->GetViewportSize(ViewX, ViewY);
	}
	const double ToLocal = ViewX > 0 ? LocalSize.X / ViewX : 1.0;
	const bool bPlates = Tab != Tab_Operators && SquadInView.Get(true);
	for (FMember& Member : Members)
	{
		const ABFLobbyOperator* Operator = Member.Operator.Get();
		FVector2D Screen = FVector2D::ZeroVector;
		Member.bPlateVisible = bPlates && PC && Operator
			&& PC->ProjectWorldLocationToScreen(Operator->GetNameplateLocation(), Screen, false);
		if (Member.bPlateVisible)
		{
			Member.PlatePosition = Screen * ToLocal;
		}
	}
}

FReply SBFMainMenu::OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent)
{
	const FKey Key = InKeyEvent.GetKey();
	if (Key == EKeys::Enter || Key == EKeys::Gamepad_FaceButton_Bottom)
	{
		OnDeploy.ExecuteIfBound();
		return FReply::Handled();
	}
	if (Key == EKeys::O || Key == EKeys::Escape || Key == EKeys::Gamepad_Special_Right)
	{
		OnSettings.ExecuteIfBound();
		return FReply::Handled();
	}
	if (Key == EKeys::Q || Key == EKeys::Gamepad_LeftShoulder)
	{
		SelectTab(Tab - 1);
		return FReply::Handled();
	}
	if (Key == EKeys::E || Key == EKeys::Gamepad_RightShoulder)
	{
		SelectTab(Tab + 1);
		return FReply::Handled();
	}
	if (Tab == Tab_Play && (Key == EKeys::Up || Key == EKeys::Down || Key == EKeys::Gamepad_DPad_Up || Key == EKeys::Gamepad_DPad_Down))
	{
		// through the kinds of match in the order of the grid
		const TArray<EBFMode>& Modes = GetModes();
		const int32 Delta = Key == EKeys::Up || Key == EKeys::Gamepad_DPad_Up ? -1 : 1;
		SelectMode(Modes[(FMath::Max(0, Modes.IndexOfByKey(Mode)) + Delta + Modes.Num()) % Modes.Num()]);
		return FReply::Handled();
	}
	if (Tab == Tab_Play && ChoosesSide() && (Key == EKeys::Left || Key == EKeys::Right || Key == EKeys::Gamepad_DPad_Left || Key == EKeys::Gamepad_DPad_Right))
	{
		const bool bLeft = Key == EKeys::Left || Key == EKeys::Gamepad_DPad_Left;
		if (Mode == EBFMode::Custom)
		{
			StepChoice(EChoice::Side, bLeft ? -1 : 1); // attack, defence, drawn
		}
		else
		{
			SelectSide(bLeft ? EBFSide::Attack : EBFSide::Defense);
		}
		return FReply::Handled();
	}
	if (Tab == Tab_Operators && (Key == EKeys::Up || Key == EKeys::W || Key == EKeys::Gamepad_DPad_Up))
	{
		SelectOperator(Selected - 1);
		return FReply::Handled();
	}
	if (Tab == Tab_Operators && (Key == EKeys::Down || Key == EKeys::S || Key == EKeys::Gamepad_DPad_Down))
	{
		SelectOperator(Selected + 1);
		return FReply::Handled();
	}
	return FReply::Unhandled();
}

void SBFMainMenu::AddReferencedObjects(FReferenceCollector& Collector)
{
	Collector.AddReferencedObjects(Pictures);
	Collector.AddReferencedObject(Career);
}

void SBFMainMenu::ShowToast(const FText& Message)
{
	ToastText = Message;
	ToastTimeLeft = 3.5f;
}

#undef LOCTEXT_NAMESPACE
