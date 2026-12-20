#pragma once

#include "Containers/Array.h"
#include "Containers/ArrayView.h"
#include "Math/UnrealMathUtility.h"

namespace RatRaceMatchScoring
{
	inline TArray<int32> FindWinners(TConstArrayView<int32> Scores)
	{
		int32 HighestScore = 0;
		for (const int32 Score : Scores)
		{
			HighestScore = FMath::Max(HighestScore, Score);
		}

		TArray<int32> Winners;
		if (HighestScore > 0)
		{
			for (int32 PlayerIndex = 0; PlayerIndex < Scores.Num(); ++PlayerIndex)
			{
				if (Scores[PlayerIndex] == HighestScore)
				{
					Winners.Add(PlayerIndex);
				}
			}
		}
		return Winners;
	}
}
