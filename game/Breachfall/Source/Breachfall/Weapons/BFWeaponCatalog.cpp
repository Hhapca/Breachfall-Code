#include "Weapons/BFWeaponCatalog.h"

#include "Breachfall.h"
#include "Dom/JsonObject.h"
#include "Game/BFOperators.h"
#include "Dom/JsonValue.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

namespace BFWeaponCatalogInternal
{
	struct FState
	{
		bool bLoaded = false;
		bool bUsedFallback = false;
		TArray<FBFWeaponData> Weapons;
	};

	FState& GetState()
	{
		static FState State;
		if (!State.bLoaded)
		{
			State.bLoaded = true;
			State.bUsedFallback = !BFWeaponCatalog::LoadFromFile(BFWeaponCatalog::DefaultPath(), State.Weapons);
		}
		return State;
	}

	bool TryReadFloat(const TSharedPtr<FJsonObject>& Obj, const TCHAR* Field, float& OutValue)
	{
		double Number = 0.0;
		if (!Obj->TryGetNumberField(Field, Number))
		{
			return false;
		}
		OutValue = static_cast<float>(Number);
		return true;
	}

	bool TryReadInt(const TSharedPtr<FJsonObject>& Obj, const TCHAR* Field, int32& OutValue)
	{
		double Number = 0.0;
		if (!Obj->TryGetNumberField(Field, Number))
		{
			return false;
		}
		OutValue = FMath::RoundToInt(static_cast<float>(Number));
		return true;
	}

	bool ParseWeapon(const TSharedPtr<FJsonObject>& Obj, FBFWeaponData& OutWeapon, const FString& FilePath, int32 Index)
	{
		if (!Obj.IsValid())
		{
			UE_LOG(LogBreachfall, Warning, TEXT("Weapon catalog: entry %d in '%s' is not a JSON object."), Index, *FilePath);
			return false;
		}

		FString NameStr;
		if (!Obj->TryGetStringField(TEXT("nome"), NameStr) || NameStr.TrimStartAndEnd().IsEmpty())
		{
			UE_LOG(LogBreachfall, Warning, TEXT("Weapon catalog: entry %d in '%s' is missing 'nome'."), Index, *FilePath);
			return false;
		}

		FBFWeaponData Data;
		Data.Name = FName(*NameStr.TrimStartAndEnd());

		if (!Obj->TryGetStringField(TEXT("tipo"), Data.Type) || Data.Type.TrimStartAndEnd().IsEmpty())
		{
			UE_LOG(LogBreachfall, Warning, TEXT("Weapon catalog: '%s' in '%s' is missing 'tipo'."), *NameStr, *FilePath);
			return false;
		}
		Obj->TryGetStringField(TEXT("calibro"), Data.Caliber);
		Obj->TryGetStringField(TEXT("note"), Data.Notes);
		Obj->TryGetStringField(TEXT("stato"), Data.Status);

		const bool bHasStats =
			TryReadFloat(Obj, TEXT("colpi_al_minuto"), Data.RoundsPerMinute) &&
			TryReadFloat(Obj, TEXT("danno"), Data.Damage) &&
			TryReadInt(Obj, TEXT("caricatore"), Data.MagazineSize) &&
			TryReadInt(Obj, TEXT("riserva"), Data.ReserveSize) &&
			TryReadFloat(Obj, TEXT("secondi_ricarica"), Data.ReloadSeconds) &&
			TryReadFloat(Obj, TEXT("rinculo_su_gradi"), Data.RecoilUp) &&
			TryReadFloat(Obj, TEXT("rinculo_lato_gradi"), Data.RecoilSide);
		if (!bHasStats || Data.RoundsPerMinute <= 0.f || Data.Damage <= 0.f || Data.MagazineSize <= 0 || Data.ReloadSeconds <= 0.f)
		{
			UE_LOG(LogBreachfall, Warning, TEXT("Weapon catalog: '%s' in '%s' has missing or invalid numeric stats."), *NameStr, *FilePath);
			return false;
		}

		Data.SetTypeDefaults();
		Obj->TryGetBoolField(TEXT("automatica"), Data.bAutomatic);
		TryReadInt(Obj, TEXT("pallini"), Data.Pellets);
		Data.Pellets = FMath::Clamp(Data.Pellets, 1, 20);

		// Falloff fields fall back to ZEFIRO's defaults if absent or null.
		const FBFWeaponData Zefiro = BFWeaponCatalog::DefaultZefiro();
		if (!TryReadFloat(Obj, TEXT("distanza_danno_pieno_m"), Data.FalloffStartM))
		{
			Data.FalloffStartM = Zefiro.FalloffStartM;
		}
		if (!TryReadFloat(Obj, TEXT("distanza_danno_minimo_m"), Data.FalloffEndM))
		{
			Data.FalloffEndM = Zefiro.FalloffEndM;
		}
		if (!TryReadFloat(Obj, TEXT("danno_minimo_percento"), Data.MinDamagePercent))
		{
			Data.MinDamagePercent = Zefiro.MinDamagePercent;
		}

		const TArray<TSharedPtr<FJsonValue>>* OperatorsArray = nullptr;
		if (Obj->TryGetArrayField(TEXT("operatori"), OperatorsArray) && OperatorsArray)
		{
			for (const TSharedPtr<FJsonValue>& Entry : *OperatorsArray)
			{
				FString Callsign;
				if (Entry.IsValid() && Entry->TryGetString(Callsign) && !Callsign.TrimStartAndEnd().IsEmpty())
				{
					Data.Operators.Add(FName(*Callsign.TrimStartAndEnd()));
				}
			}
		}

		OutWeapon = MoveTemp(Data);
		return true;
	}
}

void FBFWeaponData::SetTypeDefaults()
{
	const FString Kind = Type.ToLower();
	if (Kind.Contains(TEXT("mitraglietta")))
	{
		HipSpread = 1.6f;
		AimSpread = 0.16f;
		AimSeconds = 0.29f;
		RaiseSeconds = 0.14f;
		PassForce = 0.62f;
		PassDepth = 0.7f;
		ShotPitch = 1.14f;
	}
	else if (Kind.Contains(TEXT("mitragliatrice")))
	{
		HipSpread = 2.8f;
		AimSpread = 0.18f;
		AimSeconds = 0.47f;
		RaiseSeconds = 0.32f;
		PassForce = 0.75f;
		PassDepth = 1.2f;
		ShotPitch = 0.93f;
	}
	else if (Kind.Contains(TEXT("precisione")))
	{
		HipSpread = 3.4f;
		AimSpread = 0.03f;
		AimSeconds = 0.44f;
		RaiseSeconds = 0.28f;
		PassForce = 0.82f;
		PassDepth = 1.4f;
		ShotPitch = 0.74f;
		bAutomatic = false;
	}
	else if (Kind.Contains(TEXT("pompa")))
	{
		HipSpread = 3.2f; // the cone of the pellets
		AimSpread = 2.3f;
		AimSeconds = 0.27f;
		RaiseSeconds = 0.18f;
		PassForce = 0.45f;
		PassDepth = 0.3f;
		ShotPitch = 0.68f;
		bAutomatic = false;
		Pellets = 9;
	}
	else if (IsPistol())
	{
		HipSpread = 1.5f;
		AimSpread = 0.2f;
		AimSeconds = 0.2f;
		RaiseSeconds = 0.1f;
		PassForce = 0.55f;
		PassDepth = 0.5f;
		ShotPitch = 1.28f;
		bAutomatic = false;
	}
	else if (Damage >= 40.f)
	{
		ShotPitch = 0.86f; // the heavy rifles
		AimSeconds = 0.42f;
		RaiseSeconds = 0.24f;
	}
}

FString BFWeaponCatalog::DefaultPath()
{
	return FPaths::ProjectContentDir() / TEXT("Data/armi.json");
}

FBFWeaponData BFWeaponCatalog::DefaultZefiro()
{
	FBFWeaponData Zefiro;
	Zefiro.Name = TEXT("ZEFIRO");
	Zefiro.Type = TEXT("fucile d'assalto");
	Zefiro.Caliber = TEXT("5,56");
	Zefiro.RoundsPerMinute = 690.f;
	Zefiro.Damage = 36.f;
	Zefiro.MagazineSize = 30;
	Zefiro.ReserveSize = 120;
	Zefiro.ReloadSeconds = 2.2f;
	Zefiro.RecoilUp = 0.46f;
	Zefiro.RecoilSide = 0.2f;
	Zefiro.FalloffStartM = 25.f;
	Zefiro.FalloffEndM = 45.f;
	Zefiro.MinDamagePercent = 60.f;
	Zefiro.Notes = TEXT("Un colpo alla testa elimina sempre.");
	Zefiro.Status = TEXT("nel gioco");
	return Zefiro;
}

bool BFWeaponCatalog::LoadFromFile(const FString& FilePath, TArray<FBFWeaponData>& OutWeapons)
{
	OutWeapons.Reset();

	FString Text;
	if (!FFileHelper::LoadFileToString(Text, *FilePath))
	{
		UE_LOG(LogBreachfall, Warning, TEXT("Weapon catalog: could not read '%s', using ZEFIRO fallback."), *FilePath);
		OutWeapons.Add(DefaultZefiro());
		return false;
	}

	TSharedPtr<FJsonObject> Root;
	const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Text);
	if (!FJsonSerializer::Deserialize(Reader, Root) || !Root.IsValid())
	{
		UE_LOG(LogBreachfall, Warning, TEXT("Weapon catalog: invalid JSON in '%s', using ZEFIRO fallback."), *FilePath);
		OutWeapons.Add(DefaultZefiro());
		return false;
	}

	const TArray<TSharedPtr<FJsonValue>>* WeaponsArray = nullptr;
	if (!Root->TryGetArrayField(TEXT("armi"), WeaponsArray) || !WeaponsArray || WeaponsArray->IsEmpty())
	{
		UE_LOG(LogBreachfall, Warning, TEXT("Weapon catalog: missing or empty 'armi' array in '%s', using ZEFIRO fallback."), *FilePath);
		OutWeapons.Add(DefaultZefiro());
		return false;
	}

	for (int32 Index = 0; Index < WeaponsArray->Num(); ++Index)
	{
		const TSharedPtr<FJsonValue>& Value = (*WeaponsArray)[Index];
		FBFWeaponData Parsed;
		if (Value.IsValid() && BFWeaponCatalogInternal::ParseWeapon(Value->AsObject(), Parsed, FilePath, Index))
		{
			OutWeapons.Add(MoveTemp(Parsed));
		}
	}

	if (OutWeapons.IsEmpty())
	{
		UE_LOG(LogBreachfall, Warning, TEXT("Weapon catalog: no valid weapons found in '%s', using ZEFIRO fallback."), *FilePath);
		OutWeapons.Add(DefaultZefiro());
		return false;
	}

	return true;
}

const TArray<FBFWeaponData>& BFWeaponCatalog::All()
{
	return BFWeaponCatalogInternal::GetState().Weapons;
}

bool BFWeaponCatalog::UsedFallback()
{
	return BFWeaponCatalogInternal::GetState().bUsedFallback;
}

const FBFWeaponData* BFWeaponCatalog::FindIn(const TArray<FBFWeaponData>& Weapons, FName Name)
{
	const FString Target = Name.ToString();
	return Weapons.FindByPredicate([&Target](const FBFWeaponData& One)
	{
		return One.Name.ToString().Equals(Target, ESearchCase::IgnoreCase);
	});
}

const FBFWeaponData* BFWeaponCatalog::Find(FName Name)
{
	return FindIn(All(), Name);
}

TArray<FBFWeaponData> BFWeaponCatalog::ForOperatorIn(const TArray<FBFWeaponData>& Weapons, FName Callsign, bool bFallbackIfEmpty)
{
	TArray<FBFWeaponData> Result;
	const FString Target = Callsign.ToString();
	for (const FBFWeaponData& One : Weapons)
	{
		const bool bAssigned = One.Operators.ContainsByPredicate([&Target](FName Op)
		{
			return Op.ToString().Equals(Target, ESearchCase::IgnoreCase);
		});
		if (bAssigned)
		{
			Result.Add(One);
		}
	}
	if (Result.IsEmpty() && bFallbackIfEmpty)
	{
		Result.Add(DefaultZefiro());
	}
	return Result;
}

TArray<FBFWeaponData> BFWeaponCatalog::ForOperator(FName Callsign)
{
	return ForOperatorIn(All(), Callsign, UsedFallback());
}

TArray<FBFWeaponData> BFWeaponCatalog::Primaries(FName Callsign)
{
	TArray<FBFWeaponData> Result = ForOperator(BFOperators::Base(Callsign));
	Result.RemoveAll([](const FBFWeaponData& One) { return One.IsPistol(); });
	if (Result.IsEmpty())
	{
		const FBFWeaponData* Zefiro = Find(TEXT("ZEFIRO"));
		Result.Add(Zefiro ? *Zefiro : DefaultZefiro());
	}
	return Result;
}

FName BFWeaponCatalog::Pistol(FName Callsign)
{
	const TArray<FBFWeaponData> Mine = ForOperator(BFOperators::Base(Callsign));
	const FBFWeaponData* Found = Mine.FindByPredicate([](const FBFWeaponData& One) { return One.IsPistol(); });
	return Found ? Found->Name : NAME_None;
}
