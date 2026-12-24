#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"

class UBFGameUserSettings;

/**
 * Settings page drawn with Slate (no binary widget assets), in the same style as the lobby: the list of
 * options on the left (mouse, or arrow keys), what the chosen one does on the right, over the dimmed
 * scene; the panel on the right follows the value (quality levels, a view cone, live figures). In a mission
 * it is the pause menu (resume, back to base, quit); in the lobby it is the settings page (close, quit).
 * Every change is applied at once; the player controllers save when it closes.
 */
class SBFPauseMenu : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SBFPauseMenu) : _InLobby(false) {}
		SLATE_ARGUMENT(bool, InLobby)
		/** A line next to the buttons that leave the match (a ranked match left before its end is a defeat). */
		SLATE_ARGUMENT(FText, Warning)
		SLATE_EVENT(FSimpleDelegate, OnResume)
		SLATE_EVENT(FSimpleDelegate, OnReturnToBase)
		SLATE_EVENT(FSimpleDelegate, OnQuit)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	virtual bool SupportsKeyboardFocus() const override { return true; }
	virtual FReply OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent) override;
	virtual FNavigationReply OnNavigation(const FGeometry& MyGeometry, const FNavigationEvent& InNavigationEvent) override { return FNavigationReply::Stop(); }

	int32 GetNumOptions() const { return Options.Num(); }

	/** Chooses an option of the list (also for automated screenshots). */
	void SelectOption(int32 Index);
	int32 GetSelectedOption() const { return Selected; }

	/** Puts an option back to its initial value. */
	void ResetOption(int32 Index);

	/** Value of an option as the list shows it, and the initial one. */
	FText GetOptionValue(int32 Index) const { return Options[Index].Value(); }
	FText GetOptionDefault(int32 Index) const { return Options[Index].Default; }

private:
	/** One row of the list, with the text the panel on the right shows for it. */
	struct FOption
	{
		/** Heading above the row, for the first option of a group. */
		FText Section;
		FName SectionSymbol;

		FText Label;
		FText Default;
		TFunction<FText()> Help;
		TFunction<FText()> Value;
		/** Previous or next value (-1, 1). */
		TFunction<void(int32)> Step;
		/** Position on the slider, 0 to 1; unset for options chosen from a list. */
		TFunction<float()> Fraction;
		TFunction<void(float)> SetFraction;
		/** Puts back the initial value (R). */
		TFunction<void()> Reset;
		/** What the panel on the right shows under the help text; may be missing. */
		TSharedPtr<SWidget> Detail;
	};

	/** An option over one of the numbers in the settings; it moves in steps with the mouse as with the keys. */
	static FOption SliderOption(float UBFGameUserSettings::* Number, float Min, float Max, float StepSize, TFunction<FText(float)> Format);

	void AddVideo();
	void AddControls();
	void AddAudio();

	TSharedRef<SWidget> MakeHeader(bool bInLobby);
	TSharedRef<SWidget> MakeSection(const FOption& Option);
	TSharedRef<SWidget> MakeRow(int32 Index);
	TSharedRef<SWidget> MakeSlider(int32 Index);
	TSharedRef<SWidget> MakeChoice(int32 Index);
	TSharedRef<SWidget> MakeHelp();
	TSharedRef<SWidget> MakeButtons(bool bInLobby);
	FText Warning;
	TSharedRef<SWidget> MakeHints(bool bInLobby);

	TArray<FOption> Options;
	int32 Selected = 0;

	FSimpleDelegate OnResume;
	FSimpleDelegate OnReturnToBase;
	FSimpleDelegate OnQuit;
};
