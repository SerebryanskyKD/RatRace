#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Animation/AnimData/IAnimationDataModel.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimSingleNodeInstance.h"
#include "AnimationRuntime.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "Engine/SkeletalMesh.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/WorldSettings.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "../CoopGameInstance.h"
#include "../RatRaceCatPawsHazard.h"
#include "../RatRaceCharacter.h"
#include "../RatRaceGameMode.h"
#include "../RatRaceTailComponent.h"
#include "Tests/AutomationCommon.h"
#include "TimerManager.h"

namespace
{
	constexpr EAutomationTestFlags GameplayTestFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter;

	FName GetPlayingClip(const ARatRaceCharacter* Rat)
	{
		UAnimSingleNodeInstance* Animation = Rat->GetMesh()->GetSingleNodeInstance();
		return Animation ? GetFNameSafe(Animation->GetCurrentAsset()) : NAME_None;
	}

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

		void PlaceTargetTailAtDistance(float Distance, const FVector& Direction = FVector::ForwardVector)
		{
			ARatRaceCharacter* Target = Rat(1);
			const FVector DesiredTailLocation = Rat(0)->GetTail()->GetGrabPointLocation() + Direction * Distance;
			Target->SetActorLocation(Target->GetActorLocation() + DesiredTailLocation - Target->GetTail()->GetComponentLocation());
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
	Match.PlaceTargetTailAtDistance(100.1f);
	TestFalse(TEXT("Tail beyond grab reach is rejected"), Grabber->TryGrab());
	Match.PlaceTargetTailAtDistance(100.f);
	if (!TestTrue(TEXT("Grab nearby tail"), Grabber->TryGrab()))
	{
		return false;
	}
	TestEqual(TEXT("Grabber references the target"), Grabber->GetHeldTail(), Target);
	TestEqual(TEXT("Target references the holder"), Target->GetHolder(), static_cast<APawn*>(Match.Rat(0)));
	TestFalse(TEXT("Grab suspends rotation toward movement"), Movement->bOrientRotationToMovement);
	Match.Rat(2)->SetActorLocationAndRotation(FVector(60, -1740, 100), FRotator::ZeroRotator);
	TestFalse(TEXT("A second player cannot grab the held tail"), Match.Rat(2)->GetTail()->TryGrab());
	Match.Rat(2)->SetActorLocationAndRotation(FVector(510, -1800, 100), FRotator::ZeroRotator);
	TestFalse(TEXT("Held target cannot start another grab"), Target->TryGrab());
	Target->Release();
	TestFalse(TEXT("Target release clears grabber"), Grabber->IsHoldingTail());
	TestNull(TEXT("Target release clears holder"), Target->GetHolder());
	TestFalse(TEXT("Target release stops pull tick"), Grabber->IsComponentTickEnabled());
	TestEqual(TEXT("Target release restores orientation"), Movement->bOrientRotationToMovement, bOriginalOrientation);
	Target->Release();
	if (!TestTrue(TEXT("Can grab again after target release"), Grabber->TryGrab()))
	{
		return false;
	}
	Grabber->Release();
	Grabber->Release();
	TestFalse(TEXT("Release clears grabber"), Grabber->IsHoldingTail());
	TestNull(TEXT("Release clears target"), Target->GetHolder());
	TestFalse(TEXT("Release stops pull tick"), Grabber->IsComponentTickEnabled());
	TestEqual(TEXT("Release restores orientation setting"), Movement->bOrientRotationToMovement, bOriginalOrientation);
	if (!TestTrue(TEXT("Can grab before holder elimination"), Grabber->TryGrab()))
	{
		return false;
	}
	Match.Mode->EliminatePlayerForRound(Match.Controllers[0]);
	TestFalse(TEXT("Holder elimination clears grabber"), Grabber->IsHoldingTail());
	TestNull(TEXT("Holder elimination clears target"), Target->GetHolder());
	TestFalse(TEXT("Holder elimination stops pull tick"), Grabber->IsComponentTickEnabled());
	TestEqual(TEXT("Holder elimination restores orientation"), Movement->bOrientRotationToMovement, bOriginalOrientation);
	TestFalse(TEXT("Eliminated holder cannot grab again"), Grabber->TryGrab());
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
	URatRaceTailComponent* Target = Match.Rat(1)->GetTail();
	UCharacterMovementComponent* Movement = Match.Rat(1)->GetCharacterMovement();
	const bool bOriginalOrientation = Movement->bOrientRotationToMovement;
	if (!TestTrue(TEXT("Grab before testing break distance"), Grabber->TryGrab()))
	{
		return false;
	}
	Match.PlaceTargetTailAtDistance(200.f);
	Grabber->TickComponent(0.016f, LEVELTICK_All, nullptr);
	TestTrue(TEXT("Link remains at break distance"), Grabber->IsHoldingTail());
	Match.PlaceTargetTailAtDistance(200.1f);
	Grabber->TickComponent(0.016f, LEVELTICK_All, nullptr);
	TestFalse(TEXT("Excess distance breaks the grab"), Grabber->IsHoldingTail());
	TestNull(TEXT("Distance break clears holder reference"), Target->GetHolder());
	TestFalse(TEXT("Distance break stops pull tick"), Grabber->IsComponentTickEnabled());
	TestEqual(TEXT("Distance break restores orientation"), Movement->bOrientRotationToMovement, bOriginalOrientation);
	Match.PlaceTargetTailAtDistance(100.f);
	if (!TestTrue(TEXT("Grab before testing vertical break distance"), Grabber->TryGrab()))
	{
		return false;
	}
	Match.PlaceTargetTailAtDistance(200.f, FVector::UpVector);
	Grabber->TickComponent(0.016f, LEVELTICK_All, nullptr);
	TestTrue(TEXT("Link remains at vertical break distance"), Grabber->IsHoldingTail());
	Match.PlaceTargetTailAtDistance(200.1f, FVector::UpVector);
	Grabber->TickComponent(0.016f, LEVELTICK_All, nullptr);
	TestFalse(TEXT("Excess vertical distance breaks the grab"), Grabber->IsHoldingTail());
	TestNull(TEXT("Vertical distance break clears holder reference"), Target->GetHolder());
	TestFalse(TEXT("Vertical distance break stops pull tick"), Grabber->IsComponentTickEnabled());
	TestEqual(TEXT("Vertical distance break restores orientation"), Movement->bOrientRotationToMovement, bOriginalOrientation);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRatRaceTailPullTest, "RatRace.World.Tail.PullAtSlack", GameplayTestFlags)

bool FRatRaceTailPullTest::RunTest(const FString& Parameters)
{
	FRatRaceTestMatch Match;
	if (!Match.Start(*this) || !Match.AdvanceTo(*this, ERatRaceMatchPhase::Playing))
	{
		return false;
	}
	Match.PlaceForTailGrab();
	URatRaceTailComponent* Grabber = Match.Rat(0)->GetTail();
	if (!TestTrue(TEXT("Grab before testing pull"), Grabber->TryGrab()))
	{
		return false;
	}
	Match.PlaceTargetTailAtDistance(10.f);
	Grabber->TickComponent(0.016f, LEVELTICK_All, nullptr);
	TestTrue(TEXT("No target input at slack length"), Match.Rat(1)->GetPendingMovementInputVector().IsNearlyZero());
	TestTrue(TEXT("No grabber input at slack length"), Match.Rat(0)->GetPendingMovementInputVector().IsNearlyZero());
	Match.PlaceTargetTailAtDistance(11.f);
	Grabber->TickComponent(0.016f, LEVELTICK_All, nullptr);
	TestTrue(TEXT("Target pulls toward grabber beyond slack"), Match.Rat(1)->GetPendingMovementInputVector().X < 0.f);
	TestTrue(TEXT("Grabber recoils beyond slack"), Match.Rat(0)->GetPendingMovementInputVector().X > 0.f);
	Match.Rat(1)->ConsumeMovementInputVector();
	Match.Rat(0)->ConsumeMovementInputVector();
	Match.PlaceTargetTailAtDistance(10.f, FVector::UpVector);
	Grabber->TickComponent(0.016f, LEVELTICK_All, nullptr);
	TestTrue(TEXT("No vertical target input at slack length"), Match.Rat(1)->GetPendingMovementInputVector().IsNearlyZero());
	TestTrue(TEXT("No vertical grabber input at slack length"), Match.Rat(0)->GetPendingMovementInputVector().IsNearlyZero());
	Match.PlaceTargetTailAtDistance(11.f, FVector::UpVector);
	Grabber->TickComponent(0.016f, LEVELTICK_All, nullptr);
	TestTrue(TEXT("Elevated target pulls down toward grabber beyond slack"), Match.Rat(1)->GetPendingMovementInputVector().Z < 0.f);
	TestTrue(TEXT("Grabber recoils upward beyond vertical slack"), Match.Rat(0)->GetPendingMovementInputVector().Z > 0.f);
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

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRatRaceTailGrabberBackwardMovementTest, "RatRace.World.Tail.GrabberFacingAndBackwardPull", GameplayTestFlags)

bool FRatRaceTailGrabberBackwardMovementTest::RunTest(const FString& Parameters)
{
	FRatRaceTestMatch Match;
	if (!Match.Start(*this) || !Match.AdvanceTo(*this, ERatRaceMatchPhase::Playing))
	{
		return false;
	}

	// Stop Cat Paws hazards while testing tail-grab orientation so random strikes cannot flake movement checks.
	if (ARatRaceCatPawsHazard* Hazard = Match.Mode->GetActiveCatPawsHazard())
	{
		Hazard->StopHazards();
	}

	ARatRaceCharacter* GrabberRat = Match.Rat(0);
	ARatRaceCharacter* HeldRat = Match.Rat(1);
	URatRaceTailComponent* GrabberTail = GrabberRat->GetTail();
	UCharacterMovementComponent* GrabberMove = GrabberRat->GetCharacterMovement();
	UCharacterMovementComponent* HeldMove = HeldRat->GetCharacterMovement();

	TestTrue(TEXT("Grabber starts with bOrientRotationToMovement enabled"), GrabberMove->bOrientRotationToMovement);
	TestTrue(TEXT("Held rat starts with bOrientRotationToMovement enabled"), HeldMove->bOrientRotationToMovement);

	// Place Grabber on open floor facing +X and Held ahead of it along +X, then grab.
	GrabberRat->SetActorLocationAndRotation(FVector(-600.f, -900.f, 95.f), FRotator::ZeroRotator, false, nullptr, ETeleportType::TeleportPhysics);
	HeldRat->SetActorLocationAndRotation(FVector(-400.f, -900.f, 95.f), FRotator::ZeroRotator, false, nullptr, ETeleportType::TeleportPhysics);
	Match.PlaceTargetTailAtDistance(80.f);
	if (!TestTrue(TEXT("Grabber grabs Held's tail"), GrabberTail->TryGrab()))
	{
		return false;
	}

	TestFalse(TEXT("Grabber suspends bOrientRotationToMovement while holding tail"), GrabberMove->bOrientRotationToMovement);
	TestFalse(TEXT("Held suspends bOrientRotationToMovement while being held"), HeldMove->bOrientRotationToMovement);

	// Push normal non-inverted input AWAY from Held (-X): Grabber must walk backward (-X) while STILL facing +X toward Held!
	const float GrabberStartX = GrabberRat->GetActorLocation().X;
	const float HeldStartX = HeldRat->GetActorLocation().X;
	for (int32 Frame = 0; Frame < 30; ++Frame)
	{
		GrabberRat->AddMovementInput(-FVector::ForwardVector, 1.f);
		Match.World.TickTestWorld(0.02f);

		const FVector ToHeld = (HeldRat->GetActorLocation() - GrabberRat->GetActorLocation()).GetSafeNormal2D();
		const FVector GrabberForward = GrabberRat->GetActorForwardVector().GetSafeNormal2D();
		TestTrue(TEXT("Grabber stays oriented toward Held while backing up"),
			FVector::DotProduct(GrabberForward, ToHeld) > 0.95f);
	}

	TestTrue(TEXT("Grabber moved backward under non-inverted -X input"), GrabberRat->GetActorLocation().X < GrabberStartX - 30.f);
	TestTrue(TEXT("Held rat was pulled backward along with Grabber"), HeldRat->GetActorLocation().X < HeldStartX - 5.f);
	const float TugCenterDistance = FVector::Dist2D(GrabberRat->GetActorLocation(), HeldRat->GetActorLocation());
	TestTrue(TEXT("Tug keeps natural hand-to-tail distance without capsule overlap"),
		TugCenterDistance >= 95.f && TugCenterDistance <= 155.f);
	TestEqual(TEXT("Successful grab plays the one-shot animation"), GetPlayingClip(GrabberRat), FName(TEXT("A_Rat_Grab")));
	for (int32 Frame = 0; Frame < 12; ++Frame)
	{
		Match.World.TickTestWorld(0.02f);
	}
	TestEqual(TEXT("Sustained hold plays Tug"), GetPlayingClip(GrabberRat), FName(TEXT("A_Rat_Tug")));

	// Release restores orientation on BOTH Grabber and Held, and normal movement turns Grabber toward -X again.
	GrabberTail->Release();
	TestTrue(TEXT("Release restores Grabber bOrientRotationToMovement"), GrabberMove->bOrientRotationToMovement);
	TestTrue(TEXT("Release restores Held bOrientRotationToMovement"), HeldMove->bOrientRotationToMovement);

	for (int32 Frame = 0; Frame < 20; ++Frame)
	{
		GrabberRat->AddMovementInput(-FVector::ForwardVector, 1.f);
		Match.World.TickTestWorld(0.02f);
	}
	TestTrue(TEXT("After release, Grabber turns naturally toward -X movement direction"),
		FVector::DotProduct(GrabberRat->GetActorForwardVector().GetSafeNormal2D(), -FVector::ForwardVector) > 0.8f);
	TestTrue(TEXT("Release leaves the Tug animation"), GetPlayingClip(GrabberRat) != TEXT("A_Rat_Tug"));

	// Verify orientation restoration when Held is eliminated while grabbed.
	GrabberRat->SetActorLocationAndRotation(FVector(-600.f, -900.f, 95.f), FRotator::ZeroRotator, false, nullptr, ETeleportType::TeleportPhysics);
	HeldRat->SetActorLocationAndRotation(FVector(-400.f, -900.f, 95.f), FRotator::ZeroRotator, false, nullptr, ETeleportType::TeleportPhysics);
	Match.PlaceTargetTailAtDistance(80.f);
	if (!TestTrue(TEXT("Re-grab before Held elimination"), GrabberTail->TryGrab()))
	{
		return false;
	}
	TestFalse(TEXT("Grabber orientation suspended again"), GrabberMove->bOrientRotationToMovement);
	Match.Mode->EliminatePlayerForRound(Match.Controllers[1]);
	TestFalse(TEXT("Held elimination breaks grab"), GrabberTail->IsHoldingTail());
	TestTrue(TEXT("Held elimination restores Grabber bOrientRotationToMovement"), GrabberMove->bOrientRotationToMovement);
	TestTrue(TEXT("Held elimination restores Held bOrientRotationToMovement"), HeldMove->bOrientRotationToMovement);

	// Verify orientation restoration when Grabber is eliminated while holding P2.
	ARatRaceCharacter* Rat2 = Match.Rat(2);
	GrabberRat->SetActorLocationAndRotation(FVector(-600.f, -900.f, 95.f), FRotator::ZeroRotator, false, nullptr, ETeleportType::TeleportPhysics);
	Rat2->SetActorLocationAndRotation(FVector(-400.f, -900.f, 95.f), FRotator::ZeroRotator, false, nullptr, ETeleportType::TeleportPhysics);
	const FVector DesiredTailLoc = GrabberTail->GetGrabPointLocation() + FVector::ForwardVector * 80.f;
	Rat2->SetActorLocation(Rat2->GetActorLocation() + DesiredTailLoc - Rat2->GetTail()->GetComponentLocation(), false, nullptr, ETeleportType::TeleportPhysics);
	if (!TestTrue(TEXT("Grab P2 before Grabber elimination"), GrabberTail->TryGrab()))
	{
		return false;
	}
	TestFalse(TEXT("Grabber orientation suspended while holding P2"), GrabberMove->bOrientRotationToMovement);
	TestFalse(TEXT("P2 orientation suspended while held"), Rat2->GetCharacterMovement()->bOrientRotationToMovement);
	Match.Mode->EliminatePlayerForRound(Match.Controllers[0]);
	TestFalse(TEXT("Grabber elimination breaks grab"), GrabberTail->IsHoldingTail());
	TestTrue(TEXT("Grabber elimination restores Grabber bOrientRotationToMovement"), GrabberMove->bOrientRotationToMovement);
	TestTrue(TEXT("Grabber elimination restores P2 bOrientRotationToMovement"), Rat2->GetCharacterMovement()->bOrientRotationToMovement);

	// Verify orientation restoration on round end & rematch.
	Match.Mode->FinishCurrentRound();
	if (!Match.AdvanceTo(*this, ERatRaceMatchPhase::Countdown) ||
		!Match.AdvanceTo(*this, ERatRaceMatchPhase::Playing))
	{
		return false;
	}
	if (ARatRaceCatPawsHazard* Round2Hazard = Match.Mode->GetActiveCatPawsHazard())
	{
		Round2Hazard->StopHazards();
	}
	GrabberRat->SetActorLocationAndRotation(FVector(-600.f, -900.f, 95.f), FRotator::ZeroRotator, false, nullptr, ETeleportType::TeleportPhysics);
	HeldRat->SetActorLocationAndRotation(FVector(-400.f, -900.f, 95.f), FRotator::ZeroRotator, false, nullptr, ETeleportType::TeleportPhysics);
	Match.PlaceTargetTailAtDistance(80.f);
	if (!TestTrue(TEXT("Grab in Round 2 before round end"), GrabberTail->TryGrab()))
	{
		return false;
	}
	Match.Mode->FinishCurrentRound();
	TestFalse(TEXT("Round end breaks grab"), GrabberTail->IsHoldingTail());
	TestTrue(TEXT("Round end restores Grabber bOrientRotationToMovement"), GrabberMove->bOrientRotationToMovement);
	TestTrue(TEXT("Round end restores Held bOrientRotationToMovement"), HeldMove->bOrientRotationToMovement);

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRatRaceCharacterAssetTest, "RatRace.Art.CharacterAssets", GameplayTestFlags)

bool FRatRaceCharacterAssetTest::RunTest(const FString& Parameters)
{
	const USkeletalMesh* Normal = LoadObject<USkeletalMesh>(nullptr,
		TEXT("/Game/RatRaceArt/Characters/Rat/Meshes/SK_Rat.SK_Rat"));
	const USkeletalMesh* Plague = LoadObject<USkeletalMesh>(nullptr,
		TEXT("/Game/RatRaceArt/Characters/Plague/Meshes/SK_Rat_Plague.SK_Rat_Plague"));
	const USkeletalMesh* Scarf = LoadObject<USkeletalMesh>(nullptr,
		TEXT("/Game/RatRaceArt/Characters/Rat/Meshes/SK_Scarf.SK_Scarf"));
	if (!TestNotNull(TEXT("Normal mesh"), Normal) || !TestNotNull(TEXT("Plague mesh"), Plague)
		|| !TestNotNull(TEXT("Scarf mesh"), Scarf))
	{
		return false;
	}
	const USkeleton* Skeleton = Normal->GetSkeleton();
	TestNotNull(TEXT("Shared skeleton"), Skeleton);
	const FName Morphs[] = {
		TEXT("Blink25_L"), TEXT("Blink50_L"), TEXT("Blink75_L"), TEXT("Blink_L"), TEXT("Upper_L"), TEXT("Lower_L"),
		TEXT("Blink25_R"), TEXT("Blink50_R"), TEXT("Blink75_R"), TEXT("Blink_R"), TEXT("Upper_R"), TEXT("Lower_R")
	};
	for (const USkeletalMesh* Mesh : { Normal, Plague, Scarf })
	{
		const FReferenceSkeleton& Ref = Mesh->GetRefSkeleton();
		TestTrue(TEXT("Shared skeleton identity"), Mesh->GetSkeleton() == Skeleton);
		TestEqual(TEXT("Bone count"), Ref.GetRawBoneNum(), 39);
		TestEqual(TEXT("Root bone"), Ref.GetBoneName(0), FName(TEXT("root")));
		TArray<FTransform> Pose;
		FAnimationRuntime::FillUpComponentSpaceTransforms(Ref, Ref.GetRefBonePose(), Pose);
		const int32 TailBase = Ref.FindBoneIndex(TEXT("Tail00"));
		const int32 TailEnd = Ref.FindBoneIndex(TEXT("Tail06"));
		TestTrue(TEXT("Reference tail extends backward along -Y"), Pose.IsValidIndex(TailBase) && Pose.IsValidIndex(TailEnd)
			&& Pose[TailEnd].GetTranslation().Y < Pose[TailBase].GetTranslation().Y - 90.f);
		const FBoxSphereBounds Bounds = Mesh->GetImportedBounds();
		AddInfo(FString::Printf(TEXT("%s bounds: origin %s, size %s"), *Mesh->GetName(),
			*Bounds.Origin.ToString(), *(2.0 * Bounds.BoxExtent).ToString()));
		for (const FSkeletalMaterial& Slot : Mesh->GetMaterials())
		{
			TestNotNull(FString::Printf(TEXT("%s material %s"), *Mesh->GetName(), *Slot.MaterialSlotName.ToString()),
				Slot.MaterialInterface.Get());
		}
	}
	for (FName Morph : Morphs)
	{
		TestNotNull(Morph.ToString(), Normal->FindMorphTarget(Morph));
		TestNotNull(FString::Printf(TEXT("Plague %s"), *Morph.ToString()), Plague->FindMorphTarget(Morph));
	}

	const struct { const TCHAR* Name; int32 Keys; bool bHasMorphs; } Clips[] = {
		{ TEXT("Balance"), 49, false }, { TEXT("Carry"), 49, false }, { TEXT("Fall"), 31, false },
		{ TEXT("Grab"), 21, false }, { TEXT("Idle"), 91, true }, { TEXT("Jump"), 23, false },
		{ TEXT("Land"), 19, true }, { TEXT("PickUp"), 23, false }, { TEXT("Punch"), 19, false },
		{ TEXT("Run"), 21, false }, { TEXT("Slide"), 37, false }, { TEXT("Stunned"), 49, true },
		{ TEXT("Throw"), 25, false }, { TEXT("Tug"), 33, false }, { TEXT("Victory"), 41, true },
		{ TEXT("Walk"), 31, false }
	};
	for (const auto& Clip : Clips)
	{
		const FString Path = FString::Printf(TEXT("/Game/RatRaceArt/Characters/Rat/Animations/A_Rat_%s.A_Rat_%s"),
			Clip.Name, Clip.Name);
		const UAnimSequence* Sequence = LoadObject<UAnimSequence>(nullptr, *Path);
		if (!TestNotNull(Clip.Name, Sequence))
		{
			continue;
		}
		TestTrue(TEXT("Animation uses shared skeleton"), Sequence->GetSkeleton() == Skeleton);
		TestFalse(TEXT("Animation cannot drive root motion"), Sequence->HasRootMotion());
		const IAnimationDataModel* Data = Sequence->GetDataModel();
		TestTrue(TEXT("Source sample rate is 30 FPS"), Data->GetFrameRate() == FFrameRate(30, 1));
		TestEqual(TEXT("Source number of sampled keys"), Data->GetNumberOfKeys(), Clip.Keys);
		if (Clip.bHasMorphs)
		{
			for (FName Morph : Morphs)
			{
				const FFloatCurve* Curve = Data->GetFloatCurves().FindByPredicate(
					[Morph](const FFloatCurve& Candidate) { return Candidate.GetName() == Morph; });
				TestNotNull(FString::Printf(TEXT("%s has %s curve"), Clip.Name, *Morph.ToString()), Curve);
			}
			const bool bBlink = Data->GetFloatCurves().ContainsByPredicate([](const FFloatCurve& Curve)
			{
				return Curve.GetName().ToString().StartsWith(TEXT("Blink"))
					&& Curve.FloatCurve.GetConstRefOfKeys().ContainsByPredicate(
						[](const FRichCurveKey& Key) { return Key.Value > 0.1f; });
			});
			TestTrue(TEXT("Eyelid curves contain animated weights"), bBlink);
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRatRaceCharacterVisualStateTest, "RatRace.Art.CharacterVisualState", GameplayTestFlags)

bool FRatRaceCharacterVisualStateTest::RunTest(const FString& Parameters)
{
	FRatRaceTestMatch Match;
	if (!Match.Start(*this) || !Match.AdvanceTo(*this, ERatRaceMatchPhase::Playing))
	{
		return false;
	}
	TSet<UMaterialInstanceDynamic*> Materials;
	for (int32 Index = 0; Index < Match.Controllers.Num(); ++Index)
	{
		const ARatRaceCharacter* Rat = Match.Rat(Index);
		const USkeletalMeshComponent* Scarf = Cast<USkeletalMeshComponent>(Rat->GetMesh()->GetChildComponent(0));
		if (!TestNotNull(TEXT("Scarf component"), Scarf))
		{
			return false;
		}
		TestTrue(TEXT("Scarf follows the body pose"), Scarf->LeaderPoseComponent.Get() == Rat->GetMesh());
		UMaterialInstanceDynamic* Material = Cast<UMaterialInstanceDynamic>(Scarf->GetMaterialByName(TEXT("Scarf | Cloth")));
		if (!TestNotNull(TEXT("Per-player cloth material"), Material))
		{
			return false;
		}
		TestEqual(TEXT("Scarf matches the lobby and HUD palette"), Material->K2_GetVectorParameterValue(TEXT("Color")),
			UCoopGameInstance::GetDefaultPlayerColor(Index));
		Materials.Add(Material);
	}
	TestEqual(TEXT("Every player owns a distinct cloth material"), Materials.Num(), 4);

	ARatRaceCharacter* Rat = Match.Rat(0);
	USkeletalMeshComponent* Body = Rat->GetMesh();
	USkeletalMesh* Normal = Body->GetSkeletalMeshAsset();
	TestEqual(TEXT("Default visual"), GetFNameSafe(Normal), FName(TEXT("SK_Rat")));
	const FVector Facing = Body->GetComponentTransform().TransformVectorNoScale(FVector::RightVector);
	TestTrue(TEXT("Imported +Y faces actor forward"), Facing.Equals(Rat->GetActorForwardVector(), 0.001f));
	USkeletalMeshComponent* FirstScarf = CastChecked<USkeletalMeshComponent>(Body->GetChildComponent(0));
	const USkeletalMeshComponent* SecondScarf = CastChecked<USkeletalMeshComponent>(Match.Rat(1)->GetMesh()->GetChildComponent(0));
	UMaterialInstanceDynamic* SecondColor = CastChecked<UMaterialInstanceDynamic>(SecondScarf->GetMaterialByName(TEXT("Scarf | Cloth")));
	Rat->SetPlayerColor(FLinearColor(1, 0, 1));
	TestEqual(TEXT("Other scarf keeps its color when P1 changes"), SecondColor->K2_GetVectorParameterValue(TEXT("Color")),
		UCoopGameInstance::GetDefaultPlayerColor(1));
	Rat->SetPlayerColor(UCoopGameInstance::GetDefaultPlayerColor(0));
	UMaterialInterface* FirstColor = FirstScarf->GetMaterialByName(TEXT("Scarf | Cloth"));
	Rat->SetSpeedMultiplier(1.2f);
	Body->SetPosition(0.2f, false);
	const FTransform Transform = Rat->GetActorTransform();
	const FName Clip = GetPlayingClip(Rat);
	for (int32 Transfer = 0; Transfer < 3; ++Transfer)
	{
		Rat->SetPlagueInfected(true);
		TestEqual(TEXT("Infection shows the spore mesh"), GetFNameSafe(Body->GetSkeletalMeshAsset()), FName(TEXT("SK_Rat_Plague")));
		TestEqual(TEXT("Infection preserves playback"), GetPlayingClip(Rat), Clip);
		TestTrue(TEXT("Infection preserves playback time"), FMath::IsNearlyEqual(Body->GetPosition(), 0.2f));
		TestTrue(TEXT("Infection preserves world transform"), Rat->GetActorTransform().Equals(Transform));
		TestTrue(TEXT("Infection preserves the controller"), Rat->GetController() == Match.Controllers[0]);
		TestTrue(TEXT("Infection preserves the cloth material"), FirstScarf->GetMaterialByName(TEXT("Scarf | Cloth")) == FirstColor);
		TestEqual(TEXT("Infection preserves the speed buff"), Rat->GetSpeedMultiplier(), 1.2f);
		Rat->SetPlagueInfected(false);
		TestTrue(TEXT("Transfer restores the normal mesh"), Body->GetSkeletalMeshAsset() == Normal);
	}
	Rat->SetPlagueStunned(true);
	Match.World.TickTestWorld(0.016f);
	TestEqual(TEXT("Actual stun plays Stunned"), GetPlayingClip(Rat), FName(TEXT("A_Rat_Stunned")));
	Rat->ClearPlagueVisualAndMovementState();
	Rat->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
	Rat->GetCharacterMovement()->Velocity = FVector(160, 0, 0);
	Rat->Tick(0.016f);
	TestEqual(TEXT("Low ground speed plays Walk"), GetPlayingClip(Rat), FName(TEXT("A_Rat_Walk")));
	Rat->GetCharacterMovement()->Velocity = FVector(560, 0, 0);
	Rat->Tick(0.016f);
	TestEqual(TEXT("High ground speed plays Run"), GetPlayingClip(Rat), FName(TEXT("A_Rat_Run")));
	Rat->OnJumped_Implementation();
	TestEqual(TEXT("Jump start plays Jump"), GetPlayingClip(Rat), FName(TEXT("A_Rat_Jump")));
	Rat->GetCharacterMovement()->SetMovementMode(MOVE_Falling);
	Rat->GetCharacterMovement()->Velocity.Z = -300.f;
	Rat->Tick(0.016f);
	TestEqual(TEXT("Descent plays Fall"), GetPlayingClip(Rat), FName(TEXT("A_Rat_Fall")));
	Rat->Landed(FHitResult());
	TestEqual(TEXT("Landing plays Land"), GetPlayingClip(Rat), FName(TEXT("A_Rat_Land")));

	Match.Mode->FinishCurrentRound();
	Match.World.TickTestWorld(0.016f);
	TestEqual(TEXT("Round survivors play Victory"), GetPlayingClip(Rat), FName(TEXT("A_Rat_Victory")));
	TestTrue(TEXT("Pause opens"), Match.Mode->OpenPauseMenu());
	const float PausedPosition = Body->GetPosition();
	Match.World.TickTestWorld(0.1f);
	TestEqual(TEXT("Pause freezes the animation"), Body->GetPosition(), PausedPosition);
	TestTrue(TEXT("Resume resumes the match"), Match.Mode->ResumeMatch());
	if (!Match.AdvanceTo(*this, ERatRaceMatchPhase::Countdown))
	{
		return false;
	}
	Match.World.TickTestWorld(0.016f);
	TestEqual(TEXT("Round reset clears the previous animation"), GetPlayingClip(Rat), FName(TEXT("A_Rat_Idle")));
	return true;
}

#endif
