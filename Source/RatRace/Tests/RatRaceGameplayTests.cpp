#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/WorldSettings.h"
#include "../RatRaceCharacter.h"
#include "../RatRaceGameMode.h"
#include "../RatRaceTailComponent.h"
#include "Tests/AutomationCommon.h"
#include "TimerManager.h"

namespace
{
	constexpr EAutomationTestFlags GameplayTestFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter;

	struct FRatRaceTestMatch
	{
		bool Start(FAutomationTestBase& Test)
		{
			if (!World.CreateTestWorld(EWorldType::Game))
			{
				World.ForwardErrorMessages(&Test);
				return false;
			}

			UWorld* PlayWorld = World.GetTestWorld();
			UGameInstance* GameInstance = PlayWorld->GetGameInstance();
			FWorldContext& Context = GEngine->GetWorldContextFromWorldChecked(PlayWorld);
			// A viewport client gives local players their normal indices without a window or an input device.
			Context.GameViewport = NewObject<UGameViewportClient>(GEngine);
			Context.GameViewport->Init(Context, GameInstance, false);
			PlayWorld->GetWorldSettings()->DefaultGameMode = ARatRaceGameMode::StaticClass();

			FString Error;
			ULocalPlayer* FirstPlayer = GameInstance->CreateLocalPlayer(0, Error, false);
			if (!Test.TestNotNull(FString::Printf(TEXT("First local player: %s"), *Error), FirstPlayer))
			{
				return false;
			}
			if (!World.BeginPlayInTestWorld())
			{
				World.ForwardErrorMessages(&Test);
				return false;
			}
			const bool bPlayerSpawned = FirstPlayer->SpawnPlayActor(TEXT(""), Error, PlayWorld);
			if (!Test.TestTrue(FString::Printf(TEXT("Spawn first local player: %s"), *Error), bPlayerSpawned))
			{
				return false;
			}

			Mode = CastChecked<ARatRaceGameMode>(PlayWorld->GetAuthGameMode());
			for (ULocalPlayer* Player : GameInstance->GetLocalPlayers())
			{
				APlayerController* Controller = Player->GetPlayerController(PlayWorld);
				if (!Test.TestNotNull(TEXT("Local player controller"), Controller) ||
					!Test.TestNotNull(TEXT("Possessed RatRace character"), Cast<ARatRaceCharacter>(Controller->GetPawn())))
				{
					return false;
				}
				Controllers.Add(Controller);
			}
			World.TickTestWorld();
			return Test.TestEqual(TEXT("Default match starts with four players"), Mode->GetAlivePlayerCount(), 4);
		}

		bool AdvanceTo(FAutomationTestBase& Test, ERatRaceMatchPhase Phase)
		{
			for (int32 Frame = 0; Frame < 100 && Mode->GetMatchPhase() != Phase; ++Frame)
			{
				World.TickTestWorld(0.1f);
			}
			return Test.TestEqual(TEXT("Expected match phase reached"), Mode->GetMatchPhase(), Phase);
		}

		ARatRaceCharacter* Rat(int32 PlayerIndex) const
		{
			return CastChecked<ARatRaceCharacter>(Controllers[PlayerIndex]->GetPawn());
		}

		void PlaceForTailGrab()
		{
			Rat(0)->SetActorLocationAndRotation(FVector(0, -1800, 100), FRotator::ZeroRotator);
			Rat(1)->SetActorLocationAndRotation(FVector(200, -1800, 100), FRotator::ZeroRotator);
		}

		FTestWorldWrapper World;
		ARatRaceGameMode* Mode = nullptr;
		TArray<APlayerController*> Controllers;
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRatRaceRoundLifecycleTest, "RatRace.World.Match.Lifecycle", GameplayTestFlags)

bool FRatRaceRoundLifecycleTest::RunTest(const FString& Parameters)
{
	FRatRaceTestMatch Match;
	if (!Match.Start(*this))
	{
		return false;
	}

	TestEqual(TEXT("Start in round one"), Match.Mode->GetCurrentRound(), 1);
	TestEqual(TEXT("Start in countdown"), Match.Mode->GetMatchPhase(), ERatRaceMatchPhase::Countdown);
	TestTrue(TEXT("Movement input locked in countdown"), Match.Controllers[0]->IsMoveInputIgnored());
	TestFalse(TEXT("Cannot restart during countdown"), Match.Mode->StartNextMatch());

	for (int32 Round = 1; Round <= 3; ++Round)
	{
		TestEqual(TEXT("Round number advances once"), Match.Mode->GetCurrentRound(), Round);
		if (!Match.AdvanceTo(*this, ERatRaceMatchPhase::Playing))
		{
			return false;
		}
		TestFalse(TEXT("Movement input enabled during play"), Match.Controllers[0]->IsMoveInputIgnored());
		Match.Mode->FinishCurrentRound();
		TestEqual(TEXT("Show round results"), Match.Mode->GetMatchPhase(), ERatRaceMatchPhase::RoundResults);
		TestTrue(TEXT("Movement input locked during results"), Match.Controllers[0]->IsMoveInputIgnored());
		if (!Match.AdvanceTo(*this, Round < 3 ? ERatRaceMatchPhase::Countdown : ERatRaceMatchPhase::MatchResults))
		{
			return false;
		}
	}

	TestEqual(TEXT("Score accumulates across three rounds"), Match.Mode->GetPlayerScore(0), 3);
	TestTrue(TEXT("Everyone ties after surviving all rounds"),
		Match.Mode->GetMatchWinnerPlayerIndices() == TArray<int32>{0, 1, 2, 3});
	TestTrue(TEXT("Can restart after match results"), Match.Mode->StartNextMatch());
	TestEqual(TEXT("Restart returns to round one"), Match.Mode->GetCurrentRound(), 1);
	TestEqual(TEXT("Restart returns to countdown"), Match.Mode->GetMatchPhase(), ERatRaceMatchPhase::Countdown);
	for (int32 Index = 0; Index < Match.Controllers.Num(); ++Index)
	{
		TestEqual(TEXT("Restart clears player scores"), Match.Mode->GetPlayerScore(Index), 0);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRatRaceRematchAfterEliminationTest, "RatRace.World.Match.RematchAfterElimination", GameplayTestFlags)

bool FRatRaceRematchAfterEliminationTest::RunTest(const FString& Parameters)
{
	FRatRaceTestMatch Match;
	if (!Match.Start(*this))
	{
		return false;
	}

	for (int32 Round = 1; Round <= 3; ++Round)
	{
		if (!Match.AdvanceTo(*this, ERatRaceMatchPhase::Playing))
		{
			return false;
		}
		if (Round == 3)
		{
			Match.Mode->EliminatePlayerForRound(Match.Controllers[0]);
			Match.Mode->EliminatePlayerForRound(Match.Controllers[1]);
			TestTrue(TEXT("Eliminated player is hidden before rematch"), Match.Rat(0)->IsHidden());
			TestEqual(TEXT("Two players remain in final round"), Match.Mode->GetAlivePlayerCount(), 2);
		}
		Match.Mode->FinishCurrentRound();
		if (!Match.AdvanceTo(*this, Round < 3 ? ERatRaceMatchPhase::Countdown : ERatRaceMatchPhase::MatchResults))
		{
			return false;
		}
	}

	TestTrue(TEXT("Only the two leaders win the match"),
		Match.Mode->GetMatchWinnerPlayerIndices() == TArray<int32>{2, 3});
	TestTrue(TEXT("Rematch starts from results"), Match.Mode->StartNextMatch());
	TestEqual(TEXT("Rematch starts in round one"), Match.Mode->GetCurrentRound(), 1);
	TestEqual(TEXT("Rematch starts with countdown"), Match.Mode->GetMatchPhase(), ERatRaceMatchPhase::Countdown);
	TestEqual(TEXT("All players return to the rematch"), Match.Mode->GetAlivePlayerCount(), 4);
	for (int32 Index = 0; Index < Match.Controllers.Num(); ++Index)
	{
		TestEqual(TEXT("Rematch resets each score"), Match.Mode->GetPlayerScore(Index), 0);
		TestFalse(TEXT("Rematch clears elimination"), Match.Mode->IsPlayerEliminated(Match.Controllers[Index]));
		TestFalse(TEXT("Rematch makes each pawn visible"), Match.Rat(Index)->IsHidden());
	}
	TestFalse(TEXT("Rematch is rejected during countdown"), Match.Mode->StartNextMatch());
	TestEqual(TEXT("Rejected rematch leaves round unchanged"), Match.Mode->GetCurrentRound(), 1);
	TestEqual(TEXT("Rejected rematch leaves phase unchanged"), Match.Mode->GetMatchPhase(), ERatRaceMatchPhase::Countdown);
	TestEqual(TEXT("Rejected rematch leaves player count unchanged"), Match.Mode->GetAlivePlayerCount(), 4);
	for (int32 Index = 0; Index < Match.Controllers.Num(); ++Index)
	{
		TestEqual(TEXT("Rejected rematch leaves scores unchanged"), Match.Mode->GetPlayerScore(Index), 0);
	}
	if (!Match.AdvanceTo(*this, ERatRaceMatchPhase::Playing))
	{
		return false;
	}
	for (int32 Index = 0; Index < 2; ++Index)
	{
		TestFalse(TEXT("Returning player can receive movement input"), Match.Controllers[Index]->IsMoveInputIgnored());
		TestTrue(TEXT("Returning player has movement restored"), Match.Rat(Index)->GetCharacterMovement()->IsMovingOnGround());
	}
	const FVector FirstBeforeMove = Match.Rat(0)->GetActorLocation();
	const FVector SecondBeforeMove = Match.Rat(1)->GetActorLocation();
	for (int32 Frame = 0; Frame < 8; ++Frame)
	{
		Match.Rat(0)->AddMovementInput(FVector::ForwardVector);
		Match.Rat(1)->AddMovementInput(FVector::ForwardVector);
		Match.World.TickTestWorld(0.02f);
	}
	TestTrue(TEXT("First eliminated player moves in rematch"),
		Match.Rat(0)->GetActorLocation().X > FirstBeforeMove.X + 1.f);
	TestTrue(TEXT("Second eliminated player moves in rematch"),
		Match.Rat(1)->GetActorLocation().X > SecondBeforeMove.X + 1.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRatRaceRoundScoringTest, "RatRace.World.Match.Scoring", GameplayTestFlags)

bool FRatRaceRoundScoringTest::RunTest(const FString& Parameters)
{
	FRatRaceTestMatch Match;
	if (!Match.Start(*this) || !Match.AdvanceTo(*this, ERatRaceMatchPhase::Playing))
	{
		return false;
	}

	Match.Mode->EliminatePlayerForRound(Match.Controllers[1]);
	Match.Mode->EliminatePlayerForRound(Match.Controllers[1]);
	TestEqual(TEXT("Eliminating the same player twice removes only one"), Match.Mode->GetAlivePlayerCount(), 3);
	TestEqual(TEXT("Round continues with three survivors"), Match.Mode->GetMatchPhase(), ERatRaceMatchPhase::Playing);
	const float Remaining = Match.Mode->GetPhaseTimeRemaining();
	TestTrue(TEXT("Round timer is active"), Remaining > 0.f);
	// Advance the real timer in one step. The hazard can telegraph but cannot strike before round cleanup.
	Match.World.GetTestWorld()->GetTimerManager().Tick(Remaining + 0.1f);
	TestEqual(TEXT("Round timer ends play"), Match.Mode->GetMatchPhase(), ERatRaceMatchPhase::RoundResults);
	Match.Mode->FinishCurrentRound();
	TestEqual(TEXT("Player one earns one point"), Match.Mode->GetPlayerScore(0), 1);
	TestEqual(TEXT("Eliminated player earns no point"), Match.Mode->GetPlayerScore(1), 0);
	TestEqual(TEXT("Player three earns one point"), Match.Mode->GetPlayerScore(2), 1);
	TestEqual(TEXT("Player four earns one point"), Match.Mode->GetPlayerScore(3), 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRatRaceRoundEliminationTest, "RatRace.World.Match.EliminationAndRecovery", GameplayTestFlags)

bool FRatRaceRoundEliminationTest::RunTest(const FString& Parameters)
{
	FRatRaceTestMatch Match;
	if (!Match.Start(*this) || !Match.AdvanceTo(*this, ERatRaceMatchPhase::Playing))
	{
		return false;
	}

	ARatRaceCharacter* Eliminated = Match.Rat(0);
	Match.Mode->EliminatePlayerForRound(Match.Controllers[0]);
	TestTrue(TEXT("Controller marked eliminated"), Match.Mode->IsPlayerEliminated(Match.Controllers[0]));
	TestTrue(TEXT("Eliminated pawn hidden"), Eliminated->IsHidden());
	TestFalse(TEXT("Eliminated pawn no longer collides"), Eliminated->GetActorEnableCollision());
	TestEqual(TEXT("Eliminated pawn cannot move"), Eliminated->GetCharacterMovement()->MovementMode.GetValue(), MOVE_None);

	Match.Mode->EliminatePlayerForRound(Match.Controllers[1]);
	Match.Mode->EliminatePlayerForRound(Match.Controllers[2]);
	TestEqual(TEXT("Only one player remains"), Match.Mode->GetAlivePlayerCount(), 1);
	TestEqual(TEXT("Last survivor ends the round early"), Match.Mode->GetMatchPhase(), ERatRaceMatchPhase::RoundResults);
	TestEqual(TEXT("Last survivor earns a point"), Match.Mode->GetPlayerScore(3), 1);
	if (!Match.AdvanceTo(*this, ERatRaceMatchPhase::Countdown))
	{
		return false;
	}
	TestFalse(TEXT("Elimination cleared"), Match.Mode->IsPlayerEliminated(Match.Controllers[0]));
	TestEqual(TEXT("All players return"), Match.Mode->GetAlivePlayerCount(), 4);
	TestFalse(TEXT("Returning pawn is visible"), Eliminated->IsHidden());
	TestTrue(TEXT("Returning pawn collides"), Eliminated->GetActorEnableCollision());
	TestTrue(TEXT("Movement input still locked during countdown"), Match.Controllers[0]->IsMoveInputIgnored());
	if (!Match.AdvanceTo(*this, ERatRaceMatchPhase::Playing))
	{
		return false;
	}
	TestFalse(TEXT("Movement input is enabled in the next round"), Match.Controllers[0]->IsMoveInputIgnored());
	TestTrue(TEXT("Movement component has left MOVE_None"), Eliminated->GetCharacterMovement()->IsMovingOnGround());
	const FVector BeforeMove = Eliminated->GetActorLocation();
	for (int32 Frame = 0; Frame < 8; ++Frame)
	{
		Eliminated->AddMovementInput(FVector::ForwardVector);
		Match.World.TickTestWorld(0.02f);
	}
	TestTrue(TEXT("Previously eliminated pawn moves under input"), Eliminated->GetActorLocation().X > BeforeMove.X + 1.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRatRaceTailGrabTest, "RatRace.World.Tail.GrabAndRelease", GameplayTestFlags)

bool FRatRaceTailGrabTest::RunTest(const FString& Parameters)
{
	FRatRaceTestMatch Match;
	if (!Match.Start(*this) || !Match.AdvanceTo(*this, ERatRaceMatchPhase::Playing))
	{
		return false;
	}

	URatRaceTailComponent* Grabber = Match.Rat(0)->GetTail();
	URatRaceTailComponent* Target = Match.Rat(1)->GetTail();
	UCharacterMovementComponent* Movement = Match.Rat(1)->GetCharacterMovement();
	const bool bOriginalOrientation = Movement->bOrientRotationToMovement;
	TestFalse(TEXT("Out-of-range tails cannot be grabbed"), Grabber->TryGrab());
	Match.PlaceForTailGrab();
	if (!TestTrue(TEXT("Grab nearby tail"), Grabber->TryGrab()))
	{
		return false;
	}
	TestEqual(TEXT("Grabber references the target"), Grabber->GetHeldTail(), Target);
	TestEqual(TEXT("Target references the holder"), Target->GetHolder(), static_cast<APawn*>(Match.Rat(0)));
	TestFalse(TEXT("Grab suspends rotation toward movement"), Movement->bOrientRotationToMovement);
	Match.Rat(2)->SetActorLocationAndRotation(FVector(0, -1740, 100), FRotator::ZeroRotator);
	TestFalse(TEXT("A second player cannot grab the held tail"), Match.Rat(2)->GetTail()->TryGrab());
	Grabber->Release();
	Grabber->Release();
	TestFalse(TEXT("Release clears grabber"), Grabber->IsHoldingTail());
	TestNull(TEXT("Release clears target"), Target->GetHolder());
	TestEqual(TEXT("Release restores orientation setting"), Movement->bOrientRotationToMovement, bOriginalOrientation);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRatRaceTailBreakTest, "RatRace.World.Tail.BreakAtDistance", GameplayTestFlags)

bool FRatRaceTailBreakTest::RunTest(const FString& Parameters)
{
	FRatRaceTestMatch Match;
	if (!Match.Start(*this) || !Match.AdvanceTo(*this, ERatRaceMatchPhase::Playing))
	{
		return false;
	}
	Match.PlaceForTailGrab();
	URatRaceTailComponent* Grabber = Match.Rat(0)->GetTail();
	if (!TestTrue(TEXT("Grab before testing break distance"), Grabber->TryGrab()))
	{
		return false;
	}
	Match.Rat(1)->SetActorLocation(FVector(1000, -1800, 100));
	Match.World.TickTestWorld();
	TestFalse(TEXT("Excess distance breaks the grab"), Grabber->IsHoldingTail());
	TestNull(TEXT("Distance break clears holder reference"), Match.Rat(1)->GetTail()->GetHolder());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRatRaceEliminatedTailTest, "RatRace.World.Tail.EliminatedTarget", GameplayTestFlags)

bool FRatRaceEliminatedTailTest::RunTest(const FString& Parameters)
{
	FRatRaceTestMatch Match;
	if (!Match.Start(*this) || !Match.AdvanceTo(*this, ERatRaceMatchPhase::Playing))
	{
		return false;
	}
	Match.PlaceForTailGrab();
	URatRaceTailComponent* Grabber = Match.Rat(0)->GetTail();
	URatRaceTailComponent* Target = Match.Rat(1)->GetTail();
	UCharacterMovementComponent* Movement = Match.Rat(1)->GetCharacterMovement();
	const bool bOriginalOrientation = Movement->bOrientRotationToMovement;
	if (!TestTrue(TEXT("Grab target before elimination"), Grabber->TryGrab()))
	{
		return false;
	}
	Match.Mode->EliminatePlayerForRound(Match.Controllers[1]);
	TestEqual(TEXT("Round remains in play after one elimination"), Match.Mode->GetMatchPhase(), ERatRaceMatchPhase::Playing);
	TestFalse(TEXT("Elimination clears grabber reference"), Grabber->IsHoldingTail());
	TestNull(TEXT("Elimination clears target holder"), Target->GetHolder());
	TestEqual(TEXT("Elimination restores orientation setting"), Movement->bOrientRotationToMovement, bOriginalOrientation);
	TestFalse(TEXT("Eliminated characters cannot be grabbed"), Grabber->TryGrab());
	return true;
}

#endif
