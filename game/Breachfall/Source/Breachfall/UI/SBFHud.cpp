#include "UI/SBFHud.h"

#include "Camera/PlayerCameraManager.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "Game/BFMatchState.h"
#include "Player/BFCharacter.h"
#include "Player/BFPlayerController.h"
#include "Rendering/DrawElements.h"
#include "UI/BFStyle.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SLeafWidget.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "SBFHud"

using namespace BFStyle;

namespace BFHudView
{
	constexpr float PageMargin = 48.f;

	/** The strip shows this many degrees around the direction the player looks in. */
	constexpr float CompassDegrees = 120.f;
}

/** A soft round shadow, darkest in the middle of the widget. Centred on a corner of the screen it reads as a lens
 *  vignette, not as a stain, and the white text over it reads even on a sunlit floor. */
class SBFShade : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SBFShade) : _Strength(0.5f) { _Visibility = EVisibility::HitTestInvisible; }
		/** Opacity in the middle. */
		SLATE_ARGUMENT(float, Strength)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs)
	{
		Strength = InArgs._Strength;
		SetCanTick(false);
	}

	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D::ZeroVector; }

	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override
	{
		constexpr int32 Steps = 48;
		const FVector2f Half = 0.5f * FVector2f(AllottedGeometry.GetLocalSize());
		// three cones, one inside the other, add up to a bell with no visible tip
		const FLinearColor Middle = Hex(0x05080B, Strength / 3.f * InWidgetStyle.GetColorAndOpacityTint().A);
		for (const float Reach : { 1.f, 0.74f, 0.48f })
		{
			TArray<FVector2f> Rim;
			Rim.Reserve(Steps + 1);
			for (int32 Step = 0; Step <= Steps; ++Step)
			{
				const float Angle = UE_TWO_PI * Step / Steps;
				Rim.Add(Half + Half * Reach * FVector2f(FMath::Cos(Angle), FMath::Sin(Angle)));
			}
			PaintFan(OutDrawElements, LayerId, AllottedGeometry, Half, Rim, Middle, Middle.CopyWithNewOpacity(0.f));
		}
		return LayerId;
	}

private:
	float Strength = 0.5f;
};

/** The compass: a strip of the compass card that slides under a fixed azure needle. */
class SBFCompass : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SBFCompass) : _Yaw(0.f), _Marks(nullptr), _Pings(nullptr) { _Visibility = EVisibility::HitTestInvisible; }
		SLATE_ATTRIBUTE(float, Yaw)
		/** Directions (yaw) of the identified enemies. */
		SLATE_ARGUMENT(const TArray<float>*, Marks)
		/** Directions of the places the comrades have pointed out. */
		SLATE_ARGUMENT(const TArray<float>*, Pings)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs)
	{
		Yaw = InArgs._Yaw;
		Marks = InArgs._Marks;
		Pings = InArgs._Pings;
	}

	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(620.0, 48.0); }

	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override
	{
		const FVector2f Size = FVector2f(AllottedGeometry.GetLocalSize());
		const float Middle = 0.5f * Size.X;
		const float Heading = FRotator::ClampAxis(Yaw.Get());
		const float Half = 0.5f * BFHudView::CompassDegrees;
		const float PixelsPerDegree = Size.X / BFHudView::CompassDegrees;
		const FLinearColor Shadow(0.f, 0.f, 0.f, 0.6f);

		auto Box = [&](int32 Layer, float X, float Y, float W, float H, const FLinearColor& Color)
		{
			FSlateDrawElement::MakeBox(OutDrawElements, Layer, AllottedGeometry.ToPaintGeometry(FVector2f(W, H), FSlateLayoutTransform(FVector2f(X, Y))),
				&Get().White, ESlateDrawEffect::None, Color);
		};
		auto Text = [&](const FText& Label, const FSlateFontInfo& Face, float X, float Y, const FLinearColor& Color)
		{
			const FVector2f TextSize = FVector2f(FSlateApplication::Get().GetRenderer()->GetFontMeasureService()->Measure(Label, Face));
			for (const bool bShadow : { true, false })
			{
				const float Offset = bShadow ? 1.f : 0.f;
				FSlateDrawElement::MakeText(OutDrawElements, LayerId + (bShadow ? 1 : 2),
					AllottedGeometry.ToPaintGeometry(TextSize, FSlateLayoutTransform(FVector2f(X - 0.5f * TextSize.X + Offset, Y + Offset))),
					Label, Face, ESlateDrawEffect::None, bShadow ? Shadow.CopyWithNewOpacity(Shadow.A * Color.A) : Color);
			}
		};

		const FSlateFontInfo Names = Heading_(15);
		const FSlateFontInfo Numbers = Caption(9, 60);
		for (int32 Mark = FMath::CeilToInt32((Heading - Half) / 5.f) * 5; Mark <= Heading + Half; Mark += 5)
		{
			const float X = Middle + (Mark - Heading) * PixelsPerDegree;
			const float Fade = FMath::Clamp(1.9f * (1.f - FMath::Abs(X - Middle) / Middle), 0.f, 1.f);
			const int32 Degrees = SBFHud::Bearing(static_cast<float>(Mark));
			const FText Name = SBFHud::DirectionName(Degrees);
			const bool bLabelled = Degrees % 15 == 0;
			const float Height = !Name.IsEmpty() ? 11.f : bLabelled ? 8.f : 5.f;
			const float Opacity = Fade * (!Name.IsEmpty() ? 1.f : bLabelled ? 0.75f : 0.45f);
			const float Left = FMath::RoundToFloat(X) - 1.f;
			Box(LayerId + 1, Left + 1.f, 9.f, 2.f, Height, Shadow.CopyWithNewOpacity(Shadow.A * Opacity));
			Box(LayerId + 2, Left, 8.f, 2.f, Height, Ink().CopyWithNewOpacity(Opacity));
			if (!Name.IsEmpty())
			{
				Text(Name, Names, X, 21.f, Ink().CopyWithNewOpacity(Fade));
			}
			else if (bLabelled)
			{
				Text(FText::AsNumber(Degrees), Numbers, X, 24.f, Hex(0xC3CED8, 0.8f * Fade));
			}
		}

		// the identified enemies: red needles under the strip
		for (const float Mark : Marks ? *Marks : TArray<float>())
		{
			const float X = Middle + FRotator::NormalizeAxis(Mark - Heading) * PixelsPerDegree;
			if (X > 0.f && X < Size.X)
			{
				const FLinearColor Red = Alert().CopyWithNewOpacity(FMath::Clamp(3.f * (1.f - FMath::Abs(X - Middle) / Middle), 0.f, 1.f));
				PaintFan(OutDrawElements, LayerId + 3, AllottedGeometry, FVector2f(X, 8.f), TArray<FVector2f>({ FVector2f(X + 5.f, 20.f), FVector2f(X, 17.f), FVector2f(X - 5.f, 20.f) }), Red, Red);
			}
		}

		// the places pointed out: small azure diamonds
		for (const float Mark : Pings ? *Pings : TArray<float>())
		{
			const float X = Middle + FRotator::NormalizeAxis(Mark - Heading) * PixelsPerDegree;
			if (X > 0.f && X < Size.X)
			{
				const FLinearColor Blue = Accent().CopyWithNewOpacity(FMath::Clamp(3.f * (1.f - FMath::Abs(X - Middle) / Middle), 0.f, 1.f));
				PaintFan(OutDrawElements, LayerId + 3, AllottedGeometry, FVector2f(X, 9.f), TArray<FVector2f>({ FVector2f(X + 4.5f, 14.f), FVector2f(X, 19.f), FVector2f(X - 4.5f, 14.f) }), Blue, Blue);
			}
		}

		// the needle: it points at the direction the player looks in
		const FVector2f Tip(Middle, 9.f);
		PaintFan(OutDrawElements, LayerId + 3, AllottedGeometry, Tip + FVector2f(0.f, 1.5f), TArray<FVector2f>({ FVector2f(Middle - 7.f, -1.f), FVector2f(Middle + 7.f, -1.f) }), Shadow, Shadow);
		PaintFan(OutDrawElements, LayerId + 4, AllottedGeometry, Tip, TArray<FVector2f>({ FVector2f(Middle - 5.5f, 0.f), FVector2f(Middle + 5.5f, 0.f) }), Accent(), Accent());
		return LayerId + 4;
	}

private:
	static FSlateFontInfo Heading_(int32 Size) { return BFStyle::Heading(Size, 40); }

	TAttribute<float> Yaw;
	const TArray<float>* Marks = nullptr;
	const TArray<float>* Pings = nullptr;
};

int32 SBFHud::Bearing(float Yaw)
{
	const int32 Degrees = FMath::RoundToInt32(Yaw) % 360;
	return Degrees < 0 ? Degrees + 360 : Degrees;
}

FText SBFHud::DirectionName(int32 Bearing)
{
	switch (Bearing)
	{
	case 0: return LOCTEXT("North", "N");
	case 45: return LOCTEXT("NorthEast", "NE");
	case 90: return LOCTEXT("East", "E");
	case 135: return LOCTEXT("SouthEast", "SE");
	case 180: return LOCTEXT("South", "S");
	case 225: return LOCTEXT("SouthWest", "SO");
	case 270: return LOCTEXT("West", "O");
	case 315: return LOCTEXT("NorthWest", "NO");
	default: return FText::GetEmpty();
	}
}

const ABFPlayerController* SBFHud::GetPlayer() const
{
	return Cast<ABFPlayerController>(Owner.Get());
}

void SBFHud::Construct(const FArguments& InArgs)
{
	Owner = InArgs._Owner;

	using EScreen = FBFMissionView::EScreen;
	auto On = [this](EScreen Screen)
	{
		return TAttribute<EVisibility>::CreateLambda([this, Screen]() { return View.Screen == Screen ? EVisibility::HitTestInvisible : EVisibility::Hidden; });
	};
	auto Part = [this](const FVector2D& Size, void (SBFHud::*Paint)(const FPainter&, const FVector2f&) const)
	{
		return SNew(SBFPainted).Size(Size).Paint(SBFPainted::FPaint([this, Paint](const FPainter& P, const FVector2f& Area) { (this->*Paint)(P, Area); }));
	};

	ChildSlot
	[
		SNew(SOverlay)
		.Visibility_Lambda([this]() { return View.Screen == EScreen::Nothing ? EVisibility::Hidden : EVisibility::HitTestInvisible; })
		// the edges that carry text are a little darker, like a vignette: white has to read over the sky too
		+ SOverlay::Slot().VAlign(VAlign_Top)
		[
			SNew(SBox).HeightOverride_Lambda([this]() { return View.bMission ? 200.f : 150.f; })
			[
				SNew(SBFScrim).Alphas({ 0.58f, 0.42f, 0.23f, 0.08f, 0.f })
			]
		]
		+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Bottom).Padding(FMargin(-560.f, 0.f, 0.f, -300.f))
		[
			SNew(SBox).WidthOverride(1120.f).HeightOverride(600.f).Visibility(On(EScreen::Operator))
			[
				SNew(SBFShade).Strength(0.8f)
			]
		]
		+ SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Bottom).Padding(FMargin(0.f, 0.f, -620.f, -300.f))
		[
			SNew(SBox).WidthOverride(1360.f).HeightOverride(600.f)
			.Visibility_Lambda([this]() { return View.Screen == EScreen::Operator && View.bMission && (!View.bOut || View.bWatching) ? EVisibility::HitTestInvisible : EVisibility::Hidden; })
			[
				SNew(SBFShade).Strength(0.8f)
			]
		]
		// the screen of the drone or of the camera, under everything else
		+ SOverlay::Slot()
		[
			SNew(SBox).Visibility(On(EScreen::Device))
			[
				Part(FVector2D::ZeroVector, &SBFHud::PaintDevice)
			]
		]
		+ SOverlay::Slot()
		[
			Part(FVector2D::ZeroVector, &SBFHud::PaintMarks)
		]
		+ SOverlay::Slot()
		[
			Part(FVector2D::ZeroVector, &SBFHud::PaintObjective)
		]
		+ SOverlay::Slot()
		[
			Part(FVector2D::ZeroVector, &SBFHud::PaintPings)
		]
		+ SOverlay::Slot()
		[
			SNew(SBox).Visibility(On(EScreen::Replay))
			[
				Part(FVector2D::ZeroVector, &SBFHud::PaintReplay)
			]
		]
		+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Center).Padding(FMargin(BFHudView::PageMargin, 160.f, 0.f, 0.f))
		[
			Part(FVector2D(420.0, 190.0), &SBFHud::PaintCalls)
		]
		+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Top).Padding(FMargin(0.f, 20.f, 0.f, 0.f))
		[
			Part(FVector2D(1000.0, 156.0), &SBFHud::PaintBar)
		]
		+ SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Top).Padding(FMargin(0.f, 26.f, BFHudView::PageMargin, 0.f))
		[
			Part(FVector2D(440.0, 200.0), &SBFHud::PaintFeed)
		]
		+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Top)
		.Padding(TAttribute<FMargin>::CreateLambda([this]() { return FMargin(0.f, View.bMission ? 100.f : 26.f, 0.f, 0.f); }))
		[
			SNew(SBFCompass).Yaw_Lambda([this]() { return ViewYaw; }).Marks(&SpotBearings).Pings(&PingBearings)
		]
		+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Bottom).Padding(FMargin(BFHudView::PageMargin, 0.f, 0.f, 40.f))
		[
			Part(FVector2D(420.0, 130.0), &SBFHud::PaintVitals)
		]
		+ SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Bottom).Padding(FMargin(0.f, 0.f, BFHudView::PageMargin, 40.f))
		[
			Part(FVector2D(560.0, 110.0), &SBFHud::PaintLoadout)
		]
		// under the crosshair: padding on one side of a centred slot moves it by half
		+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center).Padding(FMargin(0.f, 150.f, 0.f, 0.f))
		[
			MakePrompt()
		]
		+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center).Padding(FMargin(0.f, 160.f, 0.f, 0.f))
		[
			Part(FVector2D(380.0, 54.0), &SBFHud::PaintWork)
		]
		+ SOverlay::Slot()
		[
			Part(FVector2D::ZeroVector, &SBFHud::PaintNews)
		]
		+ SOverlay::Slot()
		[
			Part(FVector2D::ZeroVector, &SBFHud::PaintWheel)
		]
		+ SOverlay::Slot()
		[
			Part(FVector2D::ZeroVector, &SBFHud::PaintScoreboard)
		]
	];
}

TSharedRef<SWidget> SBFHud::MakePrompt()
{
	return SAssignNew(Prompt, SBFCut)
		.RenderOpacity(0.f)
		.Cut(8.f)
		.Fill(Hex(0x0B1117, 0.74f))
		.Outline(Hex(0xCFE6F7, 0.16f))
		.Padding(FMargin(9.f, 6.f, 16.f, 7.f))
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 10.f, 0.f)
			[
				KeyCap(TAttribute<FText>::CreateLambda([this]() { return PromptKey; }))
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				ShadowText(TAttribute<FText>::CreateLambda([this]() { return PromptText; }), Strong(13), Ink())
			]
		];
}

void SBFHud::Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime)
{
	SCompoundWidget::Tick(AllottedGeometry, InCurrentTime, InDeltaTime);
	const ABFPlayerController* Player = GetPlayer();
	View.Read(Player, InDeltaTime);
	Time += InDeltaTime;

	const ABFCharacter* Operator = View.Operator;
	const bool bTired = Operator && Operator->GetStamina() < 0.995f;
	Breath = FMath::FInterpTo(Breath, bTired ? 1.f : 0.f, InDeltaTime, bTired ? 8.f : 2.f);
	if (Operator)
	{
		const float Health = Operator->GetHealth();
		if (HealthOf != Operator)
		{
			HealthOf = Operator; // somebody else's eyes: nothing has been lost in between
			HealthShown = Health;
		}
		HealthShown = Health >= HealthShown || Operator->GetWoundAge() > 0.45f ? FMath::FInterpTo(HealthShown, Health, InDeltaTime, 9.f) : HealthShown;
	}

	// on a rope the way in comes before letting go
	const bool bThing = Operator && Operator->GetFocusedInteractable() && !(Operator->IsOnRope() && Operator->CanVaultNow());
	const bool bPrompt = Operator && !View.bWorking && (bThing || Operator->CanVaultNow());
	if (bPrompt)
	{
		// kept while it fades out
		PromptKey = bThing ? LOCTEXT("KeyInteract", "F") : LOCTEXT("KeyVault", "SPAZIO");
		PromptText = bThing ? Operator->GetFocusedPrompt() : Operator->GetVaultPrompt();
	}
	Prompt->SetRenderOpacity(FMath::FInterpTo(Prompt->GetRenderOpacity(), bPrompt ? 1.f : 0.f, InDeltaTime, bPrompt ? 22.f : 12.f));

	// the identified enemies: where they fall on the screen and on the compass
	Spots.Reset();
	PingSpots.Reset();
	PingBearings.Reset();
	ObjectiveSpots.Reset();
	MateSpots.Reset();
	SpotBearings.Reset();
	const APlayerCameraManager* Camera = Player ? Player->PlayerCameraManager.Get() : nullptr;
	if (!Camera)
	{
		return;
	}
	ViewYaw = static_cast<float>(Camera->GetCameraRotation().Yaw);
	int32 ViewX = 0;
	int32 ViewY = 0;
	Player->GetViewportSize(ViewX, ViewY);
	const double ToLocal = ViewX > 0 ? AllottedGeometry.GetLocalSize().X / ViewX : 1.0;
	if (View.Screen == FBFMissionView::EScreen::Replay)
	{
		return; // what is known now has no place in what happened then
	}
	for (const FBFPing& Ping : View.Pings)
	{
		FVector2D Screen = FVector2D::ZeroVector;
		FPingSpot& Spot = PingSpots.AddDefaulted_GetRef();
		Spot.bInView = Player->ProjectWorldLocationToScreen(Ping.Location, Screen, false);
		Spot.Where = FVector2f(Screen * ToLocal);
		Spot.By = Ping.By;
		Spot.Phrase = Ping.Phrase;
		Spot.Metres = static_cast<float>(FVector::Dist(Camera->GetCameraLocation(), Ping.Location)) / 100.f;
		Spot.Age = static_cast<float>(View.Now - Ping.Time);
		PingBearings.Add(static_cast<float>((FVector(Ping.Location) - Camera->GetCameraLocation()).Rotation().Yaw));
	}
	const ABFMatchState* Match = ABFMatchState::Get(Player);
	for (const FBFMark& Mark : View.Marks)
	{
		const FVector Point = FVector(Mark.Location) + FVector(0.f, 0.f, Mark.bMachine ? 20.f : 108.f); // over the head
		FVector2D Screen = FVector2D::ZeroVector;
		FMarkSpot& Spot = Spots.AddDefaulted_GetRef();
		Spot.bInView = Player->ProjectWorldLocationToScreen(Point, Screen, false);
		Spot.Where = FVector2f(Screen * ToLocal);
		Spot.Name = Mark.Name;
		Spot.Metres = static_cast<float>(FVector::Dist(Camera->GetCameraLocation(), Mark.Location)) / 100.f;
		Spot.Left = Match ? static_cast<float>(Mark.Until - Match->GetServerWorldTimeSeconds()) : 0.f;
		Spot.bMachine = Mark.bMachine;
		SpotBearings.Add(static_cast<float>((FVector(Mark.Location) - Camera->GetCameraLocation()).Rotation().Yaw));
	}
	for (const FBFObjectivePoint& Point : View.Objectives)
	{
		FVector2D Screen = FVector2D::ZeroVector;
		FObjectiveSpot& Spot = ObjectiveSpots.AddDefaulted_GetRef();
		Spot.bInView = Player->ProjectWorldLocationToScreen(Point.Location + FVector(0.f, 0.f, Point.bDefuser ? 28.f : 36.f), Screen, false);
		Spot.Where = FVector2f(Screen * ToLocal);
		Spot.Letter = Point.Letter;
		Spot.Symbol = Point.Symbol;
		Spot.Metres = static_cast<float>(FVector::Dist(Camera->GetCameraLocation(), Point.Location)) / 100.f;
		Spot.bDefuser = Point.bDefuser;
		Spot.bHot = Point.bHot;
	}
	for (const FBFDownedMate& Mate : View.DownedMates)
	{
		FVector2D Screen = FVector2D::ZeroVector;
		FMateSpot& Spot = MateSpots.AddDefaulted_GetRef();
		Spot.bInView = Player->ProjectWorldLocationToScreen(Mate.Location + FVector(0.f, 0.f, 45.f), Screen, false);
		Spot.Where = FVector2f(Screen * ToLocal);
		Spot.Name = FText::FromName(Mate.Callsign);
		Spot.Metres = static_cast<float>(FVector::Dist(Camera->GetCameraLocation(), Mate.Location)) / 100.f;
		Spot.Blood = Mate.Blood;
		Spot.bHelped = Mate.bHelped;
	}
}

#undef LOCTEXT_NAMESPACE
