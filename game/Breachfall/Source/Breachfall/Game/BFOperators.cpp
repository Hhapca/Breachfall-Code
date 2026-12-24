#include "Game/BFOperators.h"

const TArray<FBFOperatorInfo>& BFOperators::All()
{
	static const TArray<FBFOperatorInfo> Squad = {
		{ TEXT("SCIROCCO"), EBFSide::Attack, 3, 1 },
		{ TEXT("BORA"), EBFSide::Attack, 2, 2 },
		{ TEXT("MAESTRALE"), EBFSide::Attack, 1, 3 },
		{ Recruit(), EBFSide::Attack, 2, 2, true },
		{ TEXT("GRECALE"), EBFSide::Defense, 3, 1 },
		{ TEXT("LIBECCIO"), EBFSide::Defense, 2, 2 },
		{ Recruit(), EBFSide::Defense, 2, 2, true },
	};
	return Squad;
}

const FBFOperatorInfo* BFOperators::Find(FName Callsign)
{
	const FName Card = Base(Callsign);
	return All().FindByPredicate([Card](const FBFOperatorInfo& One) { return One.Callsign == Card; });
}

TArray<FName> BFOperators::Specialists(EBFSide Side)
{
	TArray<FName> Names;
	for (const FBFOperatorInfo& One : All())
	{
		if (!One.bRecruit && (One.Side == Side || Side == EBFSide::None))
		{
			Names.Add(One.Callsign);
		}
	}
	return Names;
}

FName BFOperators::Recruit()
{
	return TEXT("RECLUTA");
}

FName BFOperators::RecruitCalled(int32 Number)
{
	return FName(*FString::Printf(TEXT("RECLUTA %d"), FMath::Max(Number, 1)));
}

bool BFOperators::IsRecruit(FName Callsign)
{
	return Callsign == Recruit() || RecruitNumber(Callsign) > 0;
}

int32 BFOperators::RecruitNumber(FName Callsign)
{
	const FString Name = Callsign.ToString();
	const FString Prefix = TEXT("RECLUTA ");
	return Name.StartsWith(Prefix, ESearchCase::IgnoreCase) ? FMath::Max(FCString::Atoi(*Name.Mid(Prefix.Len())), 0) : 0;
}

FName BFOperators::Base(FName Callsign)
{
	return RecruitNumber(Callsign) > 0 ? Recruit() : Callsign;
}

FName BFOperators::BodyOf(FName Callsign, EBFSide Side)
{
	if (!IsRecruit(Callsign))
	{
		return Callsign;
	}
	const TArray<FName> Faces = Specialists(Side);
	return Faces.IsEmpty() ? Callsign : Faces[(FMath::Max(RecruitNumber(Callsign), 1) - 1) % Faces.Num()];
}

TArray<FName> BFOperators::OfSide(EBFSide Side)
{
	TArray<FName> Names;
	for (const FBFOperatorInfo& One : All())
	{
		if (One.Side == Side)
		{
			Names.Add(One.Callsign);
		}
	}
	return Names;
}

float BFOperators::HealthOf(int32 Armor)
{
	switch (FMath::Clamp(Armor, 1, 3))
	{
	case 1: return 100.f;
	case 3: return 125.f;
	default: return 110.f;
	}
}

float BFOperators::SpeedScaleOf(int32 Speed)
{
	switch (FMath::Clamp(Speed, 1, 3))
	{
	case 1: return 0.75f;
	case 3: return 1.f;
	default: return 0.9f;
	}
}

float BFOperators::HealthOf(FName Callsign)
{
	const FBFOperatorInfo* One = Find(Callsign);
	return HealthOf(One ? One->Armor : 2);
}

float BFOperators::SpeedScaleOf(FName Callsign)
{
	const FBFOperatorInfo* One = Find(Callsign);
	return SpeedScaleOf(One ? One->Speed : 2);
}
