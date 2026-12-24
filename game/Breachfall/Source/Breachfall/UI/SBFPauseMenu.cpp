#include "UI/SBFPauseMenu.h"

#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Game/BFGameUserSettings.h"
#include "GameFramework/InputSettings.h"
#include "Misc/App.h"
#include "Misc/ConfigCacheIni.h"
#include "Rendering/DrawElements.h"
#include "UI/BFStyle.h"
#include "UnrealClient.h"
#include "Widgets/Input/SSlider.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SSpacer.h"
#include "Widgets/Layout/SWidgetSwitcher.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SNullWidget.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "BFPauseMenu"

using namespace BFStyle;

namespace BFPauseMenu
{
	constexpr float PageMargin = 48.f;
	constexpr float HeaderHeight = 68.f;
	constexpr float ListWidth = 780.f;
	constexpr float HelpWidth = 420.f;
	constexpr float RowHeight = 56.f;
	constexpr float ControlWidth = 340.f;

	/** Frames per second the player can choose from; 0 is "no limit". */
	const int32 FrameLimits[] = { 30, 60, 90, 120, 144, 165, 240, 0 };

	/** The saved settings, or the defaults when the engine has none (tests). */
	const UBFGameUserSettings& Read()
	{
		const UBFGameUserSettings* Settings = UBFGameUserSettings::Get();
		return Settings ? *Settings : *GetDefault<UBFGameUserSettings>();
	}

	int32 Wrap(int32 Index, int32 Count)
	{
		return (Index % Count + Count) % Count;
	}

	FText YesNo(bool bValue)
	{
		return bValue ? LOCTEXT("On", "ATTIVA") : LOCTEXT("Off", "SPENTA");
	}

	FText WindowModeName(EWindowMode::Type Mode)
	{
		switch (Mode)
		{
		case EWindowMode::Fullscreen: return LOCTEXT("ModeFullscreen", "SCHERMO INTERO");
		case EWindowMode::Windowed: return LOCTEXT("ModeWindowed", "FINESTRA");
		default: return LOCTEXT("ModeBorderless", "SENZA BORDI");
		}
	}

	FText FrameLimitName(int32 Limit)
	{
		return Limit > 0 ? FText::Format(LOCTEXT("FrameLimitValue", "{0} FPS"), Limit) : LOCTEXT("FrameLimitNone", "NESSUNO");
	}

	FText GraphicsHelp(int32 Preset)
	{
		switch (Preset)
		{
		case 0: return LOCTEXT("GraphicsHelp0", "Cinematica: tutto al massimo. Per schede video potenti e per le fotografie.");
		case 1: return LOCTEXT("GraphicsHelp1", "Realistica: l'aspetto con cui il gioco è stato pensato.");
		case 2: return LOCTEXT("GraphicsHelp2", "Bilanciata: un po' meno dettaglio in cambio di più fluidità.");
		default: return LOCTEXT("GraphicsHelp3", "Competitiva: immagine pulita, ombre leggere e pochi effetti, per avere più fotogrammi al secondo.");
		}
	}

	/** A number with the Italian decimal comma. */
	FText Decimal(float Value, int32 Digits)
	{
		return FText::FromString(FString::Printf(TEXT("%.*f"), Digits, Value).Replace(TEXT("."), TEXT(",")));
	}

	FText PixelSize(const FIntPoint& Size)
	{
		return FText::FromString(FString::Printf(TEXT("%d × %d"), Size.X, Size.Y));
	}

	/** Frames per second now, smoothed over about half a second. */
	int32 FramesPerSecond()
	{
		static double Smoothed = 0.0;
		static uint64 Frame = 0;
		if (Frame != GFrameCounter)
		{
			Frame = GFrameCounter;
			const double Now = 1.0 / FMath::Max(FApp::GetDeltaTime(), 0.0001);
			Smoothed = Smoothed > 0.0 ? FMath::Lerp(Smoothed, Now, 0.04) : Now;
		}
		return FMath::RoundToInt32(Smoothed);
	}

	/** Degrees the view turns for one count of the mouse at sensitivity 1: two factors of the engine's settings. */
	float DegreesPerCount()
	{
		static const float Degrees = []()
		{
			float YawScale = 1.f;
			GConfig->GetFloat(TEXT("/Script/Engine.PlayerController"), TEXT("InputYawScale"), YawScale, GGameIni);
			for (const FInputAxisConfigEntry& Entry : GetDefault<UInputSettings>()->AxisConfig)
			{
				if (Entry.AxisKeyName == EKeys::Mouse2D.GetFName())
				{
					return YawScale * Entry.AxisProperties.Sensitivity;
				}
			}
			return YawScale;
		}();
		return Degrees;
	}

	/** A caption and a live figure on one line. */
	TSharedRef<SWidget> Figure(const FText& Label, TFunction<FText()> Value)
	{
		return SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
			[
				SNew(STextBlock).Text(Label).Font(Caption(10, 130)).ColorAndOpacity(Muted())
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				SNew(STextBlock).Text_Lambda([Value]() { return Value(); }).Font(Heading(13, 60)).ColorAndOpacity(Ink())
			];
	}

	TSharedRef<SWidget> FramesFigure()
	{
		return Figure(LOCTEXT("FramesNow", "FOTOGRAMMI AL SECONDO, ORA"), []()
		{
			// behind the main menu there is a film, not the game: its frames would say nothing of the graphics chosen
			const bool bFilm = GEngine && GEngine->GameViewport && GEngine->GameViewport->bDisableWorldRendering;
			return bFilm ? LOCTEXT("FramesInMatch", "IN PARTITA") : FText::AsNumber(FramesPerSecond());
		});
	}

	/** One quality group of the graphics preset, as five steps. */
	TSharedRef<SWidget> Level(const FText& Label, int32 (UGameUserSettings::* Getter)() const)
	{
		return SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
			[
				SNew(STextBlock).Text(Label).Font(Caption(10, 130)).ColorAndOpacity(Muted())
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				SNew(SBox).WidthOverride(190.f)
				[
					Segments(TAttribute<float>::CreateLambda([Getter]() { return ((Read().*Getter)() + 1) / 5.f; }), 5, 6.f, Accent())
				]
			];
	}

	TSharedRef<SWidget> Stack(const TArray<TSharedRef<SWidget>>& Rows)
	{
		TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
		for (int32 Index = 0; Index < Rows.Num(); ++Index)
		{
			Box->AddSlot().AutoHeight().Padding(0.f, Index > 0 ? 11.f : 0.f, 0.f, 0.f)
			[
				Rows[Index]
			];
		}
		return Box;
	}
}

/**
 * The field of view seen from above: the wedge of the room the player sees, over the widest one. The marks
 * are the same ones for every angle: they light up when they are in view.
 */
class SBFViewCone : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SBFViewCone) : _Angle(90.f), _Widest(100.f) { _Visibility = EVisibility::HitTestInvisible; }
		SLATE_ATTRIBUTE(float, Angle)
		SLATE_ARGUMENT(float, Widest)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs)
	{
		Angle = InArgs._Angle;
		Widest = InArgs._Widest;
	}

	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(360.0, 190.0); }

	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override
	{
		const FVector2f Size = FVector2f(AllottedGeometry.GetLocalSize());
		const FVector2f Eye(0.5f * Size.X, Size.Y - 10.f);
		const float Radius = Size.Y - 18.f;
		const float Shown = Angle.Get();

		auto At = [&Eye](float Distance, float Degrees)
		{
			const float Radians = FMath::DegreesToRadians(Degrees);
			return Eye + FVector2f(FMath::Sin(Radians), -FMath::Cos(Radians)) * Distance;
		};
		auto Arc = [&At](float Distance, float Degrees)
		{
			TArray<FVector2f> Points;
			for (int32 Step = 0; Step <= 32; ++Step)
			{
				Points.Add(At(Distance, FMath::Lerp(-0.5f, 0.5f, Step / 32.f) * Degrees));
			}
			return Points;
		};
		auto Lines = [&](int32 Layer, const TArray<FVector2f>& Points, const FLinearColor& Color, float Width)
		{
			FSlateDrawElement::MakeLines(OutDrawElements, Layer, AllottedGeometry.ToPaintGeometry(), Points, ESlateDrawEffect::None, Color, true, Width);
		};

		// the widest view and two rings of distance, faint
		Lines(LayerId, { At(Radius, -0.5f * Widest), Eye, At(Radius, 0.5f * Widest) }, Line(), 1.f);
		for (float Ring : { 0.36f, 0.68f, 1.f })
		{
			Lines(LayerId, Arc(Radius * Ring, Widest), Line(), 1.f);
		}

		// what the player sees
		PaintFan(OutDrawElements, LayerId + 1, AllottedGeometry, Eye, Arc(Radius, Shown), Accent().CopyWithNewOpacity(0.42f), Accent().CopyWithNewOpacity(0.05f));
		Lines(LayerId + 2, { At(Radius, -0.5f * Shown), Eye, At(Radius, 0.5f * Shown) }, Accent(), 1.5f);
		Lines(LayerId + 2, Arc(Radius, Shown), Accent(), 1.5f);

		for (const FVector2f& Mark : { FVector2f(0.84f, -47.f), FVector2f(0.5f, -40.f), FVector2f(0.8f, -26.f), FVector2f(0.52f, -8.f),
			FVector2f(0.86f, 9.f), FVector2f(0.55f, 24.f), FVector2f(0.82f, 38.f), FVector2f(0.54f, 45.f) })
		{
			const bool bSeen = FMath::Abs(Mark.Y) < 0.5f * Shown;
			const FVector2f Point = At(Radius * Mark.X, Mark.Y);
			const float Side = bSeen ? 6.f : 4.f;
			FSlateDrawElement::MakeBox(OutDrawElements, LayerId + 3,
				AllottedGeometry.ToPaintGeometry(FVector2f(Side, Side), FSlateLayoutTransform(Point - FVector2f(0.5f * Side, 0.5f * Side))),
				&Get().White, ESlateDrawEffect::None, bSeen ? Ink() : Faint());
		}

		// the player
		TArray<FVector2f> Body;
		for (int32 Step = 0; Step <= 20; ++Step)
		{
			Body.Add(Eye + FVector2f(FMath::Sin(Step * 0.1f * UE_PI), FMath::Cos(Step * 0.1f * UE_PI)) * 6.f);
		}
		PaintFan(OutDrawElements, LayerId + 4, AllottedGeometry, Eye, Body, Ink(), Ink());
		return LayerId + 4;
	}

private:
	TAttribute<float> Angle;
	float Widest = 100.f;
};

SBFPauseMenu::FOption SBFPauseMenu::SliderOption(float UBFGameUserSettings::* Number, float Min, float Max, float StepSize, TFunction<FText(float)> Format)
{
	using namespace BFPauseMenu;
	auto Set = [Number, Min, Max, StepSize](float Value)
	{
		if (UBFGameUserSettings* Settings = UBFGameUserSettings::Get())
		{
			Settings->*Number = FMath::Clamp(FMath::RoundToFloat(Value / StepSize) * StepSize, Min, Max);
		}
	};
	FOption Option;
	Option.Value = [Number, Format]() { return Format(Read().*Number); };
	Option.Default = Format(GetDefault<UBFGameUserSettings>()->*Number);
	Option.Step = [Number, StepSize, Set](int32 Delta) { Set(Read().*Number + Delta * StepSize); };
	Option.Reset = [Number, Set]() { Set(GetDefault<UBFGameUserSettings>()->*Number); };
	Option.Fraction = [Number, Min, Max]() { return (Read().*Number - Min) / (Max - Min); };
	Option.SetFraction = [Min, Max, Set](float Fraction) { Set(FMath::Lerp(Min, Max, Fraction)); };
	return Option;
}

void SBFPauseMenu::AddControls()
{
	using namespace BFPauseMenu;
	FOption& Sensitivity = Options.Add_GetRef(SliderOption(&UBFGameUserSettings::MouseSensitivity, 0.05f, 3.f, 0.05f,
		[](float Value) { return Decimal(Value, 2); }));
	Sensitivity.Section = LOCTEXT("SectionControls", "CONTROLLI");
	Sensitivity.SectionSymbol = "ico_mouse";
	Sensitivity.Label = LOCTEXT("Sensitivity", "Sensibilità del mouse");
	Sensitivity.Help = []() { return LOCTEXT("SensitivityHelp", "Quanto gira la visuale quando muovi il mouse. Valori bassi per mirare con precisione, alti per voltarti in fretta."); };

	// how far the mouse travels on the desk to turn all the way round: the figure players compare
	Sensitivity.Detail = Figure(LOCTEXT("TurnFigure", "GIRO COMPLETO CON UN MOUSE A 800 DPI"), []()
	{
		const float Counts = 360.f / FMath::Max(DegreesPerCount() * Read().MouseSensitivity, 0.0001f);
		return FText::Format(LOCTEXT("Centimetres", "{0} CM"), Decimal(Counts / 800.f * 2.54f, 1));
	});

	FOption& Fov = Options.Add_GetRef(SliderOption(&UBFGameUserSettings::FieldOfView, 70.f, 100.f, 1.f,
		[](float Value) { return FText::FromString(FString::Printf(TEXT("%d°"), FMath::RoundToInt(Value))); }));
	Fov.Label = LOCTEXT("Fov", "Campo visivo");
	Fov.Help = []() { return LOCTEXT("FovHelp", "Quanto vedi ai lati. Un campo largo mostra più stanza ma rimpicciolisce i bersagli lontani."); };

	Fov.Detail = SNew(SBFViewCone).Angle_Lambda([]() { return Read().FieldOfView; }).Widest(100.f);

	FOption& Crouch = Options.AddDefaulted_GetRef();
	Crouch.Label = LOCTEXT("Crouch", "Accovacciarsi");
	Crouch.Default = LOCTEXT("CrouchToggle", "PREMI UNA VOLTA");
	Crouch.Help = []() { return LOCTEXT("CrouchHelp", "Scegli se restare accovacciato finché tieni premuto il tasto, oppure cambiare posizione a ogni pressione."); };
	Crouch.Value = []() { return Read().bHoldToCrouch ? LOCTEXT("CrouchHold", "TIENI PREMUTO") : LOCTEXT("CrouchToggle", "PREMI UNA VOLTA"); };
	Crouch.Step = [](int32)
	{
		if (UBFGameUserSettings* Settings = UBFGameUserSettings::Get())
		{
			Settings->bHoldToCrouch = !Settings->bHoldToCrouch;
		}
	};
	Crouch.Reset = []()
	{
		if (UBFGameUserSettings* Settings = UBFGameUserSettings::Get())
		{
			Settings->bHoldToCrouch = GetDefault<UBFGameUserSettings>()->bHoldToCrouch;
		}
	};
	Crouch.Detail = SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
		[
			SNew(STextBlock).Text(LOCTEXT("CrouchKeys", "TASTI")).Font(Caption(10, 130)).ColorAndOpacity(Muted())
		]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 6.f, 0.f)
		[
			KeyCap(LOCTEXT("KeyC", "C"))
		]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
		[
			KeyCap(LOCTEXT("KeyCtrl", "CTRL"))
		];
}

void SBFPauseMenu::AddAudio()
{
	using namespace BFPauseMenu;
	FOption& Volume = Options.Add_GetRef(SliderOption(&UBFGameUserSettings::MasterVolume, 0.f, 1.f, 0.05f,
		[](float Value) { return FText::FromString(FString::Printf(TEXT("%d%%"), FMath::RoundToInt(Value * 100.f))); }));
	Volume.Section = LOCTEXT("SectionAudio", "AUDIO");
	Volume.SectionSymbol = "ico_audio";
	Volume.Label = LOCTEXT("Volume", "Volume generale");
	Volume.Help = []() { return LOCTEXT("VolumeHelp", "Passi, porte e vetri raccontano dove sono gli altri: con le cuffie senti anche la direzione."); };
	// hear the change at once
	const TFunction<void(int32)> Step = Volume.Step;
	const TFunction<void(float)> SetFraction = Volume.SetFraction;
	const TFunction<void()> Reset = Volume.Reset;
	Volume.Step = [Step](int32 Delta) { Step(Delta); Read().ApplyAudio(); };
	Volume.SetFraction = [SetFraction](float Fraction) { SetFraction(Fraction); Read().ApplyAudio(); };
	Volume.Reset = [Reset]() { Reset(); Read().ApplyAudio(); };
}

void SBFPauseMenu::AddVideo()
{
	using namespace BFPauseMenu;
	FOption& Graphics = Options.AddDefaulted_GetRef();
	Graphics.Section = LOCTEXT("SectionVideo", "VIDEO");
	Graphics.SectionSymbol = "ico_display";
	Graphics.Label = LOCTEXT("Graphics", "Realismo grafico");
	Graphics.Default = UBFGameUserSettings::GetGraphicsPresetName(GetDefault<UBFGameUserSettings>()->GraphicsPreset).ToUpper();
	Graphics.Help = []() { return GraphicsHelp(Read().GraphicsPreset); };
	Graphics.Value = []() { return UBFGameUserSettings::GetGraphicsPresetName(Read().GraphicsPreset).ToUpper(); };
	Graphics.Step = [](int32 Delta)
	{
		if (UBFGameUserSettings* Settings = UBFGameUserSettings::Get())
		{
			Settings->ApplyGraphicsPreset(Wrap(Settings->GraphicsPreset + Delta, UBFGameUserSettings::NumGraphicsPresets));
		}
	};
	Graphics.Reset = []()
	{
		if (UBFGameUserSettings* Settings = UBFGameUserSettings::Get())
		{
			Settings->ApplyGraphicsPreset(GetDefault<UBFGameUserSettings>()->GraphicsPreset);
		}
	};
	Graphics.Detail = Stack({
		Level(LOCTEXT("LevelLight", "LUCE"), &UGameUserSettings::GetGlobalIlluminationQuality),
		Level(LOCTEXT("LevelShadow", "OMBRE"), &UGameUserSettings::GetShadowQuality),
		Level(LOCTEXT("LevelReflection", "RIFLESSI"), &UGameUserSettings::GetReflectionQuality),
		Level(LOCTEXT("LevelTexture", "SUPERFICI"), &UGameUserSettings::GetTextureQuality),
		Level(LOCTEXT("LevelEffects", "EFFETTI"), &UGameUserSettings::GetVisualEffectQuality),
		FramesFigure() });

	FOption& Window = Options.AddDefaulted_GetRef();
	Window.Label = LOCTEXT("WindowMode", "Schermo");
	Window.Default = WindowModeName(EWindowMode::WindowedFullscreen);
	Window.Help = []() { return LOCTEXT("WindowModeHelp", "Senza bordi: passi subito agli altri programmi. Schermo intero: il gioco usa lo schermo da solo. Finestra: puoi spostarla e ridimensionarla."); };
	Window.Value = []() { return WindowModeName(Read().GetFullscreenMode()); };
	auto SetWindowMode = [](int32 Mode)
	{
		if (UBFGameUserSettings* Settings = UBFGameUserSettings::Get())
		{
			Settings->SetFullscreenMode(EWindowMode::ConvertIntToWindowMode(Wrap(Mode, EWindowMode::NumWindowModes)));
			Settings->ApplyResolutionSettings(false);
			Settings->ConfirmVideoMode();
		}
	};
	Window.Step = [SetWindowMode](int32 Delta) { SetWindowMode(static_cast<int32>(Read().GetFullscreenMode()) + Delta); };
	Window.Reset = [SetWindowMode]() { SetWindowMode(EWindowMode::WindowedFullscreen); };
	Window.Detail = Stack({
		Figure(LOCTEXT("GamePixels", "IMMAGINE DEL GIOCO"), []()
		{
			const FViewport* Viewport = GEngine && GEngine->GameViewport ? GEngine->GameViewport->Viewport : nullptr;
			return PixelSize(Viewport ? Viewport->GetSizeXY() : Read().GetScreenResolution());
		}),
		Figure(LOCTEXT("ScreenPixels", "IL TUO SCHERMO"), []() { return PixelSize(Read().GetDesktopResolution()); }) });

	FOption& VSync = Options.AddDefaulted_GetRef();
	VSync.Label = LOCTEXT("VSync", "Sincronia verticale");
	VSync.Default = YesNo(false);
	VSync.Help = []() { return LOCTEXT("VSyncHelp", "Toglie le righe che spezzano l'immagine nei movimenti veloci. I comandi rispondono con un leggero ritardo."); };
	VSync.Value = []() { return YesNo(Read().IsVSyncEnabled()); };
	auto SetVSync = [](bool bEnabled)
	{
		if (UBFGameUserSettings* Settings = UBFGameUserSettings::Get())
		{
			Settings->SetVSyncEnabled(bEnabled);
			Settings->ApplyNonResolutionSettings();
		}
	};
	VSync.Step = [SetVSync](int32) { SetVSync(!Read().IsVSyncEnabled()); };
	VSync.Reset = [SetVSync]() { SetVSync(false); };
	VSync.Detail = FramesFigure();

	FOption& Limit = Options.AddDefaulted_GetRef();
	Limit.Label = LOCTEXT("FrameLimit", "Limite di fotogrammi");
	Limit.Default = FrameLimitName(0);
	Limit.Help = []() { return LOCTEXT("FrameLimitHelp", "Un limite vicino alla frequenza del tuo schermo rende il movimento regolare e scalda meno il computer."); };
	Limit.Value = []() { return FrameLimitName(FMath::RoundToInt(Read().GetFrameRateLimit())); };
	auto SetLimit = [](int32 Frames)
	{
		if (UBFGameUserSettings* Settings = UBFGameUserSettings::Get())
		{
			Settings->SetFrameRateLimit(static_cast<float>(Frames));
			Settings->ApplyNonResolutionSettings();
		}
	};
	Limit.Step = [SetLimit](int32 Delta)
	{
		const int32 Count = UE_ARRAY_COUNT(FrameLimits);
		const int32 Now = MakeArrayView(FrameLimits).Find(FMath::RoundToInt(Read().GetFrameRateLimit()));
		SetLimit(FrameLimits[Wrap((Now == INDEX_NONE ? Count - 1 : Now) + Delta, Count)]);
	};
	Limit.Reset = [SetLimit]() { SetLimit(0); };
	Limit.Detail = FramesFigure();
}

void SBFPauseMenu::Construct(const FArguments& InArgs)
{
	using namespace BFPauseMenu;
	OnResume = InArgs._OnResume;
	OnReturnToBase = InArgs._OnReturnToBase;
	Warning = InArgs._Warning;
	OnQuit = InArgs._OnQuit;
	const bool bInLobby = InArgs._InLobby;

	AddVideo();
	AddControls();
	AddAudio();

	TSharedRef<SVerticalBox> List = SNew(SVerticalBox);
	for (int32 Index = 0; Index < Options.Num(); ++Index)
	{
		if (!Options[Index].Section.IsEmpty())
		{
			List->AddSlot().AutoHeight().Padding(0.f, Index > 0 ? 20.f : 0.f, 0.f, 10.f)
			[
				MakeSection(Options[Index])
			];
		}
		List->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 5.f)
		[
			MakeRow(Index)
		];
	}
	List->AddSlot().AutoHeight().Padding(0.f, 26.f, 0.f, 0.f)
	[
		MakeButtons(bInLobby)
	];

	ChildSlot
	[
		SNew(SOverlay)
		+ SOverlay::Slot()
		[
			SNew(SBFScrim).LeftToRight(true).Alphas({ 0.94f, 0.90f, 0.74f, 0.58f })
		]
		+ SOverlay::Slot().VAlign(VAlign_Top)
		[
			MakeHeader(bInLobby)
		]
		+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Top).Padding(FMargin(PageMargin, HeaderHeight + 28.f, 0.f, 0.f))
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth()
			[
				SNew(SBox).WidthOverride(ListWidth)
				[
					List
				]
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Top).Padding(28.f, 28.f, 0.f, 0.f)
			[
				SNew(SBox).WidthOverride(HelpWidth)
				[
					MakeHelp()
				]
			]
		]
		+ SOverlay::Slot().VAlign(VAlign_Bottom)
		[
			MakeHints(bInLobby)
		]
	];
}

TSharedRef<SWidget> SBFPauseMenu::MakeHeader(bool bInLobby)
{
	using namespace BFPauseMenu;
	return SNew(SBox).HeightOverride(HeaderHeight)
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
			+ SOverlay::Slot().Padding(FMargin(PageMargin, 0.f))
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[
					IconImage("logo_mark", 36.f, Accent())
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(16.f, 0.f, 0.f, 0.f)
				[
					SNew(STextBlock)
					.Text(bInLobby ? LOCTEXT("TitleSettings", "IMPOSTAZIONI") : LOCTEXT("TitlePause", "PAUSA"))
					.Font(Heading(22, 120))
					.ColorAndOpacity(Ink())
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(16.f, 0.f, 0.f, 0.f)
				[
					Solid(Line(), 1.f, 28.f)
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(16.f, 0.f, 0.f, 0.f)
				[
					SNew(STextBlock)
					.Text(bInLobby ? LOCTEXT("CaptionLobby", "BASE OPERATIVA") : LOCTEXT("CaptionMission", "MISSIONE IN CORSO"))
					.Font(Caption(11, 150))
					.ColorAndOpacity(Muted())
				]
			]
		];
}

TSharedRef<SWidget> SBFPauseMenu::MakeSection(const FOption& Option)
{
	return SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 10.f, 0.f)
		[
			IconImage(Option.SectionSymbol, 18.f, Accent())
		]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 16.f, 0.f)
		[
			SNew(STextBlock).Text(Option.Section).Font(Caption(12, 180)).ColorAndOpacity(Hex(0xC3CED8))
		]
		+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
		[
			Solid(Line(), 0.f, 1.f)
		];
}

TSharedRef<SWidget> SBFPauseMenu::MakeRow(int32 Index)
{
	using namespace BFPauseMenu;
	const TSharedRef<SBFCut> Row = SNew(SBFCut)
		.Cut(12.f)
		.Fill_Lambda([this, Index]() { return Selected == Index ? Hex(0x14344A, 0.97f) : Panel(); })
		.Outline_Lambda([this, Index]() { return Selected == Index ? Hex(0x45B6F5, 0.75f) : Line(); })
		.Rail_Lambda([this, Index]() { return Selected == Index ? Accent() : FLinearColor::Transparent; })
		.Padding(FMargin(22.f, 0.f, 22.f, 0.f))
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
			[
				SNew(STextBlock)
				.Text(Options[Index].Label)
				.Font(Strong(13))
				.ColorAndOpacity_Lambda([this, Index]() { return FSlateColor(Selected == Index ? Ink() : Hex(0xC3CED8)); })
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				SNew(SBox).WidthOverride(ControlWidth)
				[
					Options[Index].Fraction ? MakeSlider(Index) : MakeChoice(Index)
				]
			]
		];
	// the mouse picks the row it is on, as the arrow keys do
	Row->SetOnMouseEnter(FNoReplyPointerEventHandler::CreateLambda([this, Index](const FGeometry&, const FPointerEvent&) { Selected = Index; }));
	return SNew(SBox).HeightOverride(RowHeight)
		[
			Row
		];
}

TSharedRef<SWidget> SBFPauseMenu::MakeSlider(int32 Index)
{
	const FOption& Option = Options[Index];
	return SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
		[
			SNew(SOverlay)
			+ SOverlay::Slot().VAlign(VAlign_Center).Padding(FMargin(2.f, 0.f))
			[
				Progress(TAttribute<float>::CreateLambda([Fraction = Option.Fraction]() { return Fraction(); }), 4.f, Accent())
			]
			+ SOverlay::Slot().VAlign(VAlign_Center)
			[
				SNew(SSlider)
				.Style(&Get().Slider)
				.IsFocusable(false)
				.Value_Lambda([Fraction = Option.Fraction]() { return Fraction(); })
				.OnValueChanged_Lambda([SetFraction = Option.SetFraction](float Value) { SetFraction(Value); })
			]
		]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
		[
			SNew(SBox).WidthOverride(72.f).HAlign(HAlign_Right)
			[
				SNew(STextBlock)
				.Text_Lambda([Value = Option.Value]() { return Value(); })
				.Font(Heading(15, 40))
				.ColorAndOpacity(Ink())
			]
		];
}

TSharedRef<SWidget> SBFPauseMenu::MakeChoice(int32 Index)
{
	const FOption& Option = Options[Index];
	auto Arrow = [&Option](int32 Delta) -> TSharedRef<SWidget>
	{
		const TSharedRef<SWidget> Symbol = IconImage("ico_chevron", 14.f, Ink());
		if (Delta < 0)
		{
			Symbol->SetRenderTransformPivot(FVector2D(0.5, 0.5));
			Symbol->SetRenderTransform(FSlateRenderTransform(FScale2f(-1.f, 1.f)));
		}
		return Clickable(FSimpleDelegate::CreateLambda([Step = Option.Step, Delta]() { Step(Delta); }),
			SNew(SBox).WidthOverride(36.f).HeightOverride(36.f)
			[
				SNew(SBFCut).Cut(7.f).Fill(Hex(0xCFE6F7, 0.07f)).HoverFill(Hex(0x45B6F5, 0.45f))
				[
					SNew(SBox).HAlign(HAlign_Center).VAlign(VAlign_Center)
					[
						Symbol
					]
				]
			]);
	};

	return SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
		[
			Arrow(-1)
		]
		+ SHorizontalBox::Slot().FillWidth(1.f).HAlign(HAlign_Center).VAlign(VAlign_Center)
		[
			SNew(STextBlock)
			.Text_Lambda([Value = Option.Value]() { return Value(); })
			.Font(Heading(15, 80))
			.ColorAndOpacity(Ink())
		]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
		[
			Arrow(1)
		];
}

TSharedRef<SWidget> SBFPauseMenu::MakeHelp()
{
	TSharedRef<SWidgetSwitcher> Details = SNew(SWidgetSwitcher).WidgetIndex_Lambda([this]() { return Selected; });
	for (const FOption& Option : Options)
	{
		Details->AddSlot()
		[
			Option.Detail
				? StaticCastSharedRef<SWidget>(SNew(SBox).Padding(FMargin(0.f, 18.f, 0.f, 0.f)) [ Option.Detail.ToSharedRef() ])
				: SNullWidget::NullWidget
		];
	}

	return SNew(SBFCut)
		.Cut(18.f)
		.Fill(Panel())
		.Outline(Line())
		.Padding(FMargin(26.f, 22.f, 26.f, 22.f))
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 12.f, 10.f)
			[
				SNew(STextBlock)
				.Text_Lambda([this]() { return Options[Selected].Label.ToUpper(); })
				.Font(Heading(20, 50))
				.ColorAndOpacity(Ink())
				.AutoWrapText(true)
			]
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(STextBlock)
				.Text_Lambda([this]() { return Options[Selected].Help(); })
				.Font(Body(13))
				.ColorAndOpacity(Hex(0xC3CED8))
				.LineHeightPercentage(1.15f)
				.AutoWrapText(true)
			]
			+ SVerticalBox::Slot().AutoHeight()
			[
				Details
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 18.f, 0.f, 14.f)
			[
				Solid(Line(), 0.f, 1.f)
			]
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
				[
					SNew(STextBlock).Text(LOCTEXT("DefaultValue", "VALORE INIZIALE")).Font(Caption(10, 130)).ColorAndOpacity(Muted())
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[
					SNew(STextBlock).Text_Lambda([this]() { return Options[Selected].Default; }).Font(Heading(13, 60)).ColorAndOpacity(Ink())
				]
			]
		];
}

TSharedRef<SWidget> SBFPauseMenu::MakeButtons(bool bInLobby)
{
	auto Button = [](const FText& Label, const FSimpleDelegate& OnClicked, bool bPrimary) -> TSharedRef<SWidget>
	{
		return SNew(SBox).HeightOverride(56.f)
			[
				CutButton(14.f, bPrimary, OnClicked,
					SNew(SBox).VAlign(VAlign_Center)
					[
						SNew(STextBlock).Text(Label).Font(Heading(bPrimary ? 20 : 15, 90)).ColorAndOpacity(bPrimary ? OnAccent() : Ink())
					],
					bPrimary ? FMargin(34.f, 0.f, 64.f, 0.f) : FMargin(26.f, 0.f, 30.f, 0.f))
			];
	};

	TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth()
		[
			Button(bInLobby ? LOCTEXT("Close", "CHIUDI") : LOCTEXT("Resume", "RIPRENDI"),
				FSimpleDelegate::CreateLambda([this]() { OnResume.ExecuteIfBound(); }), true)
		];
	if (!bInLobby)
	{
		Row->AddSlot().AutoWidth().Padding(10.f, 0.f, 0.f, 0.f)
		[
			Button(LOCTEXT("ReturnToBase", "TORNA ALLA BASE"), FSimpleDelegate::CreateLambda([this]() { OnReturnToBase.ExecuteIfBound(); }), false)
		];
	}
	Row->AddSlot().FillWidth(1.f)
	[
		SNew(SSpacer)
	];
	if (!Warning.IsEmpty())
	{
		Row->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 22.f, 0.f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 10.f, 0.f)
			[
				IconImage("ico_info", 18.f, Alert())
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				SNew(STextBlock).Text(Warning).Font(Caption(11, 110)).ColorAndOpacity(Alert())
			]
		];
	}
	Row->AddSlot().AutoWidth()
	[
		Button(LOCTEXT("Quit", "ESCI DAL GIOCO"), FSimpleDelegate::CreateLambda([this]() { OnQuit.ExecuteIfBound(); }), false)
	];
	return Row;
}

TSharedRef<SWidget> SBFPauseMenu::MakeHints(bool bInLobby)
{
	return SNew(SBox)
		.HeightOverride(56.f)
		.Padding(FMargin(BFPauseMenu::PageMargin, 0.f))
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				KeyHint({ LOCTEXT("KeyUp", "\u2191"), LOCTEXT("KeyDown", "\u2193") }, LOCTEXT("HintOption", "SCEGLI"))
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				KeyHint({ LOCTEXT("KeyLeft", "\u2190"), LOCTEXT("KeyRight", "\u2192") }, LOCTEXT("HintValue", "CAMBIA VALORE"))
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				KeyHint({ LOCTEXT("KeyReset", "R") }, LOCTEXT("HintReset", "VALORE INIZIALE"))
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				KeyHint({ LOCTEXT("KeyEsc", "ESC") }, bInLobby ? LOCTEXT("HintClose", "CHIUDI") : LOCTEXT("HintResume", "TORNA IN GIOCO"))
			]
		];
}

FReply SBFPauseMenu::OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent)
{
	const FKey Key = InKeyEvent.GetKey();
	if (Key == EKeys::Escape || Key == EKeys::P || Key == EKeys::O || Key == EKeys::Gamepad_FaceButton_Right || Key == EKeys::Gamepad_Special_Right)
	{
		OnResume.ExecuteIfBound();
		return FReply::Handled();
	}
	if (Key == EKeys::Up || Key == EKeys::W || Key == EKeys::Gamepad_DPad_Up)
	{
		Selected = BFPauseMenu::Wrap(Selected - 1, Options.Num());
		return FReply::Handled();
	}
	if (Key == EKeys::Down || Key == EKeys::S || Key == EKeys::Gamepad_DPad_Down)
	{
		Selected = BFPauseMenu::Wrap(Selected + 1, Options.Num());
		return FReply::Handled();
	}
	if (Key == EKeys::Left || Key == EKeys::A || Key == EKeys::Gamepad_DPad_Left)
	{
		Options[Selected].Step(-1);
		return FReply::Handled();
	}
	if (Key == EKeys::Right || Key == EKeys::D || Key == EKeys::Gamepad_DPad_Right)
	{
		Options[Selected].Step(1);
		return FReply::Handled();
	}
	if (Key == EKeys::R || Key == EKeys::Gamepad_FaceButton_Top)
	{
		ResetOption(Selected);
		return FReply::Handled();
	}
	return FReply::Unhandled();
}

void SBFPauseMenu::SelectOption(int32 Index)
{
	if (Options.IsValidIndex(Index))
	{
		Selected = Index;
	}
}

void SBFPauseMenu::ResetOption(int32 Index)
{
	if (Options.IsValidIndex(Index))
	{
		Options[Index].Reset();
	}
}

#undef LOCTEXT_NAMESPACE
