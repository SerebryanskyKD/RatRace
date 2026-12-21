#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/WorldSettings.h"
#include "../RatRaceArenaBuilder.h"
#include "../RatRaceCatPawsHazard.h"
#include "../RatRaceCharacter.h"
#include "../RatRaceGameMode.h"
#include "Tests/AutomationCommon.h"
#include "TimerManager.h"

namespace
{
	constexpr EAutomationTestFlags CatPawsTestFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter;

	struct FRatRaceCatPawsTestMatch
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
			for (TActorIterator<ARatRaceArenaBuilder> It(PlayWorld); It; ++It)
			{
				Arena = *It;
				break;
			}

			return Test.TestNotNull(TEXT("Arena builder exists"), Arena)
				&& Test.TestEqual(TEXT("Default match starts with four players"), Mode->GetAlivePlayerCount(), 4);
		}

		bool AdvanceTo(FAutomationTestBase& Test, ERatRaceMatchPhase Phase)
		{
			for (int32 Frame = 0; Frame < 100 && Mode->GetMatchPhase() != Phase; ++Frame)
			{
				World.TickTestWorld(0.1f);
			}
			return Test.TestEqual(TEXT("Expected match phase reached"), Mode->GetMatchPhase(), Phase);
		}

		void AdvanceWorld(float Seconds, float Step = 0.05f)
		{
			float Remaining = Seconds;
			while (Remaining > KINDA_SMALL_NUMBER)
			{
				const float Delta = FMath::Min(Step, Remaining);
				World.TickTestWorld(Delta);
				Remaining -= Delta;
			}
		}

		void AdvanceTimers(float Seconds)
		{
			// UWorld::Tick clamps a single frame to AWorldSettings::MaxUndilatedFrameTime (0.4 s by default),
			// so long intervals must be advanced as a sequence of short world frames.
			if (Seconds > 0.f)
			{
				AdvanceWorld(Seconds);
			}
		}

		ARatRaceCharacter* Rat(int32 PlayerIndex) const
		{
			return CastChecked<ARatRaceCharacter>(Controllers[PlayerIndex]->GetPawn());
		}

		TArray<FVector> FindSafePointsOutsideZone(const FVector& StrikeCenter, const FVector& StrikeExtent) const
		{
			const FVector ArenaCenter = Arena->GetActorLocation();
			const FVector FloorSize = Arena->GetFloorSize();
			const double HalfX = FMath::Abs(FloorSize.X) * 0.5;
			const double HalfY = FMath::Abs(FloorSize.Y) * 0.5;
			const double InsetX = FMath::Max(100.0, HalfX - 150.0);
			const double InsetY = FMath::Max(100.0, HalfY - 150.0);
			const double SafeZ = FMath::Max(static_cast<double>(Arena->GetMaxSurfaceHeight()), ArenaCenter.Z) + 110.0;
			const FVector Candidates[] = {
				FVector(ArenaCenter.X - InsetX, ArenaCenter.Y - InsetY, SafeZ),
				FVector(ArenaCenter.X - InsetX, ArenaCenter.Y + InsetY, SafeZ),
				FVector(ArenaCenter.X + InsetX, ArenaCenter.Y - InsetY, SafeZ),
				FVector(ArenaCenter.X + InsetX, ArenaCenter.Y + InsetY, SafeZ),
				FVector(ArenaCenter.X - InsetX, ArenaCenter.Y, SafeZ),
				FVector(ArenaCenter.X + InsetX, ArenaCenter.Y, SafeZ),
				FVector(ArenaCenter.X, ArenaCenter.Y - InsetY, SafeZ),
				FVector(ArenaCenter.X, ArenaCenter.Y + InsetY, SafeZ),
			};

			constexpr float Margin = 120.f;
			TArray<FVector> SafePoints;
			for (const FVector& Candidate : Candidates)
			{
				const bool bOutsideX = FMath::Abs(Candidate.X - StrikeCenter.X) > StrikeExtent.X + Margin;
				const bool bOutsideY = FMath::Abs(Candidate.Y - StrikeCenter.Y) > StrikeExtent.Y + Margin;
				if (bOutsideX || bOutsideY)
				{
					SafePoints.Add(Candidate);
				}
			}

			if (SafePoints.IsEmpty())
			{
				SafePoints.Add(FVector(ArenaCenter.X + HalfX + 500.f, ArenaCenter.Y, SafeZ));
			}
			return SafePoints;
		}

		FTestWorldWrapper World;
		ARatRaceGameMode* Mode = nullptr;
		ARatRaceArenaBuilder* Arena = nullptr;
		TArray<APlayerController*> Controllers;
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FRatRaceCatPawsTelegraphToStrikeSequenceTest,
	"RatRace.Task.Teab2b8c0ab4565c5.TelegraphToStrikeSequence",
	CatPawsTestFlags)

bool FRatRaceCatPawsTelegraphToStrikeSequenceTest::RunTest(const FString& Parameters)
{
	FRatRaceCatPawsTestMatch Match;
	if (!Match.Start(*this))
	{
		return false;
	}

	TestEqual(TEXT("Match starts in Countdown phase"), Match.Mode->GetMatchPhase(), ERatRaceMatchPhase::Countdown);
	TestNull(TEXT("No active Cat Paws hazard during Countdown"), Match.Mode->GetActiveCatPawsHazard());

	int32 CountdownHazardCount = 0;
	for (TActorIterator<ARatRaceCatPawsHazard> It(Match.World.GetTestWorld()); It; ++It)
	{
		++CountdownHazardCount;
	}
	TestEqual(TEXT("No Cat Paws hazard actor exists in world during Countdown"), CountdownHazardCount, 0);

	if (!Match.AdvanceTo(*this, ERatRaceMatchPhase::Playing))
	{
		return false;
	}

	ARatRaceCatPawsHazard* Hazard = Match.Mode->GetActiveCatPawsHazard();
	if (!TestNotNull(TEXT("Cat Paws hazard is created on Playing"), Hazard))
	{
		return false;
	}

	TestTrue(TEXT("Hazard starts running on Playing"), Hazard->IsRunning());
	TestFalse(TEXT("Strike is inactive on Playing"), Hazard->IsStrikeActive());
	TestEqual(TEXT("AttackCount starts at 0"), Hazard->GetAttackCount(), 0);
	TestFalse(TEXT("WarningMesh is hidden initially"), Hazard->GetWarningMesh()->IsVisible());
	TestFalse(TEXT("ImpactMesh is hidden initially"), Hazard->GetImpactMesh()->IsVisible());
	TestEqual(TEXT("Hitbox collision is NoCollision initially"), Hazard->GetHitbox()->GetCollisionEnabled(), ECollisionEnabled::NoCollision);
	TestEqual(TEXT("FirstAttackDelay is 1.5s"), Hazard->GetFirstAttackDelay(), 1.5f, 0.001f);

	// Advance up to just before FirstAttackDelay (1.5 s) and verify no telegraph is shown yet.
	const float PreTelegraphStep = FMath::Max(0.1f, Hazard->GetAttackTimerRemaining() - 0.1f);
	Match.AdvanceWorld(PreTelegraphStep);
	TestFalse(TEXT("WarningMesh stays hidden before FirstAttackDelay"), Hazard->GetWarningMesh()->IsVisible());
	TestFalse(TEXT("ImpactMesh stays hidden before FirstAttackDelay"), Hazard->GetImpactMesh()->IsVisible());
	TestFalse(TEXT("Strike stays inactive before FirstAttackDelay"), Hazard->IsStrikeActive());
	TestEqual(TEXT("Hitbox stays NoCollision before FirstAttackDelay"), Hazard->GetHitbox()->GetCollisionEnabled(), ECollisionEnabled::NoCollision);

	// Advance past FirstAttackDelay to trigger BeginTelegraph.
	Match.AdvanceWorld(Hazard->GetAttackTimerRemaining() + 0.05f);
	TestTrue(TEXT("WarningMesh is visible during telegraph"), Hazard->GetWarningMesh()->IsVisible());
	TestFalse(TEXT("ImpactMesh is hidden during telegraph"), Hazard->GetImpactMesh()->IsVisible());
	TestEqual(TEXT("Hitbox is NoCollision during telegraph"), Hazard->GetHitbox()->GetCollisionEnabled(), ECollisionEnabled::NoCollision);
	TestFalse(TEXT("bStrikeActive is false during telegraph"), Hazard->IsStrikeActive());

	// Verify zone placement strictly inside arena bounds, flush with one of the 4 edges, at MaxSurfaceHeight + 5.
	const FVector ArenaCenter = Match.Arena->GetActorLocation();
	const FVector FloorSize = Match.Arena->GetFloorSize();
	const double HalfX = FMath::Abs(FloorSize.X) * 0.5;
	const double HalfY = FMath::Abs(FloorSize.Y) * 0.5;
	const FVector StrikeCenter = Hazard->GetPawCenter(0);
	const FVector StrikeExtent = Hazard->GetHitbox()->GetScaledBoxExtent();
	const double MinX = StrikeCenter.X - StrikeExtent.X;
	const double MaxX = StrikeCenter.X + StrikeExtent.X;
	const double MinY = StrikeCenter.Y - StrikeExtent.Y;
	const double MaxY = StrikeCenter.Y + StrikeExtent.Y;
	constexpr double BoundsTolerance = 1.0;

	TestTrue(TEXT("Strike MinX is inside arena bounds"), MinX >= ArenaCenter.X - HalfX - BoundsTolerance);
	TestTrue(TEXT("Strike MaxX is inside arena bounds"), MaxX <= ArenaCenter.X + HalfX + BoundsTolerance);
	TestTrue(TEXT("Strike MinY is inside arena bounds"), MinY >= ArenaCenter.Y - HalfY - BoundsTolerance);
	TestTrue(TEXT("Strike MaxY is inside arena bounds"), MaxY <= ArenaCenter.Y + HalfY + BoundsTolerance);

	const bool bTouchesNegX = FMath::IsNearlyEqual(MinX, ArenaCenter.X - HalfX, BoundsTolerance);
	const bool bTouchesPosX = FMath::IsNearlyEqual(MaxX, ArenaCenter.X + HalfX, BoundsTolerance);
	const bool bTouchesNegY = FMath::IsNearlyEqual(MinY, ArenaCenter.Y - HalfY, BoundsTolerance);
	const bool bTouchesPosY = FMath::IsNearlyEqual(MaxY, ArenaCenter.Y + HalfY, BoundsTolerance);
	TestTrue(TEXT("Strike zone is flush with one of the four arena edges"), bTouchesNegX || bTouchesPosX || bTouchesNegY || bTouchesPosY);

	const float ExpectedVisualZ = FMath::Max(
		Match.Arena->GetMaxSurfaceHeight() + 5.f,
		static_cast<float>(ArenaCenter.Z) + 5.f);
	TestEqual(TEXT("WarningMesh Z is MaxSurfaceHeight + 5"),
		static_cast<float>(Hazard->GetWarningMesh()->GetComponentLocation().Z),
		ExpectedVisualZ,
		0.1f);
	TestEqual(TEXT("ImpactMesh Z is MaxSurfaceHeight + 5"),
		static_cast<float>(Hazard->GetImpactMesh()->GetComponentLocation().Z),
		ExpectedVisualZ,
		0.1f);

	// Position P1 inside telegraph zone and P2/P3/P4 at distinct safe positions outside.
	const FVector InsideZonePos(StrikeCenter.X, StrikeCenter.Y, ExpectedVisualZ + 100.f);
	const TArray<FVector> SafeOutsidePoints = Match.FindSafePointsOutsideZone(StrikeCenter, StrikeExtent);
	Match.Rat(0)->SetActorLocation(InsideZonePos);
	Match.Rat(1)->SetActorLocation(SafeOutsidePoints[0]);
	Match.Rat(2)->SetActorLocation(SafeOutsidePoints[1 % SafeOutsidePoints.Num()]);
	Match.Rat(3)->SetActorLocation(SafeOutsidePoints[2 % SafeOutsidePoints.Num()]);

	Match.AdvanceWorld(0.2f);
	TestFalse(TEXT("Character inside telegraph zone is not eliminated"), Match.Mode->IsPlayerEliminated(Match.Controllers[0]));
	TestEqual(TEXT("All four players remain alive during telegraph"), Match.Mode->GetAlivePlayerCount(), 4);

	// Advance past TelegraphDuration (1.0 s) to activate strike.
	Match.AdvanceWorld(Hazard->GetAttackTimerRemaining() + 0.05f);
	TestFalse(TEXT("WarningMesh is hidden during active strike"), Hazard->GetWarningMesh()->IsVisible());
	TestTrue(TEXT("ImpactMesh is visible during active strike"), Hazard->GetImpactMesh()->IsVisible());
	TestEqual(TEXT("Hitbox is QueryOnly during active strike"), Hazard->GetHitbox()->GetCollisionEnabled(), ECollisionEnabled::QueryOnly);
	TestTrue(TEXT("bStrikeActive is true during active strike"), Hazard->IsStrikeActive());

	TestTrue(TEXT("Character already inside telegraph zone is eliminated immediately on strike"), Match.Mode->IsPlayerEliminated(Match.Controllers[0]));
	TestFalse(TEXT("Character outside strike zone stays alive (P2)"), Match.Mode->IsPlayerEliminated(Match.Controllers[1]));
	TestFalse(TEXT("Character outside strike zone stays alive (P3)"), Match.Mode->IsPlayerEliminated(Match.Controllers[2]));
	TestFalse(TEXT("Character outside strike zone stays alive (P4)"), Match.Mode->IsPlayerEliminated(Match.Controllers[3]));
	TestEqual(TEXT("Three players remain alive after initial strike overlap"), Match.Mode->GetAlivePlayerCount(), 3);

	// Move P2 into the active Hitbox during ActiveDuration (0.65 s).
	Match.Rat(1)->SetActorLocation(InsideZonePos);
	Match.AdvanceWorld(0.05f);
	TestTrue(TEXT("Character entering Hitbox during ActiveDuration is eliminated"), Match.Mode->IsPlayerEliminated(Match.Controllers[1]));
	TestEqual(TEXT("Two players remain alive"), Match.Mode->GetAlivePlayerCount(), 2);
	TestEqual(TEXT("Round continues with two survivors"), Match.Mode->GetMatchPhase(), ERatRaceMatchPhase::Playing);

	// Advance past ActiveDuration to end the strike.
	Match.AdvanceWorld(Hazard->GetAttackTimerRemaining() + 0.05f);
	TestFalse(TEXT("bStrikeActive resets to false after ActiveDuration"), Hazard->IsStrikeActive());
	TestFalse(TEXT("ImpactMesh is hidden after ActiveDuration"), Hazard->GetImpactMesh()->IsVisible());
	TestFalse(TEXT("WarningMesh remains hidden after ActiveDuration"), Hazard->GetWarningMesh()->IsVisible());
	TestEqual(TEXT("Hitbox returns to NoCollision after ActiveDuration"), Hazard->GetHitbox()->GetCollisionEnabled(), ECollisionEnabled::NoCollision);
	TestEqual(TEXT("AttackCount increments to 1"), Hazard->GetAttackCount(), 1);

	// Move P3 through the former strike zone and verify no elimination occurs.
	Match.Rat(2)->SetActorLocation(InsideZonePos);
	Match.AdvanceWorld(0.05f);
	TestFalse(TEXT("Passing through former strike zone does not eliminate player"), Match.Mode->IsPlayerEliminated(Match.Controllers[2]));
	TestEqual(TEXT("Two players still remain alive"), Match.Mode->GetAlivePlayerCount(), 2);

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FRatRaceCatPawsCadenceAndCleanupTest,
	"RatRace.Task.Teab2b8c0ab4565c5.CadenceAccelerationAndCleanup",
	CatPawsTestFlags)

bool FRatRaceCatPawsCadenceAndCleanupTest::RunTest(const FString& Parameters)
{
	FRatRaceCatPawsTestMatch Match;
	if (!Match.Start(*this) || !Match.AdvanceTo(*this, ERatRaceMatchPhase::Playing))
	{
		return false;
	}

	ARatRaceCatPawsHazard* Hazard = Match.Mode->GetActiveCatPawsHazard();
	if (!TestNotNull(TEXT("Cat Paws hazard is active in Playing"), Hazard))
	{
		return false;
	}

	// Verify the 4-stage wave progression profile (paw count increases 1 -> 2 -> 2 -> 3,
	// wave interval compresses 2.5s -> 2.0s -> 1.5s -> 1.0s) and cleanup invariants.
	const float InitialInterval = Hazard->GetInitialAttackInterval();
	const float MinInterval = Hazard->GetMinimumAttackInterval();
	TestEqual(TEXT("Initial wave interval is 2.5s"), InitialInterval, 2.5f, 0.001f);
	TestEqual(TEXT("Minimum wave interval is 1.0s"), MinInterval, 1.f, 0.001f);

	struct FExpectedStage
	{
		float ElapsedSeconds;
		int32 ExpectedPaws;
		float ExpectedInterval;
	};
	const FExpectedStage Stages[] = {
		{ 2.f,  1, 2.5f },
		{ 18.f, 2, 2.0f },
		{ 34.f, 2, 1.5f },
		{ 50.f, 3, 1.0f },
	};

	// Keep all 4 rats suspended cleanly above the hitbox volume (Z > 850) while verifying wave progression.
	for (int32 PlayerIndex = 0; PlayerIndex < Match.Controllers.Num(); ++PlayerIndex)
	{
		Match.Rat(PlayerIndex)->GetCharacterMovement()->DisableMovement();
		Match.Rat(PlayerIndex)->SetActorLocation(
			FVector(-600.f + PlayerIndex * 400.f, 0.f, 950.f),
			false,
			nullptr,
			ETeleportType::TeleportPhysics);
	}

	int32 PreviousWavePaws = 0;
	float PreviousWaveInterval = 10.f;
	for (const FExpectedStage& Expected : Stages)
	{
		Hazard->SetRoundElapsedTimeForTesting(Expected.ElapsedSeconds);
		const int32 StagePaws = Hazard->GetCurrentWavePawCount();
		const float StageInterval = Hazard->GetCurrentWaveInterval();
		TestEqual(
			FString::Printf(TEXT("Configured paws/wave at %.0fs"), Expected.ElapsedSeconds),
			StagePaws,
			Expected.ExpectedPaws);
		TestEqual(
			FString::Printf(TEXT("Configured wave interval at %.0fs"), Expected.ElapsedSeconds),
			StageInterval,
			Expected.ExpectedInterval,
			0.001f);
		TestTrue(TEXT("Wave paw count does not decrease across round"), StagePaws >= PreviousWavePaws);
		TestTrue(TEXT("Wave interval strictly decreases across stages"), StageInterval < PreviousWaveInterval);
		PreviousWavePaws = StagePaws;
		PreviousWaveInterval = StageInterval;

		// Wait for the next wave to spawn at this stage and verify spawned paw count & interval.
		const int32 WaveCountBefore = Hazard->GetWaveCount();
		Match.AdvanceTimers(Hazard->GetWaveTimerRemaining() + 0.02f);
		TestEqual(TEXT("WaveCount advanced by 1"), Hazard->GetWaveCount(), WaveCountBefore + 1);
		TestEqual(
			FString::Printf(TEXT("Wave at %.0fs spawned %d paw(s)"), Expected.ElapsedSeconds, Expected.ExpectedPaws),
			Hazard->GetLastWaveSpawnedCount(),
			Expected.ExpectedPaws);
		TestEqual(
			FString::Printf(TEXT("Next wave timer at %.0fs matches stage interval"), Expected.ElapsedSeconds),
			Hazard->GetWaveTimerRemaining(),
			Expected.ExpectedInterval,
			0.08f);
		TestTrue(
			TEXT("Arena preserves minimum safe area after wave spawn"),
			Hazard->ComputeCurrentSafeAreaFraction() >= Hazard->GetMinSafeAreaFraction() - 0.01f);
	}

	// Reset back to stage 0 and wait for a clean lone telegraph on Slot 0 to test Criterion 6.
	Hazard->SetRoundElapsedTimeForTesting(0.f);
	Match.AdvanceTimers(Hazard->GetTelegraphDuration() + Hazard->GetActiveDuration() + 0.1f);
	if (Hazard->GetTelegraphingPawCount() == 0)
	{
		Match.AdvanceTimers(Hazard->GetWaveTimerRemaining() + 0.02f);
	}

	int32 LethalSlot = INDEX_NONE;
	for (int32 SlotIdx = 0; SlotIdx < Hazard->GetPawSlotCount(); ++SlotIdx)
	{
		if (Hazard->IsPawSlotTelegraphing(SlotIdx))
		{
			LethalSlot = SlotIdx;
			break;
		}
	}
	if (!TestTrue(TEXT("Telegraph is active before lethal strike test"), LethalSlot != INDEX_NONE))
	{
		return false;
	}

	// Eliminate P1 and P2 so only P3 and P4 remain alive (round still Playing).
	Match.Mode->EliminatePlayerForRound(Match.Controllers[0]);
	Match.Mode->EliminatePlayerForRound(Match.Controllers[1]);
	TestEqual(TEXT("Two players alive before lethal strike"), Match.Mode->GetAlivePlayerCount(), 2);
	TestEqual(TEXT("Round still Playing before lethal strike"), Match.Mode->GetMatchPhase(), ERatRaceMatchPhase::Playing);

	// Place P3 inside the telegraph zone and P4 safely outside (restore walking movement).
	Match.Rat(2)->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
	Match.Rat(3)->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
	const FVector LethalCenter = Hazard->GetPawCenter(LethalSlot);
	const TArray<FVector> LethalSafePoints = Match.FindSafePointsOutsideZone(
		LethalCenter,
		Hazard->GetPawHitbox(LethalSlot)->GetScaledBoxExtent());
	Match.Rat(2)->SetActorLocation(FVector(LethalCenter.X, LethalCenter.Y, 350.f));
	Match.Rat(3)->SetActorLocation(LethalSafePoints[0]);

	// Trigger ActivatePawStrike() -> synchronous HandleHitboxOverlap -> FinishCurrentRound() -> StopCatPawsHazards().
	Match.AdvanceTimers(Hazard->GetTelegraphDuration() + 0.05f);

	TestEqual(TEXT("Lethal strike synchronously ends the round"), Match.Mode->GetMatchPhase(), ERatRaceMatchPhase::RoundResults);
	TestEqual(TEXT("One survivor remains after lethal strike"), Match.Mode->GetAlivePlayerCount(), 1);
	TestNull(TEXT("No active Cat Paws hazard remains after round finishes"), Match.Mode->GetActiveCatPawsHazard());
	TestFalse(TEXT("Stopped hazard bRunning is false"), Hazard->IsRunning());
	TestFalse(TEXT("Stopped hazard IsStrikeActive is false"), Hazard->IsStrikeActive());
	TestEqual(TEXT("Stopped hazard has zero active paws"), Hazard->GetActivePawCount(), 0);
	TestFalse(TEXT("Stopped hazard WarningMesh is hidden"), Hazard->GetWarningMesh()->IsVisible());
	TestFalse(TEXT("Stopped hazard ImpactMesh is hidden"), Hazard->GetImpactMesh()->IsVisible());
	TestEqual(TEXT("Stopped hazard Hitbox is NoCollision"), Hazard->GetHitbox()->GetCollisionEnabled(), ECollisionEnabled::NoCollision);
	TestFalse(TEXT("ActivatePawStrike does not re-arm timers after synchronous StopHazards"), Hazard->IsAttackTimerActive());

	// Criterion 7: edge case StartHazards() with floor smaller than MinStrikeWidth,
	// and repeated StartHazards() resetting visuals, collision, and AttackCount.
	FActorSpawnParameters SpawnParams;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	ARatRaceCatPawsHazard* EdgeCaseHazard = Match.World.GetTestWorld()->SpawnActor<ARatRaceCatPawsHazard>(
		ARatRaceCatPawsHazard::StaticClass(),
		FTransform::Identity,
		SpawnParams);
	if (!TestNotNull(TEXT("Spawned standalone hazard for StartHazards edge cases"), EdgeCaseHazard))
	{
		return false;
	}

	AddExpectedError(
		TEXT("Cat Paws: arena floor is too small for the configured strike width."),
		EAutomationExpectedErrorFlags::Contains,
		1);
	const FVector TooSmallFloor(EdgeCaseHazard->GetMinStrikeWidth() - 10.f, 3000.f, 100.f);
	TestFalse(TEXT("StartHazards returns false when floor is smaller than MinStrikeWidth"),
		EdgeCaseHazard->StartHazards(FVector::ZeroVector, TooSmallFloor, 250.f));
	TestFalse(TEXT("Rejected hazard remains inactive (bRunning=false)"), EdgeCaseHazard->IsRunning());
	TestFalse(TEXT("Rejected hazard remains inactive (bStrikeActive=false)"), EdgeCaseHazard->IsStrikeActive());
	TestFalse(TEXT("Rejected hazard does not arm timer"), EdgeCaseHazard->IsAttackTimerActive());
	TestFalse(TEXT("Rejected hazard hides WarningMesh"), EdgeCaseHazard->GetWarningMesh()->IsVisible());
	TestFalse(TEXT("Rejected hazard hides ImpactMesh"), EdgeCaseHazard->GetImpactMesh()->IsVisible());
	TestEqual(TEXT("Rejected hazard keeps Hitbox NoCollision"), EdgeCaseHazard->GetHitbox()->GetCollisionEnabled(), ECollisionEnabled::NoCollision);

	// Start with valid floor away from active pawns, complete one strike, enter active strike on the second, then call StartHazards() again.
	const FVector EdgeCaseArenaCenter(10000.f, 0.f, 0.f);
	const FVector ValidFloor(2000.f, 3000.f, 100.f);
	if (!TestTrue(TEXT("StartHazards succeeds with valid floor"),
		EdgeCaseHazard->StartHazards(EdgeCaseArenaCenter, ValidFloor, 250.f)))
	{
		return false;
	}

	// StartHazards ran between test frames. The first tick activates its pending timer
	// without consuming FirstAttackDelay, so tick once before measuring the delay.
	Match.World.TickTestWorld(0.01f);

	// Strike 1: FirstAttackDelay -> BeginTelegraph -> ActivateStrike -> EndStrike (AttackCount == 1).
	Match.AdvanceTimers(EdgeCaseHazard->GetAttackTimerRemaining() + 0.01f);
	Match.AdvanceTimers(EdgeCaseHazard->GetAttackTimerRemaining() + 0.01f);
	Match.AdvanceTimers(EdgeCaseHazard->GetAttackTimerRemaining() + 0.01f);
	TestEqual(TEXT("EdgeCaseHazard AttackCount is 1 after first strike"), EdgeCaseHazard->GetAttackCount(), 1);

	// Strike 2: Wave interval -> BeginTelegraph -> ActivateStrike (ImpactMesh visible, Hitbox QueryOnly, IsStrikeActive=true).
	Match.AdvanceTimers(EdgeCaseHazard->GetWaveTimerRemaining() + 0.01f);
	Match.AdvanceTimers(EdgeCaseHazard->GetTelegraphDuration() + 0.01f);
	TestTrue(TEXT("EdgeCaseHazard is mid-strike before restart"), EdgeCaseHazard->IsStrikeActive());
	TestTrue(TEXT("EdgeCaseHazard ImpactMesh is visible before restart"), EdgeCaseHazard->GetImpactMesh()->IsVisible());
	TestEqual(TEXT("EdgeCaseHazard Hitbox is QueryOnly before restart"), EdgeCaseHazard->GetHitbox()->GetCollisionEnabled(), ECollisionEnabled::QueryOnly);

	// Repeated StartHazards() must reset visuals, collision, strike state, wave count, and AttackCount.
	TestTrue(TEXT("Repeated StartHazards succeeds"),
		EdgeCaseHazard->StartHazards(EdgeCaseArenaCenter, ValidFloor, 250.f));
	TestTrue(TEXT("Restarted hazard is running"), EdgeCaseHazard->IsRunning());
	TestFalse(TEXT("Restarted hazard resets IsStrikeActive"), EdgeCaseHazard->IsStrikeActive());
	TestEqual(TEXT("Restarted hazard resets AttackCount to 0"), EdgeCaseHazard->GetAttackCount(), 0);
	TestEqual(TEXT("Restarted hazard resets WaveCount to 0"), EdgeCaseHazard->GetWaveCount(), 0);
	TestEqual(TEXT("Restarted hazard resets active paws to 0"), EdgeCaseHazard->GetActivePawCount(), 0);
	TestFalse(TEXT("Restarted hazard hides WarningMesh"), EdgeCaseHazard->GetWarningMesh()->IsVisible());
	TestFalse(TEXT("Restarted hazard hides ImpactMesh"), EdgeCaseHazard->GetImpactMesh()->IsVisible());
	TestEqual(TEXT("Restarted hazard resets Hitbox to NoCollision"), EdgeCaseHazard->GetHitbox()->GetCollisionEnabled(), ECollisionEnabled::NoCollision);
	TestTrue(TEXT("Restarted hazard schedules attack timer"), EdgeCaseHazard->IsAttackTimerActive());
	TestEqual(TEXT("Restarted hazard schedules FirstAttackDelay"),
		EdgeCaseHazard->GetAttackTimerRemaining(),
		EdgeCaseHazard->GetFirstAttackDelay(),
		0.02f);

	EdgeCaseHazard->StopHazards();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FRatRaceCatPawsMultiPawEscalationPauseAndCleanupTest,
	"RatRace.CatPaws.EscalatingWavesIndependentStatesPauseAndCleanup",
	CatPawsTestFlags)

bool FRatRaceCatPawsMultiPawEscalationPauseAndCleanupTest::RunTest(const FString& Parameters)
{
	FRatRaceCatPawsTestMatch Match;
	if (!Match.Start(*this) || !Match.AdvanceTo(*this, ERatRaceMatchPhase::Playing))
	{
		return false;
	}

	ARatRaceCatPawsHazard* Hazard = Match.Mode->GetActiveCatPawsHazard();
	if (!TestNotNull(TEXT("Cat Paws hazard active"), Hazard))
	{
		return false;
	}

	// Keep rats suspended above hitbox height so accidental gravity drops cannot flake wave-state assertions.
	for (int32 i = 0; i < Match.Controllers.Num(); ++i)
	{
		Match.Rat(i)->GetCharacterMovement()->DisableMovement();
		Match.Rat(i)->SetActorLocation(FVector(-600.f + i * 400.f, 0.f, 950.f), false, nullptr, ETeleportType::TeleportPhysics);
	}

	// 1. Jump to peak difficulty (75-100%, 3 paws/wave, 1.0s interval) and verify overlapping independent waves.
	Hazard->SetRoundElapsedTimeForTesting(50.f);
	TestEqual(TEXT("Peak difficulty spawns 3 paws per wave"), Hazard->GetCurrentWavePawCount(), 3);
	TestEqual(TEXT("Peak difficulty wave interval is 1.0s"), Hazard->GetCurrentWaveInterval(), 1.0f, 0.001f);

	// Wave 1 at peak difficulty -> 3 telegraphing paws, 0 striking.
	Match.AdvanceTimers(Hazard->GetWaveTimerRemaining() + 0.02f);
	TestEqual(TEXT("Peak wave 1 spawns 3 telegraphing paws"), Hazard->GetTelegraphingPawCount(), 3);
	TestEqual(TEXT("Peak wave 1 has 0 striking paws during telegraph"), Hazard->GetStrikingPawCount(), 0);
	TestTrue(TEXT("Arena keeps safe dodge space during 3-paw telegraph"),
		Hazard->ComputeCurrentSafeAreaFraction() >= Hazard->GetMinSafeAreaFraction() - 0.01f);

	// Advance 1.05s: Wave 1 transitions to Striking (0.65s active) AND Wave 2 spawns into Telegraph (1.0s)!
	// This exercises genuinely independent simultaneous paw states (Striking + Telegraph at the same time).
	Match.AdvanceTimers(1.05f);
	const int32 StrikingCount = Hazard->GetStrikingPawCount();
	const int32 TelegraphCount = Hazard->GetTelegraphingPawCount();
	TestTrue(TEXT("Wave 1 paws are striking while Wave 2 paws telegraph"), StrikingCount >= 1 && TelegraphCount >= 1);
	TestTrue(TEXT("Total simultaneous active paws respects configured cap"),
		Hazard->GetActivePawCount() <= Hazard->GetMaxSimultaneousPaws());
	TestTrue(TEXT("Combined overlapping waves still leave safe dodge space"),
		Hazard->ComputeCurrentSafeAreaFraction() >= Hazard->GetMinSafeAreaFraction() - 0.01f);

	// Find one striking slot and one telegraphing slot to verify independent damage/no-damage behavior.
	int32 StrikingSlot = INDEX_NONE;
	int32 TelegraphSlot = INDEX_NONE;
	for (int32 SlotIdx = 0; SlotIdx < Hazard->GetPawSlotCount(); ++SlotIdx)
	{
		if (StrikingSlot == INDEX_NONE && Hazard->IsPawSlotStriking(SlotIdx))
		{
			StrikingSlot = SlotIdx;
		}
		if (TelegraphSlot == INDEX_NONE && Hazard->IsPawSlotTelegraphing(SlotIdx))
		{
			TelegraphSlot = SlotIdx;
		}
	}
	if (!TestTrue(TEXT("Both an active striking slot and a separate telegraphing slot exist"),
		StrikingSlot != INDEX_NONE && TelegraphSlot != INDEX_NONE))
	{
		return false;
	}

	TestEqual(TEXT("Telegraph slot hitbox is NoCollision"),
		Hazard->GetPawHitbox(TelegraphSlot)->GetCollisionEnabled(), ECollisionEnabled::NoCollision);
	TestEqual(TEXT("Striking slot hitbox is QueryOnly"),
		Hazard->GetPawHitbox(StrikingSlot)->GetCollisionEnabled(), ECollisionEnabled::QueryOnly);

	// Place P0 inside a telegraphing zone that is NOT covered by any striking zone -> must survive!
	// Place P1 inside the striking zone -> eliminated once (never double-eliminated).
	const FVector TelegraphPos = Hazard->GetPawCenter(TelegraphSlot) + FVector(0.f, 0.f, 350.f);
	bool bTelegraphCenterOverlapsStrike = false;
	for (int32 SlotIdx = 0; SlotIdx < Hazard->GetPawSlotCount(); ++SlotIdx)
	{
		if (Hazard->IsPawSlotStriking(SlotIdx))
		{
			const FVector StrikePos = Hazard->GetPawCenter(SlotIdx);
			const FVector StrikeExt = Hazard->GetPawHitbox(SlotIdx)->GetScaledBoxExtent();
			if (FMath::Abs(TelegraphPos.X - StrikePos.X) <= StrikeExt.X + 45.f
				&& FMath::Abs(TelegraphPos.Y - StrikePos.Y) <= StrikeExt.Y + 45.f)
			{
				bTelegraphCenterOverlapsStrike = true;
				break;
			}
		}
	}
	if (!bTelegraphCenterOverlapsStrike)
	{
		Match.Rat(0)->SetActorLocation(TelegraphPos, false, nullptr, ETeleportType::TeleportPhysics);
	}
	const FVector StrikePos = Hazard->GetPawCenter(StrikingSlot) + FVector(0.f, 0.f, 350.f);
	Match.Rat(1)->SetActorLocation(StrikePos, false, nullptr, ETeleportType::TeleportPhysics);
	Match.AdvanceWorld(0.05f);

	if (!bTelegraphCenterOverlapsStrike)
	{
		TestFalse(TEXT("Rat inside telegraph-only paw is not eliminated"), Match.Mode->IsPlayerEliminated(Match.Controllers[0]));
	}
	TestTrue(TEXT("Rat inside striking paw is eliminated"), Match.Mode->IsPlayerEliminated(Match.Controllers[1]));
	TestEqual(TEXT("Exactly one rat eliminated (no duplicate elimination)"), Match.Mode->GetAlivePlayerCount(), 3);

	// 2. Pause while multiple paws are mid-flight: ALL wave and slot timers must freeze!
	const float WaveRemBeforePause = Hazard->GetWaveTimerRemaining();
	const float EarliestRemBeforePause = Hazard->GetAttackTimerRemaining();
	const int32 ActiveBeforePause = Hazard->GetActivePawCount();
	const int32 AttackCountBeforePause = Hazard->GetAttackCount();
	const int32 WaveCountBeforePause = Hazard->GetWaveCount();
	TestTrue(TEXT("Pause opens cleanly during multi-paw wave"), Match.Mode->OpenPauseMenu());
	Match.AdvanceWorld(2.5f);
	TestEqual(TEXT("Wave timer frozen while paused"), Hazard->GetWaveTimerRemaining(), WaveRemBeforePause);
	TestEqual(TEXT("Earliest paw state timer frozen while paused"), Hazard->GetAttackTimerRemaining(), EarliestRemBeforePause);
	TestEqual(TEXT("Active paw count unchanged while paused"), Hazard->GetActivePawCount(), ActiveBeforePause);
	TestEqual(TEXT("Attack count unchanged while paused"), Hazard->GetAttackCount(), AttackCountBeforePause);
	TestEqual(TEXT("Wave count unchanged while paused"), Hazard->GetWaveCount(), WaveCountBeforePause);
	TestTrue(TEXT("Resume closes pause cleanly"), Match.Mode->ResumeMatch());

	// 3. Round end cleans up ALL paw slots/meshes/hitboxes/timers; next round restarts from 0% difficulty.
	Match.Mode->FinishCurrentRound();
	TestNull(TEXT("Hazard actor destroyed on round finish"), Match.Mode->GetActiveCatPawsHazard());
	TestFalse(TEXT("Stopped hazard is not running"), Hazard->IsRunning());
	TestEqual(TEXT("Stopped hazard clears all active paws"), Hazard->GetActivePawCount(), 0);
	TestFalse(TEXT("Stopped hazard has no armed timers"), Hazard->IsAttackTimerActive());
	for (int32 SlotIdx = 0; SlotIdx < Hazard->GetPawSlotCount(); ++SlotIdx)
	{
		TestFalse(TEXT("Every slot WarningMesh hidden after stop"), Hazard->GetPawWarningMesh(SlotIdx)->IsVisible());
		TestFalse(TEXT("Every slot ImpactMesh hidden after stop"), Hazard->GetPawImpactMesh(SlotIdx)->IsVisible());
		TestEqual(TEXT("Every slot Hitbox NoCollision after stop"),
			Hazard->GetPawHitbox(SlotIdx)->GetCollisionEnabled(), ECollisionEnabled::NoCollision);
	}

	// Advance to Round 2 Playing: difficulty must restart at stage 0 (1 paw, 2.5s interval).
	if (!Match.AdvanceTo(*this, ERatRaceMatchPhase::Countdown) ||
		!Match.AdvanceTo(*this, ERatRaceMatchPhase::Playing))
	{
		return false;
	}
	ARatRaceCatPawsHazard* Round2Hazard = Match.Mode->GetActiveCatPawsHazard();
	if (!TestNotNull(TEXT("Round 2 creates fresh Cat Paws hazard"), Round2Hazard))
	{
		return false;
	}
	TestEqual(TEXT("Round 2 restarts at 1 paw per wave"), Round2Hazard->GetCurrentWavePawCount(), 1);
	TestEqual(TEXT("Round 2 restarts at 2.5s wave interval"), Round2Hazard->GetCurrentWaveInterval(), 2.5f, 0.001f);
	TestEqual(TEXT("Round 2 starts with 0 waves"), Round2Hazard->GetWaveCount(), 0);
	return true;
}

#endif
