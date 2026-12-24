#pragma once

#include "CoreMinimal.h"
#include "Styling/SlateBrush.h"
#include "UObject/GCObject.h"
#include "Widgets/SCompoundWidget.h"

class UMediaPlayer;
class UMediaTexture;

/**
 * The trailer behind the main menu: it starts again when it ends and has no sound. Its middle is in the middle of what the
 * menu's column leaves free, so that its titles can be read; its left edge fades to black behind the column. The film is
 * Content/Movies/Menu.mp4, written by tools/trailer/sfondo_menu.py; it stays a file of its own in the packed game.
 * It fades away to show the squad (the section OPERATORI) and waits there, paused. Without the file, or on a computer
 * that cannot play it, it takes itself away and the squad stays behind the menu.
 */
class SBFMenuFilm : public SCompoundWidget, public FGCObject
{
public:
	SLATE_BEGIN_ARGS(SBFMenuFilm) {}
		SLATE_ARGUMENT(FString, File)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	virtual ~SBFMenuFilm() override;

	virtual void Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime) override;

	/** In front of the scene, or away. */
	void SetShown(bool bShow) { bShown = bShow; }

	/** Nothing of the scene can be seen: it need not be drawn. */
	bool IsCovering() const { return !bFailed && bShown && Opacity >= 1.f; }

	/** There is no film to show. */
	bool HasFailed() const { return bFailed; }

	/** Full path of the film of the menu. */
	static FString GetDefaultFile();

	/** How far to the right the film begins, for the size of the screen in the units of the interface. */
	static float ShiftFor(const FVector2D& Screen);

	// FGCObject
	virtual void AddReferencedObjects(FReferenceCollector& Collector) override;
	virtual FString GetReferencerName() const override { return TEXT("SBFMenuFilm"); }

private:
	void Open();
	void Fail(const TCHAR* Why);

	TObjectPtr<UMediaPlayer> Player;
	TObjectPtr<UMediaTexture> Picture;
	FSlateBrush Brush;
	FString File;
	float Opacity = 1.f;
	float Shift = 0.f;
	/** Seconds spent waiting for the film to open. */
	float Waited = 0.f;
	bool bShown = true;
	bool bOpened = false;
	bool bFailed = false;
};
