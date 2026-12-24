#include "UI/BFStyle.h"

#include "Brushes/SlateImageBrush.h"
#include "Brushes/SlateNoResource.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/Paths.h"
#include "Rendering/DrawElements.h"
#include "Rendering/RenderingCommon.h"
#include "Styling/CoreStyle.h"
#include "Textures/SlateShaderResource.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SNullWidget.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

namespace BFStyle
{
	FLinearColor Hex(uint32 RGB, float Alpha)
	{
		FLinearColor Color = FLinearColor::FromSRGBColor(FColor((RGB >> 16) & 0xFF, (RGB >> 8) & 0xFF, RGB & 0xFF, 0xFF));
		Color.A = Alpha;
		return Color;
	}

	FLinearColor Ink() { return Hex(0xEEF3F7); }
	FLinearColor Muted() { return Hex(0x98A6B3); }
	FLinearColor Faint() { return Hex(0x5D6B78); }
	FLinearColor Bar() { return Hex(0x070B0F, 0.95f); }
	FLinearColor Panel() { return Hex(0x0D1319, 0.94f); }
	FLinearColor PanelHover() { return Hex(0x151E27, 0.97f); }
	FLinearColor Raised() { return Hex(0x18232D); }
	FLinearColor Line() { return Hex(0xCFE6F7, 0.13f); }
	FLinearColor LineStrong() { return Hex(0xCFE6F7, 0.42f); }
	FLinearColor Accent() { return Hex(0x45B6F5); }
	FLinearColor AccentHover() { return Hex(0x7DCDF9); }
	FLinearColor AccentPressed() { return Hex(0x2A96D6); }
	FLinearColor AccentSoft() { return Hex(0x45B6F5, 0.16f); }
	FLinearColor OnAccent() { return Hex(0x041522); }
	FLinearColor Ready() { return Hex(0x6FD69B); }
	FLinearColor Alert() { return Hex(0xE5533D); }

	FSlateFontInfo Font(FName Typeface, int32 Size, int32 LetterSpacing)
	{
		FSlateFontInfo Info = FCoreStyle::GetDefaultFontStyle(Typeface, Size);
		Info.LetterSpacing = LetterSpacing;
		return Info;
	}

	FSlateFontInfo Heading(int32 Size, int32 LetterSpacing) { return Font("BoldCondensed", Size, LetterSpacing); }
	FSlateFontInfo Caption(int32 Size, int32 LetterSpacing) { return Font("BoldCondensed", Size, LetterSpacing); }
	FSlateFontInfo Body(int32 Size) { return Font("Regular", Size); }
	FSlateFontInfo Strong(int32 Size) { return Font("Medium", Size); }
	FSlateFontInfo Mono(int32 Size, int32 LetterSpacing) { return Font("Mono", Size, LetterSpacing); }

	const FSlateBrush* Icon(FName Name)
	{
		// vector brushes: Slate rasterises the SVG again for every size it is drawn at
		static TMap<FName, TUniquePtr<FSlateVectorImageBrush>> Brushes;
		TUniquePtr<FSlateVectorImageBrush>& Brush = Brushes.FindOrAdd(Name);
		if (!Brush)
		{
			const FString File = FPaths::ConvertRelativePathToFull(FPaths::ProjectContentDir() / TEXT("UI/Svg") / Name.ToString() + TEXT(".svg"));
			Brush = MakeUnique<FSlateVectorImageBrush>(File, FVector2f(24.f, 24.f));
		}
		return Brush.Get();
	}

	FName RoleIcon(const FText& Role)
	{
		const FString Key = Role.ToString();
		if (Key.StartsWith(TEXT("SFOND")))
		{
			return "role_breach";
		}
		if (Key.StartsWith(TEXT("RICOGN")))
		{
			return "role_recon";
		}
		if (Key.StartsWith(TEXT("SUPPORT")))
		{
			return "role_support";
		}
		if (Key.StartsWith(TEXT("DIFES")))
		{
			return "role_defense";
		}
		return "role_assault";
	}

	float WindBearing(const FText& Callsign)
	{
		struct FWind
		{
			const TCHAR* Name;
			float Bearing;
		};
		// the winds of the Mediterranean, by where they blow from
		static const FWind Winds[] = {
			{ TEXT("TRAMONTANA"), 0.f }, { TEXT("GRECALE"), 45.f }, { TEXT("BORA"), 67.5f }, { TEXT("LEVANTE"), 90.f },
			{ TEXT("SCIROCCO"), 135.f }, { TEXT("OSTRO"), 180.f }, { TEXT("LIBECCIO"), 225.f }, { TEXT("PONENTE"), 270.f },
			{ TEXT("MAESTRALE"), 315.f } };
		const FString Key = Callsign.ToString();
		for (const FWind& Wind : Winds)
		{
			if (Key.Equals(Wind.Name, ESearchCase::IgnoreCase))
			{
				return Wind.Bearing;
			}
		}
		return 0.f;
	}

	FText GameVersion()
	{
		FString Version;
		GConfig->GetString(TEXT("/Script/EngineSettings.GeneralProjectSettings"), TEXT("ProjectVersion"), Version, GGameIni);
		return FText::FromString(Version);
	}

	FText Grouped(int64 Value)
	{
		FString Digits = FString::Printf(TEXT("%lld"), Value < 0 ? -Value : Value);
		for (int32 At = Digits.Len() - 3; At > 0; At -= 3)
		{
			Digits.InsertAt(At, TEXT('.'));
		}
		return FText::FromString((Value < 0 ? FString(TEXT("\u2212")) : FString()) + Digits);
	}

	// Square box. FSlateRoundedBoxBrush(Fill, Outline, Width) rounds the corners by half the height
	// (pill shape): the style has no round corners anywhere.
	static FSlateRoundedBoxBrush Sharp(const FLinearColor& Fill, const FVector2f& ImageSize = FVector2f::ZeroVector)
	{
		FSlateRoundedBoxBrush Brush(Fill, 0.f, ImageSize);
		Brush.OutlineSettings = FSlateBrushOutlineSettings(0.f, FSlateColor(FLinearColor::Transparent), 0.f);
		return Brush;
	}

	FSet::FSet()
		: White(FLinearColor::White)
	{
		Bare = FButtonStyle();
		Bare.SetNormal(FSlateNoResource());
		Bare.SetHovered(FSlateNoResource());
		Bare.SetPressed(FSlateNoResource());
		Bare.SetDisabled(FSlateNoResource());
		Bare.SetNormalPadding(FMargin(0.f));
		Bare.SetPressedPadding(FMargin(0.f));

		Flat = Bare;
		Flat.SetHovered(Sharp(Hex(0xCFE6F7, 0.08f)));
		Flat.SetPressed(Sharp(Hex(0xCFE6F7, 0.14f)));

		Slider = FSliderStyle();
		// only the handle: the track behind it is a Progress bar, filled up to the value
		Slider.SetNormalBarImage(FSlateNoResource());
		Slider.SetHoveredBarImage(FSlateNoResource());
		Slider.SetDisabledBarImage(FSlateNoResource());
		Slider.SetNormalThumbImage(Sharp(Ink(), FVector2f(5.f, 18.f)));
		Slider.SetHoveredThumbImage(Sharp(AccentHover(), FVector2f(5.f, 18.f)));
		Slider.SetDisabledThumbImage(Sharp(Faint(), FVector2f(5.f, 18.f)));
		Slider.SetBarThickness(3.f);
	}

	const FSet& Get()
	{
		static const FSet Set;
		return Set;
	}

	TSharedRef<SWidget> Solid(const TAttribute<FLinearColor>& Color, float Width, float Height)
	{
		const TAttribute<FSlateColor> Tint = Color.IsBound() ? TAttribute<FSlateColor>::CreateLambda([Color]() { return FSlateColor(Color.Get()); })
			: TAttribute<FSlateColor>(FSlateColor(Color.Get()));
		TSharedRef<SBox> Box = SNew(SBox)
			[
				SNew(SImage).Image(&Get().White).ColorAndOpacity(Tint)
			];
		if (Width > 0.f)
		{
			Box->SetWidthOverride(Width);
		}
		if (Height > 0.f)
		{
			Box->SetHeightOverride(Height);
		}
		return Box;
	}

	TSharedRef<SWidget> IconImage(FName Name, float Size, const TAttribute<FSlateColor>& Color)
	{
		return SNew(SBox)
			.WidthOverride(Size)
			.HeightOverride(Size)
			[
				SNew(SImage).Image(Icon(Name)).ColorAndOpacity(Color)
			];
	}

	TSharedRef<SWidget> WindBadge(float BearingDegrees, float Size, const TAttribute<FSlateColor>& Color)
	{
		return SNew(SBox)
			.WidthOverride(Size)
			.HeightOverride(Size)
			[
				SNew(SOverlay)
				+ SOverlay::Slot()
				[
					SNew(SImage).Image(Icon("wind_ring")).ColorAndOpacity(Color)
				]
				+ SOverlay::Slot()
				[
					SNew(SImage)
					.Image(Icon("wind_needle"))
					.ColorAndOpacity(Color)
					.RenderTransform(FSlateRenderTransform(FQuat2f(FMath::DegreesToRadians(BearingDegrees))))
					.RenderTransformPivot(FVector2D(0.5, 0.5))
				]
			];
	}

	/** Arrow keys: by how many degrees the arrow symbol, which points right, must be turned. */
	static TOptional<float> ArrowKeyAngle(const FText& Key)
	{
		const FString& Name = Key.ToString();
		if (Name.Len() == 1)
		{
			switch (Name[0])
			{
			case TEXT('\u2190'): return 180.f;
			case TEXT('\u2191'): return -90.f;
			case TEXT('\u2192'): return 0.f;
			case TEXT('\u2193'): return 90.f;
			default: break;
			}
		}
		return {};
	}

	TSharedRef<SWidget> KeyCap(const TAttribute<FText>& Key, bool bOnAccent)
	{
		const FLinearColor Color = bOnAccent ? OnAccent() : Ink();
		TSharedPtr<SWidget> Legend;
		if (const TOptional<float> Angle = ArrowKeyAngle(Key.Get()))
		{
			Legend = SNew(SBox)
				.WidthOverride(12.f)
				.HeightOverride(14.f)
				.VAlign(VAlign_Center)
				[
					SNew(SBox)
					.HeightOverride(12.f)
					[
						SNew(SImage)
						.Image(Icon("ico_arrow"))
						.ColorAndOpacity(Color)
						.RenderTransform(FSlateRenderTransform(FQuat2f(FMath::DegreesToRadians(Angle.GetValue()))))
						.RenderTransformPivot(FVector2D(0.5, 0.5))
					]
				];
		}
		else
		{
			Legend = SNew(STextBlock).Text(Key).Font(Caption(10, 80)).ColorAndOpacity(Color);
		}
		return SNew(SBFCut)
			.Cut(5.f)
			.Fill(bOnAccent ? Hex(0x041522, 0.14f) : Hex(0x1A2631, 0.96f))
			.Outline(bOnAccent ? Hex(0x041522, 0.55f) : Hex(0xCFE6F7, 0.26f))
			.Padding(FMargin(7.f, 2.f, 8.f, 3.f))
			[
				Legend.ToSharedRef()
			];
	}

	TSharedRef<SWidget> KeyHint(const TArray<FText>& Keys, const FText& Action)
	{
		TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox);
		for (const FText& Key : Keys)
		{
			Row->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 5.f, 0.f)
			[
				KeyCap(Key)
			];
		}
		Row->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(4.f, 0.f, 26.f, 0.f)
		[
			ShadowText(Action, Caption(11, 130), Hex(0xC3CED8))
		];
		return Row;
	}

	TSharedRef<SWidget> Chip(const TAttribute<FText>& Text, const FLinearColor& Background, const FLinearColor& Foreground)
	{
		return SNew(SBFCut)
			.Cut(6.f)
			.Fill(Background)
			.Padding(FMargin(8.f, 2.f, 10.f, 3.f))
			[
				SNew(STextBlock).Text(Text).Font(Caption(10, 140)).ColorAndOpacity(Foreground)
			];
	}

	/** A bar filled from the left by Fraction. */
	static TSharedRef<SWidget> Gauge(const TAttribute<float>& Fraction, const FLinearColor& Fill)
	{
		return SNew(SOverlay)
			+ SOverlay::Slot()
			[
				Solid(Hex(0xCFE6F7, 0.14f))
			]
			+ SOverlay::Slot()
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(TAttribute<float>::CreateLambda([Fraction]() { return FMath::Clamp(Fraction.Get(), 0.f, 1.f); }))
				[
					Solid(Fill)
				]
				+ SHorizontalBox::Slot().FillWidth(TAttribute<float>::CreateLambda([Fraction]() { return 1.f - FMath::Clamp(Fraction.Get(), 0.f, 1.f); }))
				[
					SNullWidget::NullWidget
				]
			];
	}

	TSharedRef<SWidget> Progress(TAttribute<float> Fraction, float Height, const FLinearColor& Fill)
	{
		return SNew(SBox).HeightOverride(Height)
			[
				Gauge(Fraction, Fill)
			];
	}

	TSharedRef<SWidget> Segments(TAttribute<float> Fraction, int32 Count, float Height, const FLinearColor& Fill)
	{
		TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox);
		for (int32 Index = 0; Index < Count; ++Index)
		{
			const TAttribute<float> Part = TAttribute<float>::CreateLambda([Fraction, Index, Count]()
			{
				return FMath::Clamp(Fraction.Get() * Count - Index, 0.f, 1.f);
			});
			Row->AddSlot().FillWidth(1.f).Padding(FMargin(0.f, 0.f, Index + 1 < Count ? 3.f : 0.f, 0.f))
			[
				Progress(Part, Height, Fill)
			];
		}
		return Row;
	}

	TSharedRef<SWidget> ShadowText(const TAttribute<FText>& Text, const FSlateFontInfo& Face, const TAttribute<FSlateColor>& Color)
	{
		return SNew(STextBlock)
			.Text(Text)
			.Font(Face)
			.ColorAndOpacity(Color)
			.OverflowPolicy(ETextOverflowPolicy::Ellipsis)
			.ShadowOffset(FVector2D(1.0, 1.0))
			.ShadowColorAndOpacity(FLinearColor(0.f, 0.f, 0.f, 0.7f));
	}

	TSharedRef<SWidget> Clickable(FSimpleDelegate OnClicked, const TSharedRef<SWidget>& Content)
	{
		// not focusable: the keyboard stays with the menu, so INVIO always means what the hints say
		return SNew(SButton)
			.ButtonStyle(&Get().Bare)
			.ContentPadding(FMargin(0.f))
			.IsFocusable(false)
			.OnClicked_Lambda([OnClicked]() { OnClicked.ExecuteIfBound(); return FReply::Handled(); })
			[
				Content
			];
	}

	TSharedRef<SWidget> CutButton(float Cut, bool bPrimary, FSimpleDelegate OnClicked, const TSharedRef<SWidget>& Content, const FMargin& Padding)
	{
		// the surface reads the button's state every frame
		const TSharedRef<TWeakPtr<SButton>> Weak = MakeShared<TWeakPtr<SButton>>();
		const TSharedRef<SButton> Button = SNew(SButton)
			.ButtonStyle(&Get().Bare)
			.ContentPadding(FMargin(0.f))
			.IsFocusable(false)
			.OnClicked_Lambda([OnClicked]() { OnClicked.ExecuteIfBound(); return FReply::Handled(); })
			[
				SNew(SBFCut)
				.Cut(Cut)
				.CutBottom(bPrimary ? Cut : 0.f)
				.Padding(Padding)
				.Fill_Lambda([Weak, bPrimary]()
				{
					const TSharedPtr<SButton> Pinned = Weak->Pin();
					const bool bPressed = Pinned && Pinned->IsPressed();
					const bool bHovered = Pinned && Pinned->IsHovered();
					if (bPrimary)
					{
						return bPressed ? AccentPressed() : bHovered ? AccentHover() : Accent();
					}
					return bPressed ? Hex(0x22303C) : bHovered ? PanelHover() : Panel();
				})
				.Outline(bPrimary ? FLinearColor::Transparent : Line())
				.HoverOutline(bPrimary ? TOptional<FLinearColor>() : TOptional<FLinearColor>(LineStrong()))
				[
					Content
				]
			];
		*Weak = Button;
		return Button;
	}

	void PaintFan(FSlateWindowElementList& Out, int32 Layer, const FGeometry& Geometry, const FVector2f& Centre,
		TConstArrayView<FVector2f> Rim, const FLinearColor& CentreColor, const FLinearColor& RimColor)
	{
		TArray<FSlateVertex> Vertices;
		TArray<SlateIndex> Indices;
		const FSlateRenderTransform& Transform = Geometry.GetAccumulatedRenderTransform();
		auto AddVertex = [&](const FVector2f& Point, const FLinearColor& Color)
		{
			FSlateVertex& Vertex = Vertices.AddZeroed_GetRef();
			Vertex.Position = FVector2f(TransformPoint(Transform, Point));
			Vertex.TexCoords[2] = 1.f;
			Vertex.TexCoords[3] = 1.f;
			Vertex.Color = Color.ToFColorSRGB();
		};
		AddVertex(Centre, CentreColor);
		for (int32 Index = 0; Index < Rim.Num(); ++Index)
		{
			AddVertex(Rim[Index], RimColor);
			if (Index > 0)
			{
				Indices.Append({ 0, static_cast<SlateIndex>(Index), static_cast<SlateIndex>(Index + 1) });
			}
		}
		if (Indices.Num() > 0)
		{
			FSlateDrawElement::MakeCustomVerts(Out, Layer, FSlateResourceHandle(), Vertices, Indices, nullptr, 0, 0);
		}
	}
}

namespace
{
	/**
	 * Paints a box with its top-right and bottom-left corners cut at 45 degrees, as horizontal bands
	 * between a few levels: it can carry a vertical gradient (Stops, evenly spaced from top to bottom)
	 * and a picture. The diagonals get a one-pixel feather, because custom shapes are not antialiased.
	 */
	void PaintCutBox(FSlateWindowElementList& Out, int32 Layer, const FGeometry& Geometry, float Cut, float CutBottom,
		const FSlateBrush* Picture, TConstArrayView<FLinearColor> Stops)
	{
		const FVector2f Size = FVector2f(Geometry.GetLocalSize());
		if (Size.X < 1.f || Size.Y < 1.f || Stops.IsEmpty())
		{
			return;
		}

		FSlateResourceHandle Handle;
		FVector2f UVMin(0.f, 0.f);
		FVector2f UVMax(1.f, 1.f);
		if (Picture && Picture->HasUObject())
		{
			Handle = Picture->GetRenderingResource(Size, Geometry.Scale);
			const FBox2f Region = Picture->GetUVRegion();
			if (Region.bIsValid)
			{
				UVMin = Region.Min;
				UVMax = Region.Max;
			}
			if (const FSlateShaderResourceProxy* Proxy = Handle.IsValid() ? Handle.GetResourceProxy() : nullptr)
			{
				UVMin = Proxy->StartUV + UVMin * Proxy->SizeUV;
				UVMax = Proxy->StartUV + UVMax * Proxy->SizeUV;
			}
		}

		auto ColorAt = [&Stops, &Size](float Y)
		{
			const float Position = FMath::Clamp(Y / Size.Y, 0.f, 1.f) * (Stops.Num() - 1);
			const int32 Index = FMath::Min(FMath::FloorToInt32(Position), FMath::Max(0, Stops.Num() - 2));
			return Stops.Num() == 1 ? Stops[0] : FMath::Lerp(Stops[Index], Stops[Index + 1], Position - Index);
		};

		TArray<FSlateVertex> Vertices;
		TArray<SlateIndex> Indices;
		const FSlateRenderTransform& Transform = Geometry.GetAccumulatedRenderTransform();
		auto AddVertex = [&](float X, float Y, const FVector2f& PixelOffset, const FLinearColor& Color)
		{
			const FVector2f Pixel = FVector2f(TransformPoint(Transform, FVector2f(X, Y)));
			FSlateVertex& Vertex = Vertices.AddZeroed_GetRef();
			Vertex.Position = FVector2f(FMath::RoundToFloat(Pixel.X), FMath::RoundToFloat(Pixel.Y)) + PixelOffset;
			Vertex.TexCoords[0] = FMath::Lerp(UVMin.X, UVMax.X, X / Size.X);
			Vertex.TexCoords[1] = FMath::Lerp(UVMin.Y, UVMax.Y, Y / Size.Y);
			Vertex.TexCoords[2] = 1.f;
			Vertex.TexCoords[3] = 1.f;
			Vertex.Color = Color.ToFColorSRGB();
			return static_cast<SlateIndex>(Vertices.Num() - 1);
		};
		auto AddQuad = [&Indices](SlateIndex A, SlateIndex B, SlateIndex C, SlateIndex D)
		{
			Indices.Append({ A, B, C, A, C, D });
		};

		TArray<float, TInlineAllocator<12>> Levels = { 0.f, Cut, Size.Y - CutBottom, Size.Y };
		for (int32 Index = 1; Index + 1 < Stops.Num(); ++Index)
		{
			Levels.Add(Size.Y * Index / (Stops.Num() - 1));
		}
		Levels.Sort();
		auto LeftAt = [&](float Y) { return FMath::Max(0.f, Y - (Size.Y - CutBottom)); };
		auto RightAt = [&](float Y) { return Size.X - FMath::Max(0.f, Cut - Y); };
		const FVector2f None = FVector2f::ZeroVector;
		for (int32 Index = 0; Index + 1 < Levels.Num(); ++Index)
		{
			const float Y0 = Levels[Index];
			const float Y1 = Levels[Index + 1];
			if (Y1 - Y0 > 0.01f)
			{
				const FLinearColor C0 = ColorAt(Y0);
				const FLinearColor C1 = ColorAt(Y1);
				AddQuad(AddVertex(LeftAt(Y0), Y0, None, C0), AddVertex(RightAt(Y0), Y0, None, C0),
					AddVertex(RightAt(Y1), Y1, None, C1), AddVertex(LeftAt(Y1), Y1, None, C1));
			}
		}

		auto Feather = [&](float X0, float Y0, float X1, float Y1, const FVector2f& Outwards)
		{
			const FLinearColor C0 = ColorAt(Y0);
			const FLinearColor C1 = ColorAt(Y1);
			AddQuad(AddVertex(X0, Y0, None, C0), AddVertex(X0, Y0, Outwards, C0.CopyWithNewOpacity(0.f)),
				AddVertex(X1, Y1, Outwards, C1.CopyWithNewOpacity(0.f)), AddVertex(X1, Y1, None, C1));
		};
		if (Cut > 0.f)
		{
			Feather(Size.X - Cut, 0.f, Size.X, Cut, FVector2f(0.75f, -0.75f));
		}
		if (CutBottom > 0.f)
		{
			Feather(0.f, Size.Y - CutBottom, CutBottom, Size.Y, FVector2f(-0.75f, 0.75f));
		}

		FSlateDrawElement::MakeCustomVerts(Out, Layer, Handle, Vertices, Indices, nullptr, 0, 0);
	}

	/** The outline of the same box: one unit thick, but never thinner than a pixel of the screen. */
	void PaintCutOutline(FSlateWindowElementList& Out, int32 Layer, const FGeometry& Geometry, float Cut, float CutBottom, const FLinearColor& Color)
	{
		const FVector2f Size = FVector2f(Geometry.GetLocalSize());
		const float Thin = FMath::Max(1.f, 1.f / FMath::Max(0.1f, Geometry.Scale));
		const float Half = 0.5f * Thin;
		auto Box = [&](float X, float Y, float W, float H)
		{
			if (W > 0.f && H > 0.f)
			{
				FSlateDrawElement::MakeBox(Out, Layer, Geometry.ToPaintGeometry(FVector2f(W, H), FSlateLayoutTransform(FVector2f(X, Y))),
					&BFStyle::Get().White, ESlateDrawEffect::None, Color);
			}
		};
		auto Diagonal = [&](const FVector2f& From, const FVector2f& To)
		{
			FSlateDrawElement::MakeLines(Out, Layer, Geometry.ToPaintGeometry(), TArray<FVector2f>({ From, To }), ESlateDrawEffect::None, Color, true, Thin);
		};
		Box(0.f, 0.f, Size.X - Cut, Thin);
		Box(CutBottom, Size.Y - Thin, Size.X - CutBottom, Thin);
		Box(0.f, Thin, Thin, Size.Y - CutBottom - 2.f * Thin);
		Box(Size.X - Thin, Cut, Thin, Size.Y - Cut - Thin);
		if (Cut > 0.f)
		{
			Diagonal(FVector2f(Size.X - Cut, Half), FVector2f(Size.X - Half, Cut));
		}
		if (CutBottom > 0.f)
		{
			Diagonal(FVector2f(Half, Size.Y - CutBottom), FVector2f(CutBottom, Size.Y - Half));
		}
	}
}

void SBFCut::Construct(const FArguments& InArgs)
{
	Cut = FMath::Max(0.f, InArgs._Cut);
	CutBottom = FMath::Max(0.f, InArgs._CutBottom);
	Fill = InArgs._Fill;
	Picture = InArgs._Picture;
	PictureTint = InArgs._PictureTint;
	Shade = InArgs._Shade;
	Outline = InArgs._Outline;
	Rail = InArgs._Rail;
	HoverFill = InArgs._HoverFill;
	HoverOutline = InArgs._HoverOutline;
	HoverPictureTint = InArgs._HoverPictureTint;
	ChildSlot
	.Padding(InArgs._Padding)
	[
		InArgs._Content.Widget
	];
}

int32 SBFCut::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	const FVector2f Size = FVector2f(AllottedGeometry.GetLocalSize());
	const float MaxCut = 0.5f * FMath::Max(0.f, FMath::Min(Size.X, Size.Y));
	const float Top = FMath::Min(Cut, MaxCut);
	const float Bottom = FMath::Min(CutBottom, MaxCut);
	const FLinearColor Tint = InWidgetStyle.GetColorAndOpacityTint();
	const bool bHovered = IsHovered();

	const FLinearColor FillColor = (bHovered && HoverFill ? HoverFill.GetValue() : Fill.Get()) * Tint;
	if (FillColor.A > 0.f)
	{
		PaintCutBox(OutDrawElements, LayerId, AllottedGeometry, Top, Bottom, nullptr, MakeArrayView(&FillColor, 1));
	}

	if (const FSlateBrush* Image = Picture.Get())
	{
		const FLinearColor ImageColor = (bHovered && HoverPictureTint ? HoverPictureTint.GetValue() : PictureTint.Get())
			* Image->TintColor.GetSpecifiedColor() * Tint;
		PaintCutBox(OutDrawElements, LayerId + 1, AllottedGeometry, Top, Bottom, Image, MakeArrayView(&ImageColor, 1));
	}

	if (Shade.Num() > 0)
	{
		TArray<FLinearColor, TInlineAllocator<8>> Stops;
		for (float Alpha : Shade)
		{
			Stops.Add(BFStyle::Hex(0x05080B, Alpha * Tint.A));
		}
		PaintCutBox(OutDrawElements, LayerId + 2, AllottedGeometry, Top, Bottom, nullptr, Stops);
	}

	const FLinearColor LineColor = (bHovered && HoverOutline ? HoverOutline.GetValue() : Outline.Get()) * Tint;
	if (LineColor.A > 0.f)
	{
		PaintCutOutline(OutDrawElements, LayerId + 3, AllottedGeometry, Top, Bottom, LineColor);
	}

	const FLinearColor RailColor = Rail.Get() * Tint;
	if (RailColor.A > 0.f)
	{
		FSlateDrawElement::MakeBox(OutDrawElements, LayerId + 3, AllottedGeometry.ToPaintGeometry(FVector2f(3.f, Size.Y - Bottom), FSlateLayoutTransform()),
			&BFStyle::Get().White, ESlateDrawEffect::None, RailColor);
	}

	return SCompoundWidget::OnPaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId + 4, InWidgetStyle, bParentEnabled);
}

void SBFScrim::Construct(const FArguments& InArgs)
{
	Color = InArgs._Color;
	bLeftToRight = InArgs._LeftToRight;
	Alphas = InArgs._Alphas;
	SetCanTick(false);
}

int32 SBFScrim::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	if (Alphas.Num() < 2)
	{
		return LayerId;
	}
	const FLinearColor Tint = InWidgetStyle.GetColorAndOpacityTint();
	TArray<FSlateGradientStop> Stops;
	for (int32 Index = 0; Index < Alphas.Num(); ++Index)
	{
		Stops.Add(FSlateGradientStop(AllottedGeometry.GetLocalSize() * (static_cast<float>(Index) / (Alphas.Num() - 1)),
			Color.CopyWithNewOpacity(Alphas[Index]) * Tint));
	}
	// Slate names a gradient by the direction of its lines of equal colour: vertical runs left to right
	FSlateDrawElement::MakeGradient(OutDrawElements, LayerId, AllottedGeometry.ToPaintGeometry(), Stops,
		bLeftToRight ? Orient_Vertical : Orient_Horizontal, ESlateDrawEffect::None);
	return LayerId;
}

// ---------------------------------------------------------------------------------------------
// drawing straight into a widget
// ---------------------------------------------------------------------------------------------
namespace BFStyle
{
	void FPainter::Box(float X, float Y, float W, float H, const FLinearColor& Color, int32 Above) const
	{
		if (W > 0.f && H > 0.f && Color.A * Opacity > 0.002f)
		{
			FSlateDrawElement::MakeBox(Out, Layer + Above, Geometry.ToPaintGeometry(FVector2f(W, H), FSlateLayoutTransform(FVector2f(X, Y))),
				&Get().White, ESlateDrawEffect::None, Color.CopyWithNewOpacity(Color.A * Opacity));
		}
	}

	void FPainter::Band(float X, float Y, float W, float H, float Alpha) const
	{
		TArray<FSlateGradientStop> Stops;
		for (const FVector2f Stop : { FVector2f(0.f, 0.f), FVector2f(0.12f, 0.35f), FVector2f(0.28f, 1.f), FVector2f(0.72f, 1.f), FVector2f(0.88f, 0.35f), FVector2f(1.f, 0.f) })
		{
			Stops.Add(FSlateGradientStop(FVector2f(W * Stop.X, 0.f), Hex(0x05080B, Alpha * Opacity * Stop.Y)));
		}
		FSlateDrawElement::MakeGradient(Out, Layer, Geometry.ToPaintGeometry(FVector2f(W, H), FSlateLayoutTransform(FVector2f(X, Y))), Stops, Orient_Vertical, ESlateDrawEffect::None);
	}

	void FPainter::Fade(float X, float Y, float W, float H, float AlphaTop, float AlphaBottom) const
	{
		// three steps: a straight ramp would show where it starts
		const float Middle = FMath::Lerp(FMath::Min(AlphaTop, AlphaBottom), FMath::Max(AlphaTop, AlphaBottom), 0.4f);
		const TArray<FSlateGradientStop> Stops = { FSlateGradientStop(FVector2f(0.f, 0.f), Hex(0x05080B, AlphaTop * Opacity)),
			FSlateGradientStop(FVector2f(0.f, 0.5f * H), Hex(0x05080B, Middle * Opacity)), FSlateGradientStop(FVector2f(0.f, H), Hex(0x05080B, AlphaBottom * Opacity)) };
		FSlateDrawElement::MakeGradient(Out, Layer, Geometry.ToPaintGeometry(FVector2f(W, H), FSlateLayoutTransform(FVector2f(X, Y))), Stops, Orient_Horizontal, ESlateDrawEffect::None);
	}

	void FPainter::Cut(float X, float Y, float W, float H, float Corner, const FLinearColor& Fill, const FLinearColor& Outline, float CornerBottom, int32 Above) const
	{
		const FGeometry Part = Geometry.MakeChild(FVector2f(W, H), FSlateLayoutTransform(FVector2f(X, Y)));
		if (Fill.A * Opacity > 0.002f)
		{
			const FLinearColor Faded = Fill.CopyWithNewOpacity(Fill.A * Opacity);
			PaintCutBox(Out, Layer + Above, Part, Corner, CornerBottom, nullptr, MakeArrayView(&Faded, 1));
		}
		if (Outline.A * Opacity > 0.002f)
		{
			PaintCutOutline(Out, Layer + Above + 1, Part, Corner, CornerBottom, Outline.CopyWithNewOpacity(Outline.A * Opacity));
		}
	}

	void FPainter::Line(const TArray<FVector2f>& Points, const FLinearColor& Color, float Thickness, int32 Above) const
	{
		if (Color.A * Opacity > 0.002f)
		{
			FSlateDrawElement::MakeLines(Out, Layer + Above, Geometry.ToPaintGeometry(), Points, ESlateDrawEffect::None,
				Color.CopyWithNewOpacity(Color.A * Opacity), true, Thickness);
		}
	}

	void FPainter::Arc(float X, float Y, float Radius, float From, float Degrees, const FLinearColor& Color, float Thickness, int32 Above) const
	{
		const int32 Steps = FMath::Max(2, FMath::CeilToInt32(FMath::Abs(Degrees) / 5.f));
		TArray<FVector2f> Points;
		Points.Reserve(Steps + 1);
		for (int32 Step = 0; Step <= Steps; ++Step)
		{
			const float Angle = FMath::DegreesToRadians(From + Degrees * Step / Steps);
			Points.Add(FVector2f(X + Radius * FMath::Sin(Angle), Y - Radius * FMath::Cos(Angle)));
		}
		Line(Points, Color, Thickness, Above);
	}

	void FPainter::Shape(const TArray<FVector2f>& Points, const FLinearColor& Color, int32 Above) const
	{
		if (Points.Num() > 2 && Color.A * Opacity > 0.002f)
		{
			const FLinearColor Faded = Color.CopyWithNewOpacity(Color.A * Opacity);
			PaintFan(Out, Layer + Above, Geometry, Points[0], MakeArrayView(Points).RightChop(1), Faded, Faded);
		}
	}

	void FPainter::Symbol(FName Name, float X, float Y, float Size, const FLinearColor& Color, float Degrees, bool bShadow, int32 Above) const
	{
		auto Draw = [&](float Offset, const FLinearColor& Tint, int32 Over)
		{
			const FPaintGeometry Where = Geometry.ToPaintGeometry(FVector2f(Size, Size), FSlateLayoutTransform(FVector2f(X - 0.5f * Size + Offset, Y - 0.5f * Size + Offset)));
			const FLinearColor Faded = Tint.CopyWithNewOpacity(Tint.A * Opacity);
			if (FMath::IsNearlyZero(Degrees))
			{
				FSlateDrawElement::MakeBox(Out, Layer + Over, Where, Icon(Name), ESlateDrawEffect::None, Faded);
			}
			else
			{
				FSlateDrawElement::MakeRotatedBox(Out, Layer + Over, Where, Icon(Name), ESlateDrawEffect::None, FMath::DegreesToRadians(Degrees),
					TOptional<FVector2f>(), FSlateDrawElement::RelativeToElement, Faded);
			}
		};
		if (bShadow)
		{
			Draw(1.f, FLinearColor(0.f, 0.f, 0.f, 0.55f * Color.A), Above - 1);
		}
		Draw(0.f, Color, Above);
	}

	FVector2f FPainter::Measure(const FText& Label, const FSlateFontInfo& Face)
	{
		return FVector2f(FSlateApplication::Get().GetRenderer()->GetFontMeasureService()->Measure(Label, Face));
	}

	float FPainter::Text(const FText& Label, const FSlateFontInfo& Face, float X, float Y, const FLinearColor& Color, float Align, int32 Above) const
	{
		const FVector2f Size = Measure(Label, Face);
		const FVector2f Corner(FMath::RoundToFloat(X - Align * Size.X), FMath::RoundToFloat(Y));
		if (Color.A * Opacity > 0.002f)
		{
			const FLinearColor Shade(0.f, 0.f, 0.f, 0.65f * Color.A * Opacity);
			FSlateDrawElement::MakeText(Out, Layer + Above - 1, Geometry.ToPaintGeometry(Size, FSlateLayoutTransform(Corner + FVector2f(1.f, 1.f))), Label, Face,
				ESlateDrawEffect::None, Shade);
			FSlateDrawElement::MakeText(Out, Layer + Above, Geometry.ToPaintGeometry(Size, FSlateLayoutTransform(Corner)), Label, Face,
				ESlateDrawEffect::None, Color.CopyWithNewOpacity(Color.A * Opacity));
		}
		return Size.X;
	}

	float FPainter::KeyWidth(const FText& Legend)
	{
		return FMath::Max(22.f, FMath::CeilToFloat(Measure(Legend, Caption(10, 80)).X) + 15.f);
	}

	float FPainter::Key(const FText& Legend, float X, float Y, int32 Above) const
	{
		const float Width = KeyWidth(Legend);
		Cut(X, Y, Width, 21.f, 5.f, Hex(0x1A2631, 0.96f), Hex(0xCFE6F7, 0.26f), 0.f, Above);
		Text(Legend, Caption(10, 80), X + 0.5f * Width, Y + 2.f, Ink(), 0.5f, Above + 3);
		return Width;
	}
}

void SBFPainted::Construct(const FArguments& InArgs)
{
	Size = InArgs._Size;
	Paint = InArgs._Paint;
	SetCanTick(false);
}

int32 SBFPainted::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	const float Opacity = InWidgetStyle.GetColorAndOpacityTint().A;
	if (Paint && Opacity > 0.002f)
	{
		Paint(BFStyle::FPainter{ OutDrawElements, AllottedGeometry, LayerId, Opacity }, FVector2f(AllottedGeometry.GetLocalSize()));
	}
	return LayerId + 7;
}
