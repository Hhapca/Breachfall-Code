#include "UI/SBFMenuFilm.h"

#include "Breachfall.h"
#include "HAL/FileManager.h"
#include "MediaPlayer.h"
#include "MediaTexture.h"
#include "Misc/Paths.h"
#include "UI/BFStyle.h"
#include "UObject/Package.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScaleBox.h"
#include "Widgets/SOverlay.h"

namespace BFMenuFilm
{
	constexpr float FadeSeconds = 0.45f;
	/** A film that has not opened by then will not: the squad takes its place. */
	constexpr float PatienceSeconds = 8.f;
	/** Where the column of the main menu ends (its margin and its width). */
	constexpr float ColumnEnd = 512.f;
	constexpr float Shape = 16.f / 9.f;
}

FString SBFMenuFilm::GetDefaultFile()
{
	return FPaths::ConvertRelativePathToFull(FPaths::ProjectContentDir() / TEXT("Movies/Menu.mp4"));
}

float SBFMenuFilm::ShiftFor(const FVector2D& Screen)
{
	const float FreeMiddle = 0.5f * (BFMenuFilm::ColumnEnd + static_cast<float>(Screen.X));
	return FMath::Clamp(FreeMiddle - 0.5f * static_cast<float>(Screen.Y) * BFMenuFilm::Shape, 0.f, BFMenuFilm::ColumnEnd);
}

void SBFMenuFilm::Construct(const FArguments& InArgs)
{
	File = InArgs._File.IsEmpty() ? GetDefaultFile() : InArgs._File;
	Shift = ShiftFor(FVector2D(1920.0, 1080.0));
	SetVisibility(EVisibility::HitTestInvisible);
	SetClipping(EWidgetClipping::ClipToBounds);
	if (!IFileManager::Get().FileExists(*File))
	{
		Fail(TEXT("not found"));
		return;
	}

	Player = NewObject<UMediaPlayer>(GetTransientPackage());
	Player->PlayOnOpen = true;
	Player->SetLooping(true);
	Picture = NewObject<UMediaTexture>(GetTransientPackage());
	Picture->ClearColor = FLinearColor::Black;
	Picture->SetMediaPlayer(Player);
	Picture->UpdateResource();
	Brush.SetResourceObject(Picture);
	Brush.DrawAs = ESlateBrushDrawType::Image;
	Brush.SetImageSize(FVector2f(1920.f, 1080.f));

	ChildSlot
	[
		SNew(SOverlay)
		// black until the first picture: the film begins from black
		+ SOverlay::Slot()
		[
			BFStyle::Solid(FLinearColor::Black)
		]
		+ SOverlay::Slot().Padding(TAttribute<FMargin>::CreateLambda([this]() { return FMargin(Shift, 0.f, 0.f, 0.f); }))
		[
			// what does not fit is cut on the right; a screen of any shape is filled
			SNew(SScaleBox)
			.Stretch(EStretch::ScaleToFill)
			.HAlign(HAlign_Left)
			[
				SNew(SImage)
				.Image(&Brush)
				.Visibility_Lambda([this]() { return bOpened ? EVisibility::HitTestInvisible : EVisibility::Hidden; })
			]
		]
		+ SOverlay::Slot().HAlign(HAlign_Left).Padding(TAttribute<FMargin>::CreateLambda([this]() { return FMargin(Shift, 0.f, 0.f, 0.f); }))
		[
			// the film comes out of the dark at the end of the column, however short the page in it
			SNew(SBox)
			.WidthOverride_Lambda([this]() { return FOptionalSize(BFMenuFilm::ColumnEnd - Shift + 96.f); })
			[
				SNew(SBFScrim).LeftToRight(true).Color(FLinearColor::Black).Alphas({ 1.f, 1.f, 1.f, 0.f })
			]
		]
	];
	Open();
}

SBFMenuFilm::~SBFMenuFilm()
{
	if (Player && UObjectInitialized())
	{
		Player->Close();
	}
}

void SBFMenuFilm::Open()
{
	if (!Player->OpenFile(File))
	{
		Fail(TEXT("cannot be played here"));
	}
}

void SBFMenuFilm::Fail(const TCHAR* Why)
{
	bFailed = true;
	SetVisibility(EVisibility::Collapsed);
	UE_LOG(LogBreachfall, Display, TEXT("Menu: the film %s %s, the squad stays behind the menu"), *File, Why);
}

void SBFMenuFilm::Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime)
{
	SCompoundWidget::Tick(AllottedGeometry, InCurrentTime, InDeltaTime);
	if (bFailed)
	{
		return;
	}
	const FVector2D Screen = AllottedGeometry.GetLocalSize();
	Shift = Screen.X > 1.0 ? ShiftFor(Screen) : Shift;
	const float Step = FMath::Min(InDeltaTime, 0.1f); // the first frames of a map can last seconds
	if (!bOpened)
	{
		Waited += Step;
		if (Player->IsReady())
		{
			bOpened = true;
			UE_LOG(LogBreachfall, Display, TEXT("Menu: the film plays (%s, %d x %d, %.1f s)"), *Player->GetPlayerName().ToString(),
				Player->GetVideoTrackDimensions(INDEX_NONE, INDEX_NONE).X, Player->GetVideoTrackDimensions(INDEX_NONE, INDEX_NONE).Y, Player->GetDuration().GetTotalSeconds());
		}
		else if (Player->HasError() || Waited > BFMenuFilm::PatienceSeconds)
		{
			Fail(TEXT("does not open"));
			return;
		}
	}

	Opacity = FMath::Clamp(Opacity + (bShown ? Step : -Step) / BFMenuFilm::FadeSeconds, 0.f, 1.f);
	SetRenderOpacity(Opacity);
	if (bOpened)
	{
		// nobody sees it: it waits where it is
		if (Opacity <= 0.f && Player->IsPlaying())
		{
			Player->Pause();
		}
		else if (Opacity > 0.f && Player->IsPaused())
		{
			Player->Play();
		}
	}
}

void SBFMenuFilm::AddReferencedObjects(FReferenceCollector& Collector)
{
	Collector.AddReferencedObject(Player);
	Collector.AddReferencedObject(Picture);
}
