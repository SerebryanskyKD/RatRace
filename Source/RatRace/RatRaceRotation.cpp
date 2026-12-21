#include "RatRaceRotation.h"

#include "Misc/PackageName.h"

namespace RatRaceMiniGames
{
	FName CatPawsId()
	{
		return FName(TEXT("CatPaws"));
	}

	FName PlagueRatId()
	{
		return FName(TEXT("PlagueRat"));
	}

	FName TugOfWarId()
	{
		return FName(TEXT("TugOfWar"));
	}

	const TArray<FRatRaceMiniGameDef>& GetCatalog()
	{
		static const TArray<FRatRaceMiniGameDef> Catalog = []()
		{
			TArray<FRatRaceMiniGameDef> Entries;

			FRatRaceMiniGameDef& CatPaws = Entries.AddDefaulted_GetRef();
			CatPaws.Id = CatPawsId();
			CatPaws.Title = FText::FromString(TEXT("Cat Paws"));
			CatPaws.LobbyRules = FText::FromString(TEXT("Rules: Dodge the cat paws and survive until the timer ends. Surviving rats earn 1 point."));
			CatPaws.MapPath = TEXT("/Game/coop/maps/L_RatRace");

			FRatRaceMiniGameDef& PlagueRat = Entries.AddDefaulted_GetRef();
			PlagueRat.Id = PlagueRatId();
			PlagueRat.Title = FText::FromString(TEXT("Plague Rat"));
			PlagueRat.LobbyRules = FText::FromString(TEXT("Rules: 30s round. One rat starts plagued (+20% speed). Bite another rat (E / RT) to pass it on. Whoever is plagued at 0s loses; healthy rats earn 1 point."));
			PlagueRat.MapPath = TEXT("/Game/coop/maps/L_PlagueRat");

			FRatRaceMiniGameDef& TugOfWar = Entries.AddDefaulted_GetRef();
			TugOfWar.Id = TugOfWarId();
			TugOfWar.Title = FText::FromString(TEXT("Tug of War"));
			TugOfWar.LobbyRules = FText::FromString(TEXT("Rules: Hit your prompts to move outward. The two inner sections fall. Survive to earn 1 point."));
			TugOfWar.MapPath = TEXT("/Game/coop/maps/L_TugOfWar");

			return Entries;
		}();
		return Catalog;
	}

	const FRatRaceMiniGameDef* FindById(TConstArrayView<FRatRaceMiniGameDef> Catalog, FName Id)
	{
		return Catalog.FindByPredicate([Id](const FRatRaceMiniGameDef& Def) { return Def.Id == Id; });
	}

	const FRatRaceMiniGameDef* FindByMapPath(TConstArrayView<FRatRaceMiniGameDef> Catalog, const FString& MapPath)
	{
		const FString Trimmed = MapPath.TrimStartAndEnd();
		if (Trimmed.IsEmpty())
		{
			return nullptr;
		}

		return Catalog.FindByPredicate([&Trimmed](const FRatRaceMiniGameDef& Def)
		{
			return !Def.MapPath.IsEmpty() && Trimmed.EndsWith(FPackageName::GetShortName(Def.MapPath), ESearchCase::IgnoreCase);
		});
	}

	TArray<FName> BuildRotationPool(
		TConstArrayView<FRatRaceMiniGameDef> Catalog,
		int32 PlayerCount,
		TFunctionRef<bool(const FString&)> MapExists)
	{
		TArray<FName> Pool;
		for (const FRatRaceMiniGameDef& Def : Catalog)
		{
			if (!Def.bEnabled || !Def.bInRandomRotation || Def.Id.IsNone())
			{
				continue;
			}
			if (PlayerCount < Def.MinPlayers || PlayerCount > Def.MaxPlayers)
			{
				continue;
			}
			if (Def.MapPath.IsEmpty() || !MapExists(Def.MapPath))
			{
				continue;
			}
			Pool.AddUnique(Def.Id);
		}
		return Pool;
	}
}

void FRatRaceShuffleBag::Seed(int32 InSeed)
{
	Stream.Initialize(InSeed);
	Reset();
}

void FRatRaceShuffleBag::Reset()
{
	Bag.Reset();
	Last = NAME_None;
}

FName FRatRaceShuffleBag::Next(TConstArrayView<FName> Pool)
{
	if (Pool.IsEmpty())
	{
		Bag.Reset();
		return NAME_None;
	}

	Bag.RemoveAll([&Pool](FName Id) { return !Pool.Contains(Id); });

	if (Pool.Num() == 1)
	{
		Bag.Reset();
		Last = Pool[0];
		return Last;
	}

	if (Bag.IsEmpty())
	{
		Bag = TArray<FName>(Pool.GetData(), Pool.Num());
		for (int32 Index = Bag.Num() - 1; Index > 0; --Index)
		{
			Bag.Swap(Index, Stream.RandRange(0, Index));
		}

		// Never repeat the previous game across a cycle boundary when there is an alternative.
		if (Bag[0] == Last)
		{
			Bag.Swap(0, Stream.RandRange(1, Bag.Num() - 1));
		}
	}

	Last = Bag[0];
	Bag.RemoveAt(0);
	return Last;
}
