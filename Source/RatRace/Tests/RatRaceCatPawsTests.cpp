#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "EngineUtils.h"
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
	const FVector StrikeCenter = Hazard->GetActorLocation();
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

	// Verify cadence acceleration across 12 strikes:
	// max(MinimumAttackInterval, InitialAttackInterval - AttackCount * IntervalReductionPerStrike),
	// clamping at MinimumAttackInterval (1.0 s) for AttackCount >= 10.
	const float InitialInterval = Hazard->GetInitialAttackInterval();
	const float MinInterval = Hazard->GetMinimumAttackInterval();
	const float ReductionPerStrike = Hazard->GetIntervalReductionPerStrike();
	TestEqual(TEXT("InitialAttackInterval is 3.0s"), InitialInterval, 3.f, 0.001f);
	TestEqual(TEXT("MinimumAttackInterval is 1.0s"), MinInterval, 1.f, 0.001f);
	TestEqual(TEXT("IntervalReductionPerStrike is 0.2s"), ReductionPerStrike, 0.2f, 0.001f);

	// Advance to first telegraph.
	Match.AdvanceTimers(Hazard->GetAttackTimerRemaining() + 0.01f);

	for (int32 StrikeIndex = 1; StrikeIndex <= 12; ++StrikeIndex)
	{
		if (!TestTrue(FString::Printf(TEXT("Strike %d telegraph started"), StrikeIndex), Hazard->GetWarningMesh()->IsVisible()))
		{
			return false;
		}

		// Keep all 4 rats at distinct safe positions outside every strike zone during the cadence loop.
		const TArray<FVector> SafePoints = Match.FindSafePointsOutsideZone(
			Hazard->GetActorLocation(),
			Hazard->GetHitbox()->GetScaledBoxExtent());
		for (int32 PlayerIndex = 0; PlayerIndex < Match.Controllers.Num(); ++PlayerIndex)
		{
			Match.Rat(PlayerIndex)->SetActorLocation(SafePoints[PlayerIndex % SafePoints.Num()]);
		}

		// Advance through TelegraphDuration -> ActivateStrike.
		Match.AdvanceTimers(Hazard->GetAttackTimerRemaining() + 0.01f);
		TestTrue(FString::Printf(TEXT("Strike %d activated"), StrikeIndex), Hazard->IsStrikeActive());

		// Advance through ActiveDuration -> EndStrike.
		Match.AdvanceTimers(Hazard->GetAttackTimerRemaining() + 0.01f);
		TestFalse(FString::Printf(TEXT("Strike %d ended"), StrikeIndex), Hazard->IsStrikeActive());
		TestEqual(FString::Printf(TEXT("AttackCount is %d after strike %d"), StrikeIndex, StrikeIndex),
			Hazard->GetAttackCount(), StrikeIndex);

		const float ExpectedInterval = FMath::Max(MinInterval, InitialInterval - StrikeIndex * ReductionPerStrike);
		const float ScheduledInterval = Hazard->GetAttackTimerRemaining();
		TestEqual(
			FString::Printf(TEXT("Next interval after strike %d matches cadence formula"), StrikeIndex),
			ScheduledInterval,
			ExpectedInterval,
			0.02f);

		if (StrikeIndex >= 10)
		{
			TestEqual(
				FString::Printf(TEXT("Interval is clamped to MinimumAttackInterval at AttackCount %d"), StrikeIndex),
				ScheduledInterval,
				MinInterval,
				0.02f);
		}

		// Verify telegraph does not fire before ScheduledInterval and fires right after.
		Match.AdvanceTimers(ScheduledInterval - 0.05f);
		TestFalse(
			FString::Printf(TEXT("Next telegraph after strike %d has not fired early"), StrikeIndex),
			Hazard->GetWarningMesh()->IsVisible());
		Match.AdvanceTimers(0.07f);
	}

	// Criterion 6: synchronous round finish directly inside ActivateStrike().
	if (!TestTrue(TEXT("Telegraph is active before lethal strike test"), Hazard->GetWarningMesh()->IsVisible()))
	{
		return false;
	}

	// Eliminate P1 and P2 so only P3 and P4 remain alive (round still Playing).
	Match.Mode->EliminatePlayerForRound(Match.Controllers[0]);
	Match.Mode->EliminatePlayerForRound(Match.Controllers[1]);
	TestEqual(TEXT("Two players alive before lethal strike"), Match.Mode->GetAlivePlayerCount(), 2);
	TestEqual(TEXT("Round still Playing before lethal strike"), Match.Mode->GetMatchPhase(), ERatRaceMatchPhase::Playing);

	// Place P3 inside the telegraph zone and P4 safely outside.
	const FVector LethalCenter = Hazard->GetActorLocation();
	const TArray<FVector> LethalSafePoints = Match.FindSafePointsOutsideZone(
		LethalCenter,
		Hazard->GetHitbox()->GetScaledBoxExtent());
	Match.Rat(2)->SetActorLocation(FVector(LethalCenter.X, LethalCenter.Y, 350.f));
	Match.Rat(3)->SetActorLocation(LethalSafePoints[0]);

	// Trigger ActivateStrike() -> synchronous HandleHitboxOverlap -> FinishCurrentRound() -> StopCatPawsHazards().
	Match.AdvanceTimers(Hazard->GetAttackTimerRemaining() + 0.01f);

	TestEqual(TEXT("Lethal strike synchronously ends the round"), Match.Mode->GetMatchPhase(), ERatRaceMatchPhase::RoundResults);
	TestEqual(TEXT("One survivor remains after lethal strike"), Match.Mode->GetAlivePlayerCount(), 1);
	TestNull(TEXT("No active Cat Paws hazard remains after round finishes"), Match.Mode->GetActiveCatPawsHazard());
	TestFalse(TEXT("Stopped hazard bRunning is false"), Hazard->IsRunning());
	TestFalse(TEXT("Stopped hazard bStrikeActive is false"), Hazard->IsStrikeActive());
	TestFalse(TEXT("Stopped hazard WarningMesh is hidden"), Hazard->GetWarningMesh()->IsVisible());
	TestFalse(TEXT("Stopped hazard ImpactMesh is hidden"), Hazard->GetImpactMesh()->IsVisible());
	TestEqual(TEXT("Stopped hazard Hitbox is NoCollision"), Hazard->GetHitbox()->GetCollisionEnabled(), ECollisionEnabled::NoCollision);
	TestFalse(TEXT("ActivateStrike does not re-arm AttackTimerHandle after synchronous StopHazards"), Hazard->IsAttackTimerActive());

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

	// Strike 2: Interval -> BeginTelegraph -> ActivateStrike (ImpactMesh visible, Hitbox QueryOnly, bStrikeActive=true).
	Match.AdvanceTimers(EdgeCaseHazard->GetAttackTimerRemaining() + 0.01f);
	Match.AdvanceTimers(EdgeCaseHazard->GetAttackTimerRemaining() + 0.01f);
	TestTrue(TEXT("EdgeCaseHazard is mid-strike before restart"), EdgeCaseHazard->IsStrikeActive());
	TestTrue(TEXT("EdgeCaseHazard ImpactMesh is visible before restart"), EdgeCaseHazard->GetImpactMesh()->IsVisible());
	TestEqual(TEXT("EdgeCaseHazard Hitbox is QueryOnly before restart"), EdgeCaseHazard->GetHitbox()->GetCollisionEnabled(), ECollisionEnabled::QueryOnly);

	// Repeated StartHazards() must reset visuals, collision, strike state, and AttackCount.
	TestTrue(TEXT("Repeated StartHazards succeeds"),
		EdgeCaseHazard->StartHazards(EdgeCaseArenaCenter, ValidFloor, 250.f));
	TestTrue(TEXT("Restarted hazard is running"), EdgeCaseHazard->IsRunning());
	TestFalse(TEXT("Restarted hazard resets bStrikeActive"), EdgeCaseHazard->IsStrikeActive());
	TestEqual(TEXT("Restarted hazard resets AttackCount to 0"), EdgeCaseHazard->GetAttackCount(), 0);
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

#endif
