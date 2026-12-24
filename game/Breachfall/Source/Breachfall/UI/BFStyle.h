#pragma once

#include "CoreMinimal.h"
#include "Brushes/SlateColorBrush.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Fonts/SlateFontInfo.h"
#include "Styling/SlateTypes.h"
#include "Widgets/DeclarativeSyntaxSupport.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/SLeafWidget.h"

/**
 * The Breachfall interface look, shared by the lobby, the settings and the pause menu.
 *
 * Graphite surfaces and one azure accent. Every surface has its top-right corner cut at 45 degrees: the
 * corner the needle of the logo breaks through. Condensed upper-case headings, thin lines, monospaced
 * figures for timers and versions, and our own vector symbols (Content/UI/Svg, drawn by
 * tools/ui/make_icons.py, rasterised by Slate at the size they are shown). No blur and no translucent
 * "glass": dark gradients only where text sits on the 3D scene or on a picture.
 */
namespace BFStyle
{
	/** sRGB hex colour (0xRRGGBB) converted to the linear colour Slate expects. */
	FLinearColor Hex(uint32 RGB, float Alpha = 1.f);

	FLinearColor Ink();           // primary text
	FLinearColor Muted();         // secondary text
	FLinearColor Faint();         // hints, disabled items
	FLinearColor Bar();           // top bar
	FLinearColor Panel();         // tiles and side panels
	FLinearColor PanelHover();
	FLinearColor Raised();        // a surface on a panel (slots, emblems, keys)
	FLinearColor Line();          // hairlines
	FLinearColor LineStrong();    // outlines under the mouse
	FLinearColor Accent();        // the one brand colour: azure
	FLinearColor AccentHover();
	FLinearColor AccentPressed();
	FLinearColor AccentSoft();    // azure wash behind a selected row
	FLinearColor OnAccent();      // text on azure
	FLinearColor Ready();         // squad member ready, challenge done
	FLinearColor Alert();         // danger: wounds, enemies, time running out

	/** A face of the engine's default font (Roboto): Regular, Medium, Bold, BoldCondensed, Black, Light, Mono. */
	FSlateFontInfo Font(FName Typeface, int32 Size, int32 LetterSpacing = 0);
	FSlateFontInfo Heading(int32 Size, int32 LetterSpacing = 40);   // condensed tabs and titles
	FSlateFontInfo Caption(int32 Size, int32 LetterSpacing = 120);  // small upper-case labels
	FSlateFontInfo Body(int32 Size);
	FSlateFontInfo Strong(int32 Size);
	FSlateFontInfo Mono(int32 Size, int32 LetterSpacing = 0);       // timers, counters, versions

	/** Symbol from Content/UI/Svg ("ico_gear", "role_breach", "logo_mark"...), white, to be tinted. */
	const FSlateBrush* Icon(FName Name);

	/** Symbol of an operator's role ("SFONDAMENTO" -> role_breach...). */
	FName RoleIcon(const FText& Role);

	/** Where the wind an operator is named after blows from, in degrees from north (Scirocco 135...). */
	float WindBearing(const FText& Callsign);

	/** Version of the game from the project settings ("0.3.3-dev"). */
	FText GameVersion();

	/** A whole number written the Italian way whatever the language of the machine: 1.250, \u2212 30. */
	FText Grouped(int64 Value);

	/** Brushes and widget styles, built on first use (after Slate has started) and kept for the session. */
	struct FSet
	{
		FSlateColorBrush White;
		FButtonStyle Flat;    // transparent, faint highlight on hover: icons
		FButtonStyle Bare;    // draws nothing: the content shows its own states
		FSliderStyle Slider;

		FSet();
	};
	const FSet& Get();

	/** A filled rectangle (optionally of a fixed size). */
	TSharedRef<SWidget> Solid(const TAttribute<FLinearColor>& Color, float Width = 0.f, float Height = 0.f);

	/** A symbol at a square size, tinted. */
	TSharedRef<SWidget> IconImage(FName Name, float Size, const TAttribute<FSlateColor>& Color);

	/** An operator's badge: a compass ring with its needle turned to the wind the operator is named after. */
	TSharedRef<SWidget> WindBadge(float BearingDegrees, float Size, const TAttribute<FSlateColor>& Color);

	/** A keyboard key drawn as a small cap ("INVIO", "ESC"; the arrow keys, given as an arrow character, get a
	 *  drawn arrow); bOnAccent: dark, for azure buttons. */
	TSharedRef<SWidget> KeyCap(const TAttribute<FText>& Key, bool bOnAccent = false);

	/** One or two keys and what they do ("Q" "E" CAMBIA SEZIONE), for the bar at the bottom of a page. */
	TSharedRef<SWidget> KeyHint(const TArray<FText>& Keys, const FText& Action);

	/** Small solid label ("AGGIORNAMENTO", "IN ARRIVO"). */
	TSharedRef<SWidget> Chip(const TAttribute<FText>& Text, const FLinearColor& Background, const FLinearColor& Foreground);

	/** Flat progress bar; Fraction is read every frame. */
	TSharedRef<SWidget> Progress(TAttribute<float> Fraction, float Height, const FLinearColor& Fill);

	/** Progress drawn as Count separate segments (a grade of the pass, an operator's ratings). */
	TSharedRef<SWidget> Segments(TAttribute<float> Fraction, int32 Count, float Height, const FLinearColor& Fill);

	/** One line of text with a soft drop shadow, for text over pictures or the 3D scene. */
	TSharedRef<SWidget> ShadowText(const TAttribute<FText>& Text, const FSlateFontInfo& Face, const TAttribute<FSlateColor>& Color);

	/** A cut-corner button: solid azure (bPrimary) or graphite with an outline. */
	TSharedRef<SWidget> CutButton(float Cut, bool bPrimary, FSimpleDelegate OnClicked, const TSharedRef<SWidget>& Content,
		const FMargin& Padding = FMargin(20.f, 0.f));

	/** Wraps a surface that shows its own hover (SBFCut) in a click handler. */
	TSharedRef<SWidget> Clickable(FSimpleDelegate OnClicked, const TSharedRef<SWidget>& Content);

	/** Paints the triangles between a centre and the points around it, fading from one colour to the other. */
	void PaintFan(FSlateWindowElementList& Out, int32 Layer, const FGeometry& Geometry, const FVector2f& Centre,
		TConstArrayView<FVector2f> Rim, const FLinearColor& CentreColor, const FLinearColor& RimColor);

	/**
	 * Draws straight into a widget, in its own units: the mission display changes every frame and is drawn this way.
	 * Above puts a thing over the others (0 surfaces, 1 lines, 2 symbols, 3 text).
	 */
	struct FPainter
	{
		FSlateWindowElementList& Out;
		const FGeometry& Geometry;
		int32 Layer = 0;
		float Opacity = 1.f;

		/** The same painter, fainter. */
		FPainter Faded(float Factor) const { return FPainter{ Out, Geometry, Layer, Opacity * Factor }; }

		void Box(float X, float Y, float W, float H, const FLinearColor& Color, int32 Above = 0) const;
		/** A dark strip that fades at both ends: under words that have to read over any scene. */
		void Band(float X, float Y, float W, float H, float Alpha) const;
		/** A dark surface that goes from one strength at the top to another at the bottom. */
		void Fade(float X, float Y, float W, float H, float AlphaTop, float AlphaBottom) const;
		/** A surface with its top-right (and bottom-left) corner cut, and a one-pixel outline. */
		void Cut(float X, float Y, float W, float H, float Corner, const FLinearColor& Fill, const FLinearColor& Outline = FLinearColor::Transparent,
			float CornerBottom = 0.f, int32 Above = 0) const;
		void Line(const TArray<FVector2f>& Points, const FLinearColor& Color, float Thickness = 1.f, int32 Above = 1) const;
		/** Part of a circle, from a compass direction (0 up, clockwise) for so many degrees. */
		void Arc(float X, float Y, float Radius, float From, float Degrees, const FLinearColor& Color, float Thickness, int32 Above = 1) const;
		/** A flat shape: the triangles between the first point and all the others. */
		void Shape(const TArray<FVector2f>& Points, const FLinearColor& Color, int32 Above = 1) const;
		/** A symbol of Content/UI/Svg by its centre, turned clockwise; bShadow: for symbols straight over the scene. */
		void Symbol(FName Name, float X, float Y, float Size, const FLinearColor& Color, float Degrees = 0.f, bool bShadow = false, int32 Above = 2) const;
		/** One line of text with a soft shadow. Align: 0 starts at X, 0.5 centred on X, 1 ends at X. Returns its width. */
		float Text(const FText& Label, const FSlateFontInfo& Face, float X, float Y, const FLinearColor& Color, float Align = 0.f, int32 Above = 3) const;
		static FVector2f Measure(const FText& Label, const FSlateFontInfo& Face);
		/** A keyboard key, as KeyCap draws it. Returns its width. */
		float Key(const FText& Legend, float X, float Y, int32 Above = 0) const;
		static float KeyWidth(const FText& Legend);
	};
}

/** A part of the mission display: a widget of a fixed size (or as large as its slot) that only draws. */
class SBFPainted : public SLeafWidget
{
public:
	using FPaint = TFunction<void(const BFStyle::FPainter&, const FVector2f& Size)>;

	SLATE_BEGIN_ARGS(SBFPainted) : _Size(FVector2D::ZeroVector) { _Visibility = EVisibility::HitTestInvisible; }
		SLATE_ARGUMENT(FVector2D, Size)
		SLATE_ARGUMENT(FPaint, Paint)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	virtual FVector2D ComputeDesiredSize(float) const override { return Size; }
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

private:
	FVector2D Size = FVector2D::ZeroVector;
	FPaint Paint;
};

/**
 * The surface of the interface: a box with its top-right corner (and, for the strongest buttons, the
 * bottom-left one too) cut at 45 degrees. It paints, from the back: a fill, a picture cropped to fill,
 * a dark gradient for the text above it, a one-pixel outline and an accent rail down the left edge.
 */
class SBFCut : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SBFCut)
		: _Cut(10.f)
		, _CutBottom(0.f)
		, _Fill(FLinearColor::Transparent)
		, _Picture(nullptr)
		, _PictureTint(FLinearColor::White)
		, _Outline(FLinearColor::Transparent)
		, _Rail(FLinearColor::Transparent)
		, _Padding(FMargin(0.f))
	{}
		/** Size of the cut at the top-right and at the bottom-left corner; 0 leaves the corner square. */
		SLATE_ARGUMENT(float, Cut)
		SLATE_ARGUMENT(float, CutBottom)
		SLATE_ATTRIBUTE(FLinearColor, Fill)
		SLATE_ATTRIBUTE(const FSlateBrush*, Picture)
		SLATE_ATTRIBUTE(FLinearColor, PictureTint)
		/** Opacity of the dark gradient, evenly spaced from top to bottom. */
		SLATE_ARGUMENT(TArray<float>, Shade)
		SLATE_ATTRIBUTE(FLinearColor, Outline)
		SLATE_ATTRIBUTE(FLinearColor, Rail)
		/** Colours while the mouse is over the surface (unset: no change). */
		SLATE_ARGUMENT(TOptional<FLinearColor>, HoverFill)
		SLATE_ARGUMENT(TOptional<FLinearColor>, HoverOutline)
		SLATE_ARGUMENT(TOptional<FLinearColor>, HoverPictureTint)
		SLATE_ATTRIBUTE(FMargin, Padding)
		SLATE_DEFAULT_SLOT(FArguments, Content)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

private:
	float Cut = 10.f;
	float CutBottom = 0.f;
	TAttribute<FLinearColor> Fill;
	TAttribute<const FSlateBrush*> Picture;
	TAttribute<FLinearColor> PictureTint;
	TArray<float> Shade;
	TAttribute<FLinearColor> Outline;
	TAttribute<FLinearColor> Rail;
	TOptional<FLinearColor> HoverFill;
	TOptional<FLinearColor> HoverOutline;
	TOptional<FLinearColor> HoverPictureTint;
};

/** A gradient behind text that sits on the 3D scene (Slate's SComplexGradient ignores the widget's opacity). */
class SBFScrim : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SBFScrim) : _Color(BFStyle::Hex(0x05080B)), _LeftToRight(false) { _Visibility = EVisibility::HitTestInvisible; }
		SLATE_ARGUMENT(FLinearColor, Color)
		/** Runs left to right, otherwise top to bottom. */
		SLATE_ARGUMENT(bool, LeftToRight)
		/** Opacity along the gradient, evenly spaced. */
		SLATE_ARGUMENT(TArray<float>, Alphas)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	virtual FVector2D ComputeDesiredSize(float LayoutScaleMultiplier) const override { return FVector2D::ZeroVector; }
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

private:
	FLinearColor Color;
	bool bLeftToRight = false;
	TArray<float> Alphas;
};
