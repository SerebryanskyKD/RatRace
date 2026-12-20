#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "../RatRaceMatchScoring.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRatRaceMatchWinnersTest, "RatRace.Logic.Scoring.Winners",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FRatRaceMatchWinnersTest::RunTest(const FString& Parameters)
{
	using RatRaceMatchScoring::FindWinners;

	TestTrue(TEXT("No players means no winners"), FindWinners({}).IsEmpty());
	TestTrue(TEXT("Zero scores produce no winners"), FindWinners({0, 0, 0, 0}).IsEmpty());
	TestTrue(TEXT("Only the highest scorer wins"), FindWinners({1, 0, 3, 2}) == TArray<int32>{2});
	TestTrue(TEXT("Two leaders exclude lower scores"), FindWinners({2, 3, 1, 3}) == TArray<int32>{1, 3});
	TestTrue(TEXT("Three leaders exclude lower scores"), FindWinners({3, 1, 3, 3}) == TArray<int32>{0, 2, 3});
	TestTrue(TEXT("Ties return all winners in player order"), FindWinners({2, 1, 2, 2}) == TArray<int32>{0, 2, 3});
	return true;
}

#endif
