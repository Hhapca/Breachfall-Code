#include "Comms/BFPhrases.h"

#include "Breachfall.h"
#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

#define LOCTEXT_NAMESPACE "BFPhrases"

namespace BFPhrasesInternal
{
	/** The index of a phrase travels in one byte, and 255 is "no phrase". */
	constexpr int32 MostPhrases = 64;

	struct FState
	{
		BFPhrases::FBook Book;
		bool bFallback = false;
	};

	void ReadTexts(const TSharedPtr<FJsonObject>& Root, const TCHAR* Field, TArray<FText>& Out)
	{
		const TArray<TSharedPtr<FJsonValue>>* List = nullptr;
		if (!Root->TryGetArrayField(Field, List))
		{
			return;
		}
		for (const TSharedPtr<FJsonValue>& Entry : *List)
		{
			const TSharedPtr<FJsonObject>* One = nullptr;
			FString Text;
			if (Entry.IsValid() && Entry->TryGetObject(One) && (*One)->TryGetStringField(TEXT("testo"), Text) && !Text.TrimStartAndEnd().IsEmpty())
			{
				Out.Add(FText::FromString(Text.TrimStartAndEnd()));
			}
		}
	}

	BFPhrases::FBook BuiltIn()
	{
		BFPhrases::FBook Book;
		Book.Wheel = {
			{ TEXT("pericolo"), LOCTEXT("Danger", "Pericolo!"), TEXT("ico_bell"), true },
			{ TEXT("nemico_qui"), LOCTEXT("EnemyHere", "Nemico qui"), TEXT("role_recon"), true },
			{ TEXT("aiuto"), LOCTEXT("Help", "Mi serve aiuto"), TEXT("ico_plus"), false },
			{ TEXT("sto_arrivando"), LOCTEXT("Coming", "Sto arrivando"), TEXT("ico_arrow"), false } };
		Book.Tips = { LOCTEXT("TipDrone", "Usa il drone prima di entrare") };
		Book.Consolations = { LOCTEXT("Out", "La squadra conta su di te") };
		return Book;
	}

	const FState& Get()
	{
		static const FState State = []
		{
			FState New;
			FString Json;
			const FString Path = FPaths::ProjectContentDir() / TEXT("Data/frasi.json");
			if (!FFileHelper::LoadFileToString(Json, *Path) || !BFPhrases::Parse(Json, New.Book))
			{
				UE_LOG(LogBreachfall, Warning, TEXT("Phrases: '%s' cannot be used, the built-in ones take its place."), *Path);
				New.Book = BuiltIn();
				New.bFallback = true;
			}
			return New;
		}();
		return State;
	}
}

bool BFPhrases::Parse(const FString& Json, FBook& Out)
{
	TSharedPtr<FJsonObject> Root;
	const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Json);
	const TArray<TSharedPtr<FJsonValue>>* List = nullptr;
	if (!FJsonSerializer::Deserialize(Reader, Root) || !Root.IsValid() || !Root->TryGetArrayField(TEXT("ruota_comunicazione"), List))
	{
		return false;
	}
	FBook Book;
	for (const TSharedPtr<FJsonValue>& Entry : *List)
	{
		const TSharedPtr<FJsonObject>* One = nullptr;
		FString Id;
		FString Text;
		if (!Entry.IsValid() || !Entry->TryGetObject(One) || !(*One)->TryGetStringField(TEXT("id"), Id) || !(*One)->TryGetStringField(TEXT("testo"), Text)
			|| Id.IsEmpty() || Text.TrimStartAndEnd().IsEmpty() || Book.Wheel.Num() >= BFPhrasesInternal::MostPhrases)
		{
			continue;
		}
		FBFPhrase& New = Book.Wheel.AddDefaulted_GetRef();
		New.Id = FName(*Id);
		New.Text = FText::FromString(Text.TrimStartAndEnd());
		FString Symbol;
		if ((*One)->TryGetStringField(TEXT("simbolo"), Symbol) && !Symbol.IsEmpty())
		{
			New.Symbol = FName(*Symbol);
		}
		(*One)->TryGetBoolField(TEXT("punto"), New.bPlace);
	}
	BFPhrasesInternal::ReadTexts(Root, TEXT("consigli_caricamento"), Book.Tips);
	BFPhrasesInternal::ReadTexts(Root, TEXT("schermata_eliminazione"), Book.Consolations);
	if (Book.Wheel.IsEmpty())
	{
		return false;
	}
	Out = MoveTemp(Book);
	return true;
}

const TArray<FBFPhrase>& BFPhrases::Wheel() { return BFPhrasesInternal::Get().Book.Wheel; }
const TArray<FText>& BFPhrases::Tips() { return BFPhrasesInternal::Get().Book.Tips; }
const TArray<FText>& BFPhrases::Consolations() { return BFPhrasesInternal::Get().Book.Consolations; }
bool BFPhrases::UsesFallback() { return BFPhrasesInternal::Get().bFallback; }

int32 BFPhrases::Pages()
{
	return FMath::Max(1, FMath::DivideAndRoundUp(Wheel().Num(), PerPage));
}

int32 BFPhrases::At(int32 Page, int32 Place)
{
	const int32 Index = Page * PerPage + Place;
	return Place >= 0 && Place < PerPage && Wheel().IsValidIndex(Index) ? Index : INDEX_NONE;
}

int32 BFPhrases::Find(FName Id)
{
	return Wheel().IndexOfByPredicate([Id](const FBFPhrase& One) { return One.Id == Id; });
}

FText BFPhrases::Pick(const TArray<FText>& From, int32 Number)
{
	return From.IsEmpty() ? FText::GetEmpty() : From[FMath::Abs(Number) % From.Num()];
}

#undef LOCTEXT_NAMESPACE
