#pragma once

#include "CoreMinimal.h"
#include "Math/RandomStream.h"

/** One launchable mini-game. The catalog is the single source for lobby info, map paths and Random Match eligibility. */
struct RATRACE_API FRatRaceMiniGameDef
{
	FName Id = NAME_None;
	FText Title;
	FText LobbyRules;
	FString MapPath;

	/** Disabled entries never launch and never enter the rotation. */
	bool bEnabled = true;

	/** Whether Random Match may pick this mini-game. */
	bool bInRandomRotation = true;

	int32 MinPlayers = 2;
	int32 MaxPlayers = 4;
};

namespace RatRaceMiniGames
{
	RATRACE_API FName CatPawsId();
	RATRACE_API FName PlagueRatId();
	RATRACE_API FName TugOfWarId();

	/** Playable mini-games. A new mini-game becomes part of Random Match by adding one entry here. */
	RATRACE_API const TArray<FRatRaceMiniGameDef>& GetCatalog();

	RATRACE_API const FRatRaceMiniGameDef* FindById(TConstArrayView<FRatRaceMiniGameDef> Catalog, FName Id);
	RATRACE_API const FRatRaceMiniGameDef* FindByMapPath(TConstArrayView<FRatRaceMiniGameDef> Catalog, const FString& MapPath);

	/** Ids Random Match may pick: enabled, in rotation, supporting PlayerCount, and with an existing map. */
	RATRACE_API TArray<FName> BuildRotationPool(
		TConstArrayView<FRatRaceMiniGameDef> Catalog,
		int32 PlayerCount,
		TFunctionRef<bool(const FString&)> MapExists);
}

/**
 * Shuffled bag: every pool entry is drawn once per cycle in random order, then the bag is refilled.
 * The first draw of a new cycle never repeats the previous game when an alternative exists.
 */
struct RATRACE_API FRatRaceShuffleBag
{
	void Seed(int32 InSeed);
	void Reset();

	/** Next game from Pool, or NAME_None for an empty pool. Entries missing from Pool are dropped from the bag. */
	FName Next(TConstArrayView<FName> Pool);

	FName GetLast() const { return Last; }

private:
	FRandomStream Stream = FRandomStream(1);
	TArray<FName> Bag;
	FName Last = NAME_None;
};

/** Random Match progress. Lives in UCoopGameInstance so it survives OpenLevel between arenas. */
struct RATRACE_API FRatRaceRotationMatchState
{
	bool bActive = false;
	bool bFinished = false;
	bool bRoundScoresCommitted = false;

	int32 Seed = 0;
	int32 PlayerCount = 0;
	int32 TotalRounds = 3;

	/** 1-based number of the round being played (or just finished). */
	int32 CurrentRound = 0;

	/** Cumulative scores through the last committed round. */
	TArray<int32> Scores;

	FName CurrentGameId = NAME_None;
	FName PreviousGameId = NAME_None;
	TArray<FName> PlayedGameIds;

	FRatRaceShuffleBag Bag;
};
