#pragma once

#include "CoreMinimal.h"
#include "Game/BFMatchTypes.h"
#include "Styling/SlateBrush.h"
#include "UObject/GCObject.h"
#include "Widgets/SCompoundWidget.h"

class ABFLobbyOperator;
class UBFCareer;
class APlayerController;
class SBox;
class UTexture2D;

/** Asks for a close view of one operator (by order in the squad) or, with INDEX_NONE, of the whole squad. */
DECLARE_DELEGATE_OneParam(FBFFocusOperator, int32);

/**
 * Lobby main menu, drawn with Slate over the trailer or, without it, over the waiting squad (see
 * ABFMenuPlayerController).
 *
 * The layout players know from tactical shooters: a top bar with the sections (Q / E to move between
 * them), party, wallet and the player's card; a left column whose first tile deploys; a name plate over
 * each squad member when the squad is in view; key hints at the bottom. Two sections are built: GIOCA (attack or defence, deploy, news,
 * service pass, daily challenges) and OPERATORI (the squad, one by one, with the camera close to the one
 * chosen); the others say what they will hold and with which milestone they arrive.
 */
class SBFMainMenu : public SCompoundWidget, public FGCObject
{
public:
	/** Sections of the top bar, in order. */
	enum ETab : int32 { Tab_Play, Tab_Operators, Tab_Arsenal, Tab_Pass, Tab_Market, Tab_Career, Tab_Count };

	SLATE_BEGIN_ARGS(SBFMainMenu) : _SquadInView(true) {}
		SLATE_ARGUMENT(TWeakObjectPtr<APlayerController>, Owner)
		SLATE_ARGUMENT(TArray<TWeakObjectPtr<ABFLobbyOperator>>, Squad)
		/** The whole squad stands behind the menu: each member has a name plate. */
		SLATE_ATTRIBUTE(bool, SquadInView)
		SLATE_EVENT(FSimpleDelegate, OnDeploy)
		SLATE_EVENT(FSimpleDelegate, OnSettings)
		SLATE_EVENT(FBFFocusOperator, OnFocusOperator)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	virtual void Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime) override;
	virtual bool SupportsKeyboardFocus() const override { return true; }
	virtual FReply OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent) override;
	virtual FNavigationReply OnNavigation(const FGeometry& MyGeometry, const FNavigationEvent& InNavigationEvent) override { return FNavigationReply::Stop(); }

	// FGCObject: keeps the pictures loaded while the menu exists
	virtual void AddReferencedObjects(FReferenceCollector& Collector) override;
	virtual FString GetReferencerName() const override { return TEXT("SBFMainMenu"); }

	/** Short message above the key hints, e.g. for things that are not built yet. */
	void ShowToast(const FText& Message);

	/** Number of squad name plates the menu draws. */
	int32 GetNumPlates() const { return Members.Num(); }

	/** Opens a section of the top bar (wraps around). */
	void SelectTab(int32 Index);
	int32 GetTab() const { return Tab; }

	/** Picks an operator of the OPERATORI section (wraps around). */
	void SelectOperator(int32 Index);
	int32 GetSelectedOperator() const { return Selected; }

	/** Attack or defence: the choice is kept for the next time. */
	void SelectSide(EBFSide NewSide);
	EBFSide GetSide() const { return Side; }

	/** The kind of match (VELOCE, CLASSIFICATA, ARCADE...): kept for the next time, like the choices of each one. */
	void SelectMode(EBFMode NewMode);
	EBFMode GetMode() const { return Mode; }
	bool IsRanked() const { return Mode == EBFMode::Ranked; }
	/** The kinds of match in the order of the menu. */
	static const TArray<EBFMode>& GetModes();

	/** The choices a kind of match can have, each a row of the menu. */
	enum class EChoice : uint8 { Goal, Teams, Side, Rounds, Time, Bots, FriendlyFire };
	/** Moves a choice of the kind of match chosen by a step (wraps around); the arcade has its own three rules. */
	void StepChoice(EChoice Choice, int32 Delta);
	void SelectArcade(int32 Kind);
	/** The rules of the kind of match chosen, and the options of the map that start it. */
	const FBFRules& GetRules() const;
	FString GetDeployOptions() const;
	/** The map of the match: the refuge, or the house of the first versions. */
	FString GetDeployMap() const;
	/** The player chooses the side in this kind of match (not drawn, not given by the rounds). */
	bool ChoosesSide() const { return Mode == EBFMode::Quick || Mode == EBFMode::Training || Mode == EBFMode::Custom; }

private:
	/** An operator of the squad, as the menu shows them. */
	struct FMember
	{
		TWeakObjectPtr<ABFLobbyOperator> Operator;
		FText Callsign;
		FText Role;
		int32 Level = 1;
		FSlateBrush Portrait;
		FVector2D PlatePosition = FVector2D::ZeroVector;
		bool bPlateVisible = false;
	};

	// top bar
	TSharedRef<SWidget> MakeTopBar();
	TSharedRef<SWidget> MakeTab(int32 Index);
	TSharedRef<SWidget> MakeParty();
	TSharedRef<SWidget> MakeIconButton(FName Symbol, TFunction<void()> OnClick, bool bBadge = false);
	TSharedRef<SWidget> MakeCurrency(FName Symbol, const FLinearColor& Color, const FText& Amount, const FText& Toast);
	TSharedRef<SWidget> MakeProfile();

	// GIOCA
	TSharedRef<SWidget> MakePlayPage();
	TSharedRef<SWidget> MakeDeployCard();
	TSharedRef<SWidget> MakeSideCard(EBFSide Which);
	/** The six kinds of match, two by two. */
	TSharedRef<SWidget> MakeModeGrid();
	TSharedRef<SWidget> MakeModeChip(EBFMode Which);
	/** Under the map: what the kind of match chosen lets the player choose. */
	TSharedRef<SWidget> MakeModePanel();
	TSharedRef<SWidget> MakeChoiceRow(EChoice Choice);
	TSharedRef<SWidget> MakeArcadeCard(int32 Kind);
	TSharedRef<SWidget> MakeUnrankedCard();
	/** In ranked, in place of the sides: the player's rank. */
	TSharedRef<SWidget> MakeRankCard();
	FText GetChoiceName(EChoice Choice) const;
	FText GetChoiceValue(EChoice Choice) const;
	/** "Una stanza da prendere e tenere": the match chosen in a line, under the name of the map. */
	FText GetMatchText() const;
	/** The tiles of news, pass and challenges that fit under the choices of the kind of match. */
	int32 GetRoomForTiles() const;
	void SaveChoices() const;
	void SelectMap(int32 Index);
	// CARRIERA
	TSharedRef<SWidget> MakeCareerPage();
	TSharedRef<SWidget> MakeCareerFigure(const FText& Label, TAttribute<FText> Value);
	/** The operator of the squad the player goes in with, on the chosen side. */
	int32 GetPlayersOperator() const;
	TSharedRef<SWidget> MakeNewsTile();
	TSharedRef<SWidget> MakePassTile();
	TSharedRef<SWidget> MakeChallengesTile();
	TSharedRef<SWidget> MakeChallenge(FName Symbol, const FText& Text, int32 Done, int32 Goal, int32 Reward);

	// OPERATORI
	TSharedRef<SWidget> MakeOperatorsPage();
	TSharedRef<SWidget> MakeRosterRow(int32 Index);
	TSharedRef<SWidget> MakeOperatorCard();

	// the sections still to come
	TSharedRef<SWidget> MakeSoonPage();

	TSharedRef<SWidget> MakeBottomBar();
	TSharedRef<SWidget> MakePlates();
	TSharedRef<SWidget> MakePlate(int32 Index);

	/** Loads /Game/UI/T_UI_<Name> and crops it to the shape it is shown in, around a vertical focus point. */
	void LoadPicture(FSlateBrush& Brush, const FString& Name, float Aspect, float Focus = 0.5f);

	void ShowNews(int32 Index);

	TWeakObjectPtr<APlayerController> Owner;
	FSimpleDelegate OnDeploy;
	FSimpleDelegate OnSettings;
	FBFFocusOperator OnFocusOperator;
	TAttribute<bool> SquadInView;

	TArray<FMember> Members;
	TArray<TObjectPtr<UTexture2D>> Pictures;
	/** The place of the match: the picture on the card is the one of the map chosen, by its number in Maps(). */
	TArray<FSlateBrush> MapPictures;
	FSlateBrush MapPicture;
	int32 MapIndex = 0;
	FSlateBrush CamoPicture;
	TArray<FSlateBrush> NewsPictures;

	/** The left column: slides in when the section changes. */
	TSharedPtr<SBox> Page;
	float PageTime = 0.f;
	float ViewWidth = 1920.f;

	EBFSide Side = EBFSide::Attack;
	EBFMode Mode = EBFMode::Ranked;
	/** The rules of every kind of match as the player left them, by the value of EBFMode. */
	TArray<FBFRules> Choices;
	/** Quick match: 0 an objective by turns, otherwise 1 + the objective. */
	int32 QuickGoal = 0;
	/** Custom match: the side of the first round, None to draw it. */
	EBFSide CustomSide = EBFSide::None;
	TObjectPtr<UBFCareer> Career;
	int32 Tab = Tab_Play;
	int32 Selected = 0;
	int32 News = 0;
	float NewsTime = 0.f;

	FText ToastText;
	float ToastTimeLeft = 0.f;
};
