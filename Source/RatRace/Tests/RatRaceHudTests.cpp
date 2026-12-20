#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "../CoopGameInstance.h"
#include "../RatRaceCharacter.h"
#include "../RatRaceGameMode.h"
#include "../RatRaceHUD.h"
#include "../RatRacePlayerController.h"
#include "../SRatRaceMatchHUD.h"
#include "CoreGlobals.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/WorldSettings.h"
#include "Misc/AutomationTest.h"
#include "Slate/SGameLayerManager.h"
#include "Widgets/SOverlay.h"

namespace
{
	constexpr EAutomationTestFlags HudTestFlags =
		EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter;

	struct FRatRaceHudTestSession
	{
		~FRatRaceHudTestSession()
		{
			Cleanup();
		}

		bool StartDirectArena(FAutomationTestBase& Test)
		{
			if (!StartWorld(Test, ARatRaceGameMode::StaticClass(), false))
			{
				return false;
			}

			FString Error;
			ULocalPlayer* FirstPlayer = GameInstance->CreateLocalPlayer(0, Error, false);
			if (!Test.TestNotNull(FString::Printf(TEXT("Direct arena first local player: %s"), *Error), FirstPlayer))
			{
				return false;
			}

			if (!BeginPlayCurrentWorld(Test))
			{
				return false;
			}

			UWorld* PreviousGWorld = GWorld;
			GWorld = CurrentWorld;
			const bool bSpawned = FirstPlayer->SpawnPlayActor(TEXT(""), Error, CurrentWorld);
			GWorld = PreviousGWorld;
			if (!Test.TestTrue(FString::Printf(TEXT("Direct arena spawns first player: %s"), *Error), bSpawned))
			{
				return false;
			}

			TickWorld(0.016f);
			TickWorld(0.016f);
			return CacheArenaReferences(Test);
		}

		bool StartLobbyThenArena(FAutomationTestBase& Test, int32 RosterSize)
		{
			if (!StartWorld(Test, AGameModeBase::StaticClass(), true))
			{
				return false;
			}

			for (int32 Index = 0; Index < RosterSize; ++Index)
			{
				if (!Test.TestTrue(TEXT("Join lobby player"), GameInstance->TryJoinNextPlayer()) ||
					!Test.TestTrue(TEXT("Mark lobby player ready"), GameInstance->SetPlayerReady(Index, true)))
				{
					return false;
				}
			}

			if (!Test.TestTrue(TEXT("Lobby roster ready"), GameInstance->CanStartMatch()) ||
				!Test.TestTrue(TEXT("Lobby roster confirmed"), GameInstance->ConfirmLobbyRoster()))
			{
				return false;
			}

			if (!TransitionToArena(Test))
			{
				return false;
			}

			TickWorld(0.016f);
			return CacheArenaReferences(Test);
		}

		void TickWorld(float DeltaSeconds = 0.016f)
		{
			if (!CurrentWorld)
			{
				return;
			}

			UWorld* PreviousGWorld = GWorld;
			GWorld = CurrentWorld;
			++GFrameCounter;
			CurrentWorld->Tick(LEVELTICK_All, DeltaSeconds);
			GWorld = PreviousGWorld;
		}

		bool AdvanceToPhase(FAutomationTestBase& Test, ERatRaceMatchPhase Phase)
		{
			for (int32 Frame = 0; Frame < 120 && Mode && Mode->GetMatchPhase() != Phase; ++Frame)
			{
				TickWorld(0.1f);
			}
			TickWorld(0.016f);
			return Test.TestEqual(
				TEXT("Expected match phase reached"),
				Mode ? Mode->GetMatchPhase() : ERatRaceMatchPhase::MatchResults,
				Phase);
		}

		ARatRaceHUD* GetPlayerHud(int32 PlayerIndex) const
		{
			return Controllers.IsValidIndex(PlayerIndex)
				? Cast<ARatRaceHUD>(Controllers[PlayerIndex]->GetHUD())
				: nullptr;
		}

		ARatRaceCharacter* GetRat(int32 PlayerIndex) const
		{
			return Controllers.IsValidIndex(PlayerIndex)
				? Cast<ARatRaceCharacter>(Controllers[PlayerIndex]->GetPawn())
				: nullptr;
		}

		int32 GetMountedOverlayWidgetCount() const
		{
			return ViewportOverlay.IsValid()
				? (ViewportOverlay->GetChildren()->Num() - BaselineOverlayWidgetCount)
				: 0;
		}

		void Cleanup()
		{
			Controllers.Reset();
			Mode = nullptr;

			if (!GameInstance)
			{
				DetachViewportOverlay();
				return;
			}

			FWorldContext* Context = GameInstance->GetWorldContext();
			UWorld* WorldToDestroy = CurrentWorld ? CurrentWorld : (Context ? Context->World() : nullptr);

			if (WorldToDestroy)
			{
				UWorld* PreviousGWorld = GWorld;
				GWorld = WorldToDestroy;
				EndPlayActors(WorldToDestroy, EEndPlayReason::Destroyed);
				GWorld = PreviousGWorld;
			}

			for (ULocalPlayer* LocalPlayer : GameInstance->GetLocalPlayers())
			{
				if (LocalPlayer)
				{
					if (APlayerController* OldPC = LocalPlayer->PlayerController)
					{
						OldPC->Player = nullptr;
					}
					LocalPlayer->PlayerController = nullptr;
				}
			}

			if (Context && Context->GameViewport)
			{
				Context->GameViewport->DetachViewportClient();
				Context->GameViewport = nullptr;
			}
			DetachViewportOverlay();

			if (WorldToDestroy)
			{
				UWorld* PreviousGWorld = GWorld;
				GWorld = WorldToDestroy;
				GameInstance->Shutdown();
				WorldToDestroy->CleanupWorld();
				GWorld = PreviousGWorld;

				GEngine->DestroyWorldContext(WorldToDestroy);
				WorldToDestroy->DestroyWorld(false);
			}
			else
			{
				GameInstance->Shutdown();
			}

			GameInstance->RemoveFromRoot();
			GameInstance = nullptr;
			CurrentWorld = nullptr;
		}

		UCoopGameInstance* GameInstance = nullptr;
		UWorld* CurrentWorld = nullptr;
		ARatRaceGameMode* Mode = nullptr;
		TArray<APlayerController*> Controllers;
		TSharedPtr<SOverlay> ViewportOverlay;
		TSharedPtr<SGameLayerManager> GameLayerManager;
		int32 BaselineOverlayWidgetCount = 0;

	private:
		void AttachViewportOverlay(UGameViewportClient* Viewport)
		{
			DetachViewportOverlay();
			if (!Viewport || !FSlateApplication::IsInitialized())
			{
				return;
			}

			ViewportOverlay = SNew(SOverlay);
			GameLayerManager = SNew(SGameLayerManager)
				.SceneViewport(nullptr)
				[
					ViewportOverlay.ToSharedRef()
				];
			Viewport->SetViewportOverlayWidget(nullptr, ViewportOverlay.ToSharedRef());
			Viewport->SetGameLayerManager(GameLayerManager);
			BaselineOverlayWidgetCount = ViewportOverlay->GetChildren()->Num();
		}

		void DetachViewportOverlay()
		{
			GameLayerManager.Reset();
			ViewportOverlay.Reset();
			BaselineOverlayWidgetCount = 0;
		}
		bool StartWorld(FAutomationTestBase& Test, TSubclassOf<AGameModeBase> GameModeClass, bool bBeginPlay)
		{
			Cleanup();

			GameInstance = NewObject<UCoopGameInstance>(GEngine);
			if (!Test.TestNotNull(TEXT("CoopGameInstance created"), GameInstance))
			{
				return false;
			}

			GameInstance->AddToRoot();
			GameInstance->InitializeStandalone();

			FWorldContext* Context = GameInstance->GetWorldContext();
			if (!Test.TestNotNull(TEXT("WorldContext initialized"), Context))
			{
				Cleanup();
				return false;
			}

			CurrentWorld = Context->World();
			if (!Test.TestNotNull(TEXT("Test world created"), CurrentWorld))
			{
				Cleanup();
				return false;
			}

			Context->GameViewport = NewObject<UGameViewportClient>(GEngine);
			Context->GameViewport->Init(*Context, GameInstance, false);
			AttachViewportOverlay(Context->GameViewport);
			CurrentWorld->GetWorldSettings()->DefaultGameMode = GameModeClass;

			if (bBeginPlay && !BeginPlayCurrentWorld(Test))
			{
				Cleanup();
				return false;
			}

			return true;
		}

		bool BeginPlayCurrentWorld(FAutomationTestBase& Test)
		{
			if (!Test.TestNotNull(TEXT("Current world valid before BeginPlay"), CurrentWorld))
			{
				return false;
			}

			UWorld* PreviousGWorld = GWorld;
			GWorld = CurrentWorld;
			const FURL URL;
			const bool bGameModeSet = CurrentWorld->SetGameMode(URL);
			if (!Test.TestTrue(TEXT("Test world created AuthGameMode"), bGameModeSet))
			{
				GWorld = PreviousGWorld;
				return false;
			}
			CurrentWorld->InitializeActorsForPlay(URL);
			CurrentWorld->BeginPlay();
			GWorld = PreviousGWorld;
			return true;
		}

		bool TransitionToArena(FAutomationTestBase& Test)
		{
			FWorldContext* Context = GameInstance ? GameInstance->GetWorldContext() : nullptr;
			if (!Test.TestNotNull(TEXT("WorldContext valid before arena transition"), Context))
			{
				return false;
			}

			if (Context->GameViewport)
			{
				Context->GameViewport->DetachViewportClient();
				Context->GameViewport = nullptr;
			}
			DetachViewportOverlay();

			for (ULocalPlayer* LocalPlayer : GameInstance->GetLocalPlayers())
			{
				if (LocalPlayer)
				{
					if (APlayerController* OldPC = LocalPlayer->PlayerController)
					{
						OldPC->Player = nullptr;
					}
					LocalPlayer->PlayerController = nullptr;
				}
			}

			UWorld* OldWorld = CurrentWorld;
			{
				UWorld* PreviousGWorld = GWorld;
				GWorld = OldWorld;
				EndPlayActors(OldWorld, EEndPlayReason::LevelTransition);
				OldWorld->CleanupWorld();
				GWorld = PreviousGWorld;
			}

			UWorld* ArenaWorld = UWorld::CreateWorld(EWorldType::Game, false);
			if (!Test.TestNotNull(TEXT("Arena world created"), ArenaWorld))
			{
				OldWorld->DestroyWorld(false);
				CurrentWorld = nullptr;
				return false;
			}

			ArenaWorld->SetGameInstance(GameInstance);
			Context->SetCurrentWorld(ArenaWorld);
			OldWorld->DestroyWorld(false);
			CurrentWorld = ArenaWorld;

			Context->GameViewport = NewObject<UGameViewportClient>(GEngine);
			Context->GameViewport->Init(*Context, GameInstance, false);
			AttachViewportOverlay(Context->GameViewport);
			for (ULocalPlayer* LocalPlayer : GameInstance->GetLocalPlayers())
			{
				if (LocalPlayer)
				{
					LocalPlayer->ViewportClient = Context->GameViewport;
				}
			}

			ArenaWorld->GetWorldSettings()->DefaultGameMode = ARatRaceGameMode::StaticClass();
			if (!BeginPlayCurrentWorld(Test))
			{
				return false;
			}

			UWorld* PreviousGWorld = GWorld;
			GWorld = ArenaWorld;
			for (ULocalPlayer* LocalPlayer : GameInstance->GetLocalPlayers())
			{
				FString Error;
				const bool bSpawned = LocalPlayer && LocalPlayer->SpawnPlayActor(TEXT(""), Error, ArenaWorld);
				if (!Test.TestTrue(FString::Printf(TEXT("Spawn arena player actor: %s"), *Error), bSpawned))
				{
					GWorld = PreviousGWorld;
					return false;
				}
			}
			GWorld = PreviousGWorld;

			TickWorld(0.016f);
			return true;
		}

		bool CacheArenaReferences(FAutomationTestBase& Test)
		{
			Mode = CurrentWorld ? Cast<ARatRaceGameMode>(CurrentWorld->GetAuthGameMode()) : nullptr;
			if (!Test.TestNotNull(TEXT("Arena AuthGameMode is ARatRaceGameMode"), Mode))
			{
				return false;
			}

			Controllers.Reset();
			for (ULocalPlayer* LocalPlayer : GameInstance->GetLocalPlayers())
			{
				APlayerController* PC = LocalPlayer ? LocalPlayer->GetPlayerController(CurrentWorld) : nullptr;
				if (!Test.TestNotNull(TEXT("Local player has PlayerController"), PC))
				{
					return false;
				}
				Controllers.Add(PC);
			}

			return Test.TestEqual(TEXT("Controllers match active player count"), Controllers.Num(), Mode->GetActivePlayerCount());
		}

		static void EndPlayActors(UWorld* World, EEndPlayReason::Type Reason)
		{
			if (!World)
			{
				return;
			}

			World->BeginTearingDown();
			for (FActorIterator It(World); It; ++It)
			{
				if (AActor* Actor = *It)
				{
					Actor->RouteEndPlay(Reason);
				}
			}
		}
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FRatRaceTaskHudPhaseRulesAndOverlaysTest,
	"RatRace.Task.T63011ff587fce998.HudPhaseRulesAndOverlays",
	HudTestFlags)

bool FRatRaceTaskHudPhaseRulesAndOverlaysTest::RunTest(const FString& Parameters)
{
	FRatRaceHudTestSession Session;
	if (!Session.StartDirectArena(*this))
	{
		return false;
	}

	TestEqual(TEXT("GameMode uses ARatRaceHUD"), Session.Mode->HUDClass.Get(), ARatRaceHUD::StaticClass());

	ARatRaceHUD* PrimaryHud = Session.GetPlayerHud(0);
	if (!TestNotNull(TEXT("Player 0 has ARatRaceHUD"), PrimaryHud))
	{
		return false;
	}
	TestTrue(TEXT("Primary local player HUD mounts widget once"), PrimaryHud->IsHudWidgetMounted());
	TestTrue(TEXT("Primary HUD holds valid Slate widget"), PrimaryHud->GetHudWidget().IsValid());
	TestEqual(TEXT("Viewport overlay contains exactly one mounted HUD widget"), Session.GetMountedOverlayWidgetCount(), 1);

	for (int32 PlayerIndex = 1; PlayerIndex < Session.Controllers.Num(); ++PlayerIndex)
	{
		ARatRaceHUD* SecondaryHud = Session.GetPlayerHud(PlayerIndex);
		if (!TestNotNull(TEXT("Secondary player has ARatRaceHUD"), SecondaryHud))
		{
			return false;
		}
		TestFalse(TEXT("Secondary player HUD does not duplicate viewport widget"), SecondaryHud->IsHudWidgetMounted());
		TestFalse(TEXT("Secondary player HUD does not allocate Slate widget"), SecondaryHud->GetHudWidget().IsValid());
	}

	// Countdown phase checks.
	{
		const FRatRaceMatchHudState& State = PrimaryHud->GetCachedHudState();
		TestTrue(TEXT("HUD visible by default"), State.bVisible);
		TestEqual(TEXT("Initial phase is Countdown"), State.Phase, ERatRaceMatchPhase::Countdown);
		TestEqual(TEXT("Initial round is 1"), State.CurrentRound, 1);
		TestEqual(TEXT("Total rounds is 3"), State.TotalRounds, 3);
		TestFalse(TEXT("Round title is populated"), State.RoundTitle.IsEmpty());
		TestFalse(TEXT("Round rules are populated"), State.RoundRules.IsEmpty());
		TestFalse(TEXT("Controls hint is populated"), State.ControlsHint.IsEmpty());
		TestTrue(TEXT("Countdown timer is active"), State.TimeRemainingSeconds > 0.f);
		TestTrue(TEXT("Countdown display seconds positive"), State.DisplaySeconds > 0);
		TestTrue(TEXT("Rules overlay active in Countdown"), State.bShowRulesOverlay);
		TestTrue(TEXT("Center overlay active in Countdown"), State.bShowCenterOverlay);
		TestFalse(TEXT("Round results overlay hidden in Countdown"), State.bShowRoundResultsOverlay);
		TestFalse(TEXT("Match results overlay hidden in Countdown"), State.bShowMatchResultsOverlay);
		TestTrue(TEXT("Rematch hint empty in Countdown"), State.RematchHint.IsEmpty());
		TestTrue(TEXT("Outcome summary empty in Countdown"), State.OutcomeSummary.IsEmpty());
		TestTrue(TEXT("Root widget is HitTestInvisible"), PrimaryHud->GetHudWidget()->GetVisibility() == EVisibility::HitTestInvisible);
		TestTrue(TEXT("Center overlay visible in Countdown"), PrimaryHud->GetHudWidget()->GetCenterOverlayVisibility() == EVisibility::HitTestInvisible);
	}

	// Playing phase checks.
	if (!Session.AdvanceToPhase(*this, ERatRaceMatchPhase::Playing))
	{
		return false;
	}
	{
		const FRatRaceMatchHudState& State = PrimaryHud->GetCachedHudState();
		TestEqual(TEXT("Phase is Playing"), State.Phase, ERatRaceMatchPhase::Playing);
		TestFalse(TEXT("Rules overlay hidden in Playing"), State.bShowRulesOverlay);
		TestFalse(TEXT("Center overlay hidden in Playing"), State.bShowCenterOverlay);
		TestTrue(TEXT("Round timer active in Playing"), State.TimeRemainingSeconds > 0.f);
		TestTrue(TEXT("Round display seconds positive in Playing"), State.DisplaySeconds > 0);
		TestTrue(TEXT("Center overlay collapsed in Playing"), PrimaryHud->GetHudWidget()->GetCenterOverlayVisibility() == EVisibility::Collapsed);
	}

	// RoundResults phase checks.
	Session.Mode->FinishCurrentRound();
	Session.TickWorld(0.016f);
	{
		const FRatRaceMatchHudState& State = PrimaryHud->GetCachedHudState();
		TestEqual(TEXT("Phase is RoundResults"), State.Phase, ERatRaceMatchPhase::RoundResults);
		TestFalse(TEXT("Rules overlay hidden in RoundResults"), State.bShowRulesOverlay);
		TestTrue(TEXT("Round results overlay shown in RoundResults"), State.bShowRoundResultsOverlay);
		TestTrue(TEXT("Center overlay shown in RoundResults"), State.bShowCenterOverlay);
		TestTrue(TEXT("Center overlay visible in RoundResults"), PrimaryHud->GetHudWidget()->GetCenterOverlayVisibility() == EVisibility::HitTestInvisible);
		for (int32 Index = 0; Index < State.Players.Num(); ++Index)
		{
			TestEqual(TEXT("Surviving player score updated in RoundResults"), State.Players[Index].Score, 1);
		}
	}

	// Complete rounds 2 and 3 to reach MatchResults.
	for (int32 Round = 2; Round <= 3; ++Round)
	{
		if (!Session.AdvanceToPhase(*this, ERatRaceMatchPhase::Countdown) ||
			!Session.AdvanceToPhase(*this, ERatRaceMatchPhase::Playing))
		{
			return false;
		}
		Session.Mode->FinishCurrentRound();
		Session.TickWorld(0.016f);
	}

	if (!Session.AdvanceToPhase(*this, ERatRaceMatchPhase::MatchResults))
	{
		return false;
	}
	{
		const FRatRaceMatchHudState& State = PrimaryHud->GetCachedHudState();
		TestEqual(TEXT("Phase is MatchResults"), State.Phase, ERatRaceMatchPhase::MatchResults);
		TestTrue(TEXT("Match results overlay shown"), State.bShowMatchResultsOverlay);
		TestTrue(TEXT("Center overlay shown in MatchResults"), State.bShowCenterOverlay);
		TestFalse(TEXT("Outcome summary populated in MatchResults"), State.OutcomeSummary.IsEmpty());
		TestEqual(TEXT("Timer is zero in MatchResults"), State.TimeRemainingSeconds, 0.f);
		TestEqual(TEXT("Display seconds is zero in MatchResults"), State.DisplaySeconds, 0);
		TestFalse(TEXT("Rematch hint populated in MatchResults"), State.RematchHint.IsEmpty());
	}

	// Rematch resets round, phase, scores, and hints.
	TestTrue(TEXT("StartNextMatch succeeds from MatchResults"), Session.Mode->StartNextMatch());
	Session.TickWorld(0.016f);
	{
		const FRatRaceMatchHudState& State = PrimaryHud->GetCachedHudState();
		TestEqual(TEXT("Rematch returns to round 1"), State.CurrentRound, 1);
		TestEqual(TEXT("Rematch returns to Countdown"), State.Phase, ERatRaceMatchPhase::Countdown);
		TestTrue(TEXT("Rules overlay returns on rematch"), State.bShowRulesOverlay);
		TestTrue(TEXT("Rematch hint cleared after StartNextMatch"), State.RematchHint.IsEmpty());
		TestTrue(TEXT("Outcome summary cleared after StartNextMatch"), State.OutcomeSummary.IsEmpty());
		for (const FRatRacePlayerHudInfo& Player : State.Players)
		{
			TestEqual(TEXT("Rematch resets HUD player score"), Player.Score, 0);
			TestFalse(TEXT("Rematch clears winner flag"), Player.bIsMatchWinner);
		}
	}

	// bShowMatchStatus = false hides HUD without damaging state model.
	Session.Mode->SetShowMatchStatus(false);
	Session.TickWorld(0.016f);
	{
		const FRatRaceMatchHudState& State = PrimaryHud->GetCachedHudState();
		TestFalse(TEXT("HUD state marks hidden when bShowMatchStatus=false"), State.bVisible);
		TestTrue(TEXT("Root widget collapses when bShowMatchStatus=false"), PrimaryHud->GetHudWidget()->GetVisibility() == EVisibility::Collapsed);
		TestEqual(TEXT("State round intact while hidden"), State.CurrentRound, 1);
		TestEqual(TEXT("State total rounds intact while hidden"), State.TotalRounds, 3);
		TestEqual(TEXT("State phase intact while hidden"), State.Phase, ERatRaceMatchPhase::Countdown);
		TestFalse(TEXT("State title intact while hidden"), State.RoundTitle.IsEmpty());
		TestFalse(TEXT("State rules intact while hidden"), State.RoundRules.IsEmpty());
		TestEqual(TEXT("State roster intact while hidden"), State.Players.Num(), 4);
	}

	Session.Mode->SetShowMatchStatus(true);
	Session.TickWorld(0.016f);
	TestTrue(TEXT("HUD becomes visible again when bShowMatchStatus=true"), PrimaryHud->GetCachedHudState().bVisible);
	TestTrue(TEXT("Root widget restores HitTestInvisible"), PrimaryHud->GetHudWidget()->GetVisibility() == EVisibility::HitTestInvisible);

	// EndPlay unmounts HUD widget cleanly.
	PrimaryHud->RouteEndPlay(EEndPlayReason::EndPlayInEditor);
	TestFalse(TEXT("Primary HUD unmounts widget on EndPlay"), PrimaryHud->IsHudWidgetMounted());
	TestFalse(TEXT("Primary HUD releases widget pointer on EndPlay"), PrimaryHud->GetHudWidget().IsValid());
	TestEqual(TEXT("Viewport overlay removes HUD widget on EndPlay"), Session.GetMountedOverlayWidgetCount(), 0);

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FRatRaceTaskHudRosterEliminationAndScoresTest,
	"RatRace.Task.T63011ff587fce998.HudRosterEliminationAndScores",
	HudTestFlags)

bool FRatRaceTaskHudRosterEliminationAndScoresTest::RunTest(const FString& Parameters)
{
	// Verify 2, 3, and 4 player rosters transitioning from CoopGameInstance lobby.
	for (int32 RosterSize = 2; RosterSize <= 4; ++RosterSize)
	{
		FRatRaceHudTestSession Session;
		if (!Session.StartLobbyThenArena(*this, RosterSize))
		{
			return false;
		}

		ARatRaceHUD* PrimaryHud = Session.GetPlayerHud(0);
		if (!TestNotNull(TEXT("Lobby transition arena has primary ARatRaceHUD"), PrimaryHud))
		{
			return false;
		}

		{
			const FRatRaceMatchHudState& State = PrimaryHud->GetCachedHudState();
			TestEqual(TEXT("HUD active player count matches roster"), State.ActivePlayerCount, RosterSize);
			TestEqual(TEXT("HUD alive player count matches roster"), State.AlivePlayerCount, RosterSize);
			if (!TestEqual(TEXT("HUD card count matches roster"), State.Players.Num(), RosterSize))
			{
				return false;
			}

			for (int32 Index = 0; Index < RosterSize; ++Index)
			{
				const FRatRacePlayerHudInfo& Player = State.Players[Index];
				ARatRaceCharacter* Rat = Session.GetRat(Index);
				if (!TestNotNull(TEXT("Roster player has rat character"), Rat))
				{
					return false;
				}
				TestEqual(TEXT("Player card index matches"), Player.PlayerIndex, Index);
				TestEqual(TEXT("Player card label matches"), Player.Label, FString::Printf(TEXT("P%d"), Index + 1));
				TestTrue(TEXT("Player card color matches GameMode"), Player.Color.Equals(Session.Mode->GetPlayerColor(Index)));
				TestTrue(TEXT("Player card color matches rat color"), Player.Color.Equals(Rat->GetPlayerColor()));
				TestEqual(TEXT("Player starts with zero score"), Player.Score, 0);
				TestFalse(TEXT("Player starts alive"), Player.bIsEliminated);
			}
		}

		if (!Session.AdvanceToPhase(*this, ERatRaceMatchPhase::Playing))
		{
			return false;
		}

		// Eliminate player 0 and verify immediate reflection and idempotency.
		Session.Mode->EliminatePlayerForRound(Session.Controllers[0]);
		Session.TickWorld(0.016f);
		{
			const FRatRaceMatchHudState& State = PrimaryHud->GetCachedHudState();
			TestTrue(TEXT("Eliminated player marked in HUD immediately"), State.Players[0].bIsEliminated);
			TestEqual(TEXT("Alive count decrements immediately"), State.AlivePlayerCount, RosterSize - 1);
		}

		Session.Mode->EliminatePlayerForRound(Session.Controllers[0]);
		Session.TickWorld(0.016f);
		{
			const FRatRaceMatchHudState& State = PrimaryHud->GetCachedHudState();
			TestTrue(TEXT("Repeated elimination keeps player eliminated"), State.Players[0].bIsEliminated);
			TestEqual(TEXT("Repeated elimination does not double decrement alive count"), State.AlivePlayerCount, RosterSize - 1);
		}

		if (Session.Mode->GetMatchPhase() == ERatRaceMatchPhase::Playing)
		{
			Session.Mode->FinishCurrentRound();
			Session.TickWorld(0.016f);
		}

		// RoundResults: only survivors gain a point.
		{
			const FRatRaceMatchHudState& State = PrimaryHud->GetCachedHudState();
			TestEqual(TEXT("Round transitions to RoundResults"), State.Phase, ERatRaceMatchPhase::RoundResults);
			TestEqual(TEXT("Eliminated player earns 0 points"), State.Players[0].Score, 0);
			TestTrue(TEXT("Eliminated player remains marked out during RoundResults"), State.Players[0].bIsEliminated);
			for (int32 Index = 1; Index < RosterSize; ++Index)
			{
				TestEqual(TEXT("Surviving player earns 1 point"), State.Players[Index].Score, 1);
				TestFalse(TEXT("Surviving player not marked eliminated"), State.Players[Index].bIsEliminated);
			}
		}

		// Next round Countdown: elimination flags reset, accumulated scores preserved.
		if (!Session.AdvanceToPhase(*this, ERatRaceMatchPhase::Countdown))
		{
			return false;
		}
		{
			const FRatRaceMatchHudState& State = PrimaryHud->GetCachedHudState();
			TestEqual(TEXT("Advanced to round 2"), State.CurrentRound, 2);
			TestEqual(TEXT("All players alive again in round 2"), State.AlivePlayerCount, RosterSize);
			TestFalse(TEXT("Player 0 elimination cleared in round 2"), State.Players[0].bIsEliminated);
			TestEqual(TEXT("Player 0 score preserved in round 2"), State.Players[0].Score, 0);
			for (int32 Index = 1; Index < RosterSize; ++Index)
			{
				TestFalse(TEXT("Survivor elimination cleared in round 2"), State.Players[Index].bIsEliminated);
				TestEqual(TEXT("Survivor score preserved in round 2"), State.Players[Index].Score, 1);
			}
		}
	}

	// Verify direct arena launch defaults to 4 players with matching HUD cards and rat colors.
	{
		FRatRaceHudTestSession DirectSession;
		if (!DirectSession.StartDirectArena(*this))
		{
			return false;
		}

		ARatRaceHUD* PrimaryHud = DirectSession.GetPlayerHud(0);
		if (!TestNotNull(TEXT("Direct arena has primary ARatRaceHUD"), PrimaryHud))
		{
			return false;
		}

		const FRatRaceMatchHudState& State = PrimaryHud->GetCachedHudState();
		TestEqual(TEXT("Direct launch HUD active count is 4"), State.ActivePlayerCount, 4);
		TestEqual(TEXT("Direct launch HUD card count is 4"), State.Players.Num(), 4);
		TestEqual(TEXT("Direct launch HUD alive count is 4"), State.AlivePlayerCount, 4);

		for (int32 Index = 0; Index < 4; ++Index)
		{
			ARatRaceCharacter* Rat = DirectSession.GetRat(Index);
			if (!TestNotNull(TEXT("Direct launch player has rat"), Rat))
			{
				return false;
			}
			TestEqual(TEXT("Direct launch card index matches"), State.Players[Index].PlayerIndex, Index);
			TestEqual(TEXT("Direct launch card label matches"), State.Players[Index].Label, FString::Printf(TEXT("P%d"), Index + 1));
			TestTrue(TEXT("Direct launch card color matches rat color"), State.Players[Index].Color.Equals(Rat->GetPlayerColor()));
		}
	}

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FRatRaceTaskHudMatchOutcomesAndTiesTest,
	"RatRace.Task.T63011ff587fce998.HudMatchOutcomesAndTies",
	HudTestFlags)

bool FRatRaceTaskHudMatchOutcomesAndTiesTest::RunTest(const FString& Parameters)
{
	// Case 1: Single winner.
	{
		FRatRaceHudTestSession Session;
		if (!Session.StartDirectArena(*this))
		{
			return false;
		}

		ARatRaceHUD* PrimaryHud = Session.GetPlayerHud(0);
		if (!TestNotNull(TEXT("Primary HUD valid for single winner test"), PrimaryHud))
		{
			return false;
		}

		for (int32 Round = 1; Round <= 3; ++Round)
		{
			if (!Session.AdvanceToPhase(*this, ERatRaceMatchPhase::Playing))
			{
				return false;
			}

			if (Round == 1)
			{
				// Eliminate P2, P3, P4 so P1 is sole survivor (1, 0, 0, 0).
				Session.Mode->EliminatePlayerForRound(Session.Controllers[1]);
				Session.Mode->EliminatePlayerForRound(Session.Controllers[2]);
				Session.Mode->EliminatePlayerForRound(Session.Controllers[3]);
			}
			else
			{
				Session.Mode->FinishCurrentRound();
			}

			if (!Session.AdvanceToPhase(*this, Round < 3 ? ERatRaceMatchPhase::Countdown : ERatRaceMatchPhase::MatchResults))
			{
				return false;
			}
		}

		{
			const FRatRaceMatchHudState& State = PrimaryHud->GetCachedHudState();
			TestEqual(TEXT("Single winner phase is MatchResults"), State.Phase, ERatRaceMatchPhase::MatchResults);
			TestTrue(TEXT("Leader marked as match winner"), State.Players[0].bIsMatchWinner);
			TestFalse(TEXT("Trailing player 2 not winner"), State.Players[1].bIsMatchWinner);
			TestFalse(TEXT("Trailing player 3 not winner"), State.Players[2].bIsMatchWinner);
			TestFalse(TEXT("Trailing player 4 not winner"), State.Players[3].bIsMatchWinner);
			TestEqual(TEXT("Single winner summary text"), State.OutcomeSummary, FString(TEXT("Player 1 wins")));
		}

		TestTrue(TEXT("Rematch starts after single winner"), Session.Mode->StartNextMatch());
		Session.TickWorld(0.016f);
		{
			const FRatRaceMatchHudState& State = PrimaryHud->GetCachedHudState();
			TestTrue(TEXT("Single winner summary cleared on rematch"), State.OutcomeSummary.IsEmpty());
			for (const FRatRacePlayerHudInfo& Player : State.Players)
			{
				TestFalse(TEXT("Single winner flag cleared on rematch"), Player.bIsMatchWinner);
			}
		}
	}

	// Case 2: Tie between two leaders with two trailing players.
	{
		FRatRaceHudTestSession Session;
		if (!Session.StartDirectArena(*this))
		{
			return false;
		}

		ARatRaceHUD* PrimaryHud = Session.GetPlayerHud(0);
		if (!TestNotNull(TEXT("Primary HUD valid for tie test"), PrimaryHud))
		{
			return false;
		}

		for (int32 Round = 1; Round <= 3; ++Round)
		{
			if (!Session.AdvanceToPhase(*this, ERatRaceMatchPhase::Playing))
			{
				return false;
			}

			if (Round == 1)
			{
				// Eliminate P3 and P4 so P1 and P2 survive round 1 (scores become 3, 3, 2, 2).
				Session.Mode->EliminatePlayerForRound(Session.Controllers[2]);
				Session.Mode->EliminatePlayerForRound(Session.Controllers[3]);
			}

			Session.Mode->FinishCurrentRound();
			if (!Session.AdvanceToPhase(*this, Round < 3 ? ERatRaceMatchPhase::Countdown : ERatRaceMatchPhase::MatchResults))
			{
				return false;
			}
		}

		{
			const FRatRaceMatchHudState& State = PrimaryHud->GetCachedHudState();
			TestEqual(TEXT("Tie phase is MatchResults"), State.Phase, ERatRaceMatchPhase::MatchResults);
			TestTrue(TEXT("Tied leader 1 marked as winner"), State.Players[0].bIsMatchWinner);
			TestTrue(TEXT("Tied leader 2 marked as winner"), State.Players[1].bIsMatchWinner);
			TestFalse(TEXT("Trailing player 3 not winner in tie"), State.Players[2].bIsMatchWinner);
			TestFalse(TEXT("Trailing player 4 not winner in tie"), State.Players[3].bIsMatchWinner);
			TestTrue(TEXT("Tie summary lists Player 1"), State.OutcomeSummary.Contains(TEXT("Player 1")));
			TestTrue(TEXT("Tie summary lists Player 2"), State.OutcomeSummary.Contains(TEXT("Player 2")));
			TestFalse(TEXT("Tie summary excludes trailing Player 3"), State.OutcomeSummary.Contains(TEXT("Player 3")));
			TestFalse(TEXT("Tie summary excludes trailing Player 4"), State.OutcomeSummary.Contains(TEXT("Player 4")));
			TestTrue(TEXT("Tie summary indicates tie"), State.OutcomeSummary.Contains(TEXT("tie")));
		}

		TestTrue(TEXT("Rematch starts after tie"), Session.Mode->StartNextMatch());
		Session.TickWorld(0.016f);
		{
			const FRatRaceMatchHudState& State = PrimaryHud->GetCachedHudState();
			TestTrue(TEXT("Tie summary cleared on rematch"), State.OutcomeSummary.IsEmpty());
			for (const FRatRacePlayerHudInfo& Player : State.Players)
			{
				TestFalse(TEXT("Tie winner flag cleared on rematch"), Player.bIsMatchWinner);
			}
		}
	}

	// Case 3: Zero score for all players (No winner).
	{
		FRatRaceHudTestSession Session;
		if (!Session.StartDirectArena(*this))
		{
			return false;
		}

		ARatRaceHUD* PrimaryHud = Session.GetPlayerHud(0);
		if (!TestNotNull(TEXT("Primary HUD valid for no-winner test"), PrimaryHud))
		{
			return false;
		}

		for (int32 Round = 1; Round <= 3; ++Round)
		{
			if (!Session.AdvanceToPhase(*this, ERatRaceMatchPhase::Playing))
			{
				return false;
			}

			for (APlayerController* PC : Session.Controllers)
			{
				if (PC && PC->GetPawn())
				{
					PC->UnPossess();
				}
			}

			Session.Mode->FinishCurrentRound();
			if (!Session.AdvanceToPhase(*this, Round < 3 ? ERatRaceMatchPhase::Countdown : ERatRaceMatchPhase::MatchResults))
			{
				return false;
			}
		}

		{
			const FRatRaceMatchHudState& State = PrimaryHud->GetCachedHudState();
			TestEqual(TEXT("No-winner phase is MatchResults"), State.Phase, ERatRaceMatchPhase::MatchResults);
			TestEqual(TEXT("Zero-score match reports No winner"), State.OutcomeSummary, FString(TEXT("No winner")));
			for (const FRatRacePlayerHudInfo& Player : State.Players)
			{
				TestEqual(TEXT("Zero-score player has 0 points"), Player.Score, 0);
				TestFalse(TEXT("Zero-score player is not a match winner"), Player.bIsMatchWinner);
			}
		}

		TestTrue(TEXT("Rematch starts after zero-score match"), Session.Mode->StartNextMatch());
		Session.TickWorld(0.016f);
		{
			const FRatRaceMatchHudState& State = PrimaryHud->GetCachedHudState();
			TestEqual(TEXT("Rematch after no-winner returns to round 1"), State.CurrentRound, 1);
			TestEqual(TEXT("Rematch after no-winner returns to Countdown"), State.Phase, ERatRaceMatchPhase::Countdown);
			TestTrue(TEXT("No-winner summary cleared on rematch"), State.OutcomeSummary.IsEmpty());
			TestTrue(TEXT("Rematch hint cleared after no-winner rematch"), State.RematchHint.IsEmpty());
			for (const FRatRacePlayerHudInfo& Player : State.Players)
			{
				TestFalse(TEXT("Winner flag remains false after rematch"), Player.bIsMatchWinner);
			}
		}
	}

	return true;
}

#endif
