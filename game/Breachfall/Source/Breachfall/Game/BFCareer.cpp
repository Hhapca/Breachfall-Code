#include "Game/BFCareer.h"

#include "Breachfall.h"
#include "Kismet/GameplayStatics.h"

#define LOCTEXT_NAMESPACE "BFCareer"

FText UBFCareer::TierName(int32 Tier)
{
	switch (FMath::Clamp(Tier, 0, TierCount - 1))
	{
	case 0: return LOCTEXT("Tier0", "BAVA");
	case 1: return LOCTEXT("Tier1", "REFOLO");
	case 2: return LOCTEXT("Tier2", "VENTO");
	case 3: return LOCTEXT("Tier3", "RAFFICA");
	case 4: return LOCTEXT("Tier4", "BURRASCA");
	case 5: return LOCTEXT("Tier5", "TEMPESTA");
	case 6: return LOCTEXT("Tier6", "FORTUNALE");
	default: return LOCTEXT("Tier7", "URAGANO");
	}
}

FText FBFRank::GetName() const
{
	return UBFCareer::TierName(Tier);
}

FText FBFRank::GetFullName() const
{
	static const TCHAR* Numerals[] = { TEXT(""), TEXT("I"), TEXT("II"), TEXT("III"), TEXT("IV"), TEXT("V") };
	return Division <= 0 ? GetName() : FText::Format(LOCTEXT("RankFull", "{0} {1}"), GetName(), FText::FromString(Numerals[FMath::Clamp(Division, 1, 5)]));
}

float FBFRank::GetProgress(int32 Points) const
{
	return Next <= Floor ? 1.f : FMath::Clamp(static_cast<float>(Points - Floor) / (Next - Floor), 0.f, 1.f);
}

FBFRank UBFCareer::RankOf(int32 InPoints)
{
	FBFRank Rank;
	const int32 Clamped = FMath::Max(0, InPoints);
	Rank.Tier = FMath::Min(Clamped / PointsPerTier, TierCount - 1);
	if (Rank.Tier == TierCount - 1)
	{
		// the highest rank has no divisions
		Rank.Division = 0;
		Rank.Floor = Rank.Tier * PointsPerTier;
		Rank.Next = -1;
		return Rank;
	}
	const int32 Step = PointsPerTier / 5;
	const int32 Inside = (Clamped - Rank.Tier * PointsPerTier) / Step; // 0..4
	Rank.Division = 5 - Inside;
	Rank.Floor = Rank.Tier * PointsPerTier + Inside * Step;
	Rank.Next = Rank.Floor + Step;
	return Rank;
}

int32 UBFCareer::CurrentSeason(const FDateTime& Now)
{
	const int32 Months = Now.GetYear() * 12 + Now.GetMonth() - (2026 * 12 + 12);
	return FMath::Max(1, Months / 3 + 1);
}

UBFCareer* UBFCareer::Load()
{
	UBFCareer* Career = Cast<UBFCareer>(UGameplayStatics::LoadGameFromSlot(SlotName(), 0));
	if (!Career)
	{
		Career = Cast<UBFCareer>(UGameplayStatics::CreateSaveGameObject(UBFCareer::StaticClass()));
	}
	const int32 Now = CurrentSeason();
	if (Career && Career->Season != Now)
	{
		Career->MoveToSeason(Now);
	}
	return Career;
}

void UBFCareer::MoveToSeason(int32 NewSeason)
{
	if (Season > 0)
	{
		// half way back to the start, and the placement matches again
		Points = StartPoints + (Points - StartPoints) / 2;
		Placement = 0;
		bShieldUsed = false;
		UE_LOG(LogBreachfall, Display, TEXT("Career: season %d, points back to %d"), NewSeason, Points);
	}
	Season = NewSeason;
}

void UBFCareer::Save()
{
	if (bKeepOnDisk)
	{
		UGameplayStatics::SaveGameToSlot(this, SlotName(), 0);
	}
}

float UBFCareer::GetBotSkill() const
{
	if (!IsPlaced())
	{
		return 0.45f;
	}
	return FMath::Clamp(0.2f + 0.8f * static_cast<float>(Points) / (PointsPerTier * (TierCount - 0.5f)), 0.2f, 1.f);
}

void UBFCareer::NoteCasualRound(bool bWon, int32 InKills, int32 InDeaths)
{
	// small steps, so that nobody notices one; long deathmatches count as a few rounds, not as twenty
	const float Fight = FMath::Clamp(static_cast<float>(InKills - InDeaths), -3.f, 3.f);
	CasualSkill = FMath::Clamp(CasualSkill + 0.03f * Fight + (bWon ? 0.015f : -0.025f), 0.1f, 0.95f);
	Save();
}

int32 UBFCareer::PointsFor(bool bWon, int32 MyRounds, int32 TheirRounds) const
{
	// the bots play at the player's level: the margin of rounds says how much better or worse it went
	const int32 Margin = FMath::Clamp(FMath::Abs(MyRounds - TheirRounds), 1, 5);
	int32 Change = bWon ? 26 + 2 * Margin : -(22 + 2 * Margin);
	if (!IsPlaced())
	{
		Change *= 2;
	}
	return Change;
}

int32 UBFCareer::Record(bool bWon, bool bAbandoned, int32 MyRounds, int32 TheirRounds, int32 InKills, int32 InDeaths, int32 InAssists)
{
	const int32 Before = Points;
	int32 Change = PointsFor(bWon && !bAbandoned, MyRounds, bAbandoned ? FMath::Max(TheirRounds, MyRounds + 3) : TheirRounds);
	if (Change < 0)
	{
		// the shield: the first defeat that would take the player under their rank leaves them at its bottom
		const int32 Bottom = RankOf(Before).Tier * PointsPerTier;
		if (Before + Change < Bottom && Before >= Bottom && !bShieldUsed && IsPlaced())
		{
			Change = Bottom - Before;
			bShieldUsed = true;
		}
	}
	else
	{
		bShieldUsed = false;
	}
	Points = FMath::Max(0, Before + Change);
	BestPoints = FMath::Max(BestPoints, Points);
	Placement = FMath::Min(Placement + 1, PlacementMatches);
	(bWon && !bAbandoned ? Wins : Losses) += 1;
	Abandons += bAbandoned ? 1 : 0;
	Kills += InKills;
	Deaths += InDeaths;
	Assists += InAssists;
	RoundsWon += MyRounds;
	RoundsLost += TheirRounds;

	FBFCareerMatch Match;
	Match.bWon = bWon && !bAbandoned;
	Match.bAbandoned = bAbandoned;
	Match.MyRounds = MyRounds;
	Match.TheirRounds = TheirRounds;
	Match.Change = Points - Before;
	Match.PointsAfter = Points;
	Match.Kills = InKills;
	Match.Deaths = InDeaths;
	Match.When = FDateTime::Now();
	Recent.Insert(Match, 0);
	if (Recent.Num() > 10)
	{
		Recent.SetNum(10);
	}
	Save();
	UE_LOG(LogBreachfall, Display, TEXT("Career: %s %d-%d%s, %+d points (%d, %s)"), Match.bWon ? TEXT("won") : TEXT("lost"), MyRounds, TheirRounds,
		bAbandoned ? TEXT(" (left)") : TEXT(""), Match.Change, Points, *GetRank().GetFullName().ToString());
	return Match.Change;
}

#undef LOCTEXT_NAMESPACE
