#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "../CoopGameInstance.h"
#include "../RatRaceGameMode.h"
#include "../RatRaceHUD.h"
#include "../RatRaceLobbySubsystem.h"
#include "../RatRacePlayerController.h"
#include "../SRatRaceMatchHUD.h"
#include "Blueprint/UserWidget.h"
#include "Blueprint/WidgetBlueprintGeneratedClass.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Button.h"
#include "Components/WidgetSwitcher.h"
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
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "Slate/SGameLayerManager.h"
#include "UObject/StrongObjectPtr.h"
#include "Widgets/SOverlay.h"

namespace
{
	constexpr EAutomationTestFlags ReturnToMenuTestFlags =
		EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter;

	struct FRatRaceReturnToMenuTestSession
	{
		~FRatRaceReturnToMenuTestSession()
		{
			Cleanup();
		}

		bool StartMenuWorld(FAutomationTestBase& Test)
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
			if (!Test.TestNotNull(TEXT("Menu test world created"), CurrentWorld))
			{
				Cleanup();
				return false;
			}

			PersistentViewport = NewObject<UGameViewportClient>(GEngine);
			Context->GameViewport = PersistentViewport;
			PersistentViewport->Init(*Context, GameInstance, false);
			AttachViewportOverlay(PersistentViewport);
			CurrentWorld->GetWorldSettings()->DefaultGameMode = AGameModeBase::StaticClass();

			if (!BeginPlayCurrentWorld(Test))
			{
				Cleanup();
				return false;
			}

			if (!Test.TestTrue(TEXT("Create initial primary local player 0"), GameInstance->TryJoinNextPlayer()))
			{
				Cleanup();
				return false;
			}

			return true;
		}

		void SimulateMenuUIOnlyMode()
		{
			if (!PersistentViewport || !CurrentWorld)
			{
				return;
			}

			if (APlayerController* MenuPC = CurrentWorld->GetFirstPlayerController())
			{
				MenuPC->SetShowMouseCursor(true);
				FInputModeUIOnly UIOnly;
				UIOnly.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
				MenuPC->SetInputMode(UIOnly);
			}

			PersistentViewport->SetIgnoreInput(true);
			PersistentViewport->SetMouseLockMode(EMouseLockMode::DoNotLock);
			PersistentViewport->SetMouseCaptureMode(EMouseCaptureMode::NoCapture);
		}

		bool TransitionToWorldPreservingViewport(
			FAutomationTestBase& Test,
			TSubclassOf<AGameModeBase> NextGameModeClass,
			TFunctionRef<void()> AfterEndPlayChecks = []() {})
		{
			if (!Test.TestNotNull(TEXT("GameInstance valid"), GameInstance) ||
				!Test.TestNotNull(TEXT("CurrentWorld valid"), CurrentWorld) ||
				!Test.TestNotNull(TEXT("PersistentViewport valid"), PersistentViewport))
			{
				return false;
			}

			FWorldContext* Context = GameInstance->GetWorldContext();
			if (!Test.TestNotNull(TEXT("WorldContext valid"), Context))
			{
				return false;
			}

			UWorld* OldWorld = CurrentWorld;
			{
				UWorld* PreviousGWorld = GWorld;
				GWorld = OldWorld;
				EndPlayActors(OldWorld, EEndPlayReason::LevelTransition);
				GWorld = PreviousGWorld;
			}

			AfterEndPlayChecks();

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

			{
				UWorld* PreviousGWorld = GWorld;
				GWorld = OldWorld;
				OldWorld->CleanupWorld();
				GWorld = PreviousGWorld;
			}

			UWorld* NextWorld = UWorld::CreateWorld(EWorldType::Game, false);
			if (!Test.TestNotNull(TEXT("Next world created"), NextWorld))
			{
				OldWorld->DestroyWorld(false);
				CurrentWorld = nullptr;
				return false;
			}

			NextWorld->SetGameInstance(GameInstance);
			Context->SetCurrentWorld(NextWorld);
			Context->TravelURL.Reset();
			PersistentViewport->Init(*Context, GameInstance, false);
			AttachViewportOverlay(PersistentViewport);
			for (ULocalPlayer* LocalPlayer : GameInstance->GetLocalPlayers())
			{
				if (LocalPlayer)
				{
					LocalPlayer->ViewportClient = PersistentViewport;
				}
			}

			OldWorld->DestroyWorld(false);
			CurrentWorld = NextWorld;

			NextWorld->GetWorldSettings()->DefaultGameMode = NextGameModeClass;
			if (!BeginPlayCurrentWorld(Test))
			{
				return false;
			}

			UWorld* PreviousGWorld = GWorld;
			GWorld = NextWorld;
			for (ULocalPlayer* LocalPlayer : GameInstance->GetLocalPlayers())
			{
				FString Error;
				const bool bSpawned = LocalPlayer && LocalPlayer->SpawnPlayActor(TEXT(""), Error, NextWorld);
				if (!Test.TestTrue(FString::Printf(TEXT("Spawn player actor in transitioned world: %s"), *Error), bSpawned))
				{
					GWorld = PreviousGWorld;
					return false;
				}
			}
			GWorld = PreviousGWorld;

			TickWorld(0.016f);
			TickWorld(0.016f);
			return true;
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

		bool AdvanceToPhase(FAutomationTestBase& Test, ARatRaceGameMode* Mode, ERatRaceMatchPhase Phase)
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

		bool PlayAllRoundsToMatchResults(FAutomationTestBase& Test, ARatRaceGameMode* Mode)
		{
			if (!Test.TestNotNull(TEXT("GameMode valid before playing rounds"), Mode))
			{
				return false;
			}

			const int32 TotalRounds = Mode->GetTotalRounds();
			for (int32 Round = 1; Round <= TotalRounds; ++Round)
			{
				if (Mode->GetMatchPhase() != ERatRaceMatchPhase::Playing)
				{
					if (!AdvanceToPhase(Test, Mode, ERatRaceMatchPhase::Playing))
					{
						return false;
					}
				}

				Mode->FinishCurrentRound();
				TickWorld(0.016f);

				const ERatRaceMatchPhase TargetPhase = Round < TotalRounds
					? ERatRaceMatchPhase::Countdown
					: ERatRaceMatchPhase::MatchResults;
				if (!AdvanceToPhase(Test, Mode, TargetPhase))
				{
					return false;
				}
			}

			return true;
		}

		ARatRacePlayerController* GetArenaPlayerController(int32 PlayerIndex) const
		{
			if (!GameInstance || !CurrentWorld)
			{
				return nullptr;
			}

			const TArray<ULocalPlayer*>& LocalPlayers = GameInstance->GetLocalPlayers();
			return LocalPlayers.IsValidIndex(PlayerIndex) && LocalPlayers[PlayerIndex]
				? Cast<ARatRacePlayerController>(LocalPlayers[PlayerIndex]->GetPlayerController(CurrentWorld))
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
			if (!GameInstance)
			{
				DetachViewportOverlay();
				PersistentViewport = nullptr;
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
			PersistentViewport = nullptr;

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
		UGameViewportClient* PersistentViewport = nullptr;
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

		bool BeginPlayCurrentWorld(FAutomationTestBase& Test)
		{
			if (!Test.TestNotNull(TEXT("CurrentWorld valid before BeginPlay"), CurrentWorld))
			{
				return false;
			}

			UWorld* PreviousGWorld = GWorld;
			GWorld = CurrentWorld;
			const FURL URL;
			const bool bGameModeSet = CurrentWorld->SetGameMode(URL);
			if (!Test.TestTrue(TEXT("World created AuthGameMode"), bGameModeSet))
			{
				GWorld = PreviousGWorld;
				return false;
			}
			CurrentWorld->InitializeActorsForPlay(URL);
			CurrentWorld->BeginPlay();
			GWorld = PreviousGWorld;
			return true;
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
	FRatRaceTaskReturnToMainMenuGatingAndTravelTest,
	"RatRace.Task.T77bd94c164353f5d.ReturnToMainMenuGatingAndTravel",
	ReturnToMenuTestFlags)

bool FRatRaceTaskReturnToMainMenuGatingAndTravelTest::RunTest(const FString& Parameters)
{
	FRatRaceReturnToMenuTestSession Session;
	if (!Session.StartMenuWorld(*this))
	{
		return false;
	}

	// Prepare a confirmed 2-player roster in the lobby and transition to the arena.
	if (!TestTrue(TEXT("Select Cat Paws mini-game"),
			Session.GameInstance->SetSelectedMiniGame(TEXT("/Game/coop/maps/L_RatRace"), FText::FromString(TEXT("Cat Paws")))) ||
		!TestTrue(TEXT("Join player 2"), Session.GameInstance->TryJoinNextPlayer()) ||
		!TestTrue(TEXT("Ready player 1"), Session.GameInstance->SetPlayerReady(0, true)) ||
		!TestTrue(TEXT("Ready player 2"), Session.GameInstance->SetPlayerReady(1, true)) ||
		!TestTrue(TEXT("Confirm 2-player lobby roster"), Session.GameInstance->ConfirmLobbyRoster()))
	{
		return false;
	}

	if (!Session.TransitionToWorldPreservingViewport(*this, ARatRaceGameMode::StaticClass()))
	{
		return false;
	}

	ARatRaceGameMode* Mode = Cast<ARatRaceGameMode>(Session.CurrentWorld->GetAuthGameMode());
	ARatRacePlayerController* PC0 = Session.GetArenaPlayerController(0);
	ARatRacePlayerController* PC1 = Session.GetArenaPlayerController(1);
	ARatRaceHUD* PrimaryHud = PC0 ? Cast<ARatRaceHUD>(PC0->GetHUD()) : nullptr;
	FWorldContext* Context = Session.GameInstance->GetWorldContext();

	if (!TestNotNull(TEXT("Arena GameMode valid"), Mode) ||
		!TestNotNull(TEXT("Player 0 controller valid"), PC0) ||
		!TestNotNull(TEXT("Player 1 controller valid"), PC1) ||
		!TestNotNull(TEXT("Primary HUD valid"), PrimaryHud) ||
		!TestNotNull(TEXT("WorldContext valid"), Context))
	{
		return false;
	}

	// 1. Default MainMenuMapPath points to existing /Game/UI/Maps/L_MainMenu.
	const FString ExpectedMenuMap(TEXT("/Game/UI/Maps/L_MainMenu"));
	TestEqual(TEXT("Default MainMenuMapPath is /Game/UI/Maps/L_MainMenu"), Mode->GetMainMenuMapPath(), ExpectedMenuMap);
	FString MenuMapFilename;
	TestTrue(TEXT("MainMenuMapPath resolves to an existing .umap package"),
		FPackageName::DoesPackageExist(Mode->GetMainMenuMapPath(), &MenuMapFilename) &&
		FPaths::GetExtension(MenuMapFilename, true) == FPackageName::GetMapPackageExtension());

	// 2. Player controllers register return-to-menu bindings (Gamepad B for all, M + Esc for player 0 only).
	TestTrue(TEXT("Player 0 has gameplay mapping context"), PC0->HasGameplayMappingContext());
	TestTrue(TEXT("Player 1 has gameplay mapping context"), PC1->HasGameplayMappingContext());
	TestTrue(TEXT("Player 0 registers Gamepad B, M, and Escape return-to-menu mappings"), PC0->HasReturnToMenuMappings());
	TestTrue(TEXT("Player 1 registers Gamepad B only return-to-menu mapping"), PC1->HasReturnToMenuMappings());

	// 3. Countdown phase: return-to-menu is blocked and ReturnToMenuHint is empty.
	TestEqual(TEXT("Initial phase is Countdown"), Mode->GetMatchPhase(), ERatRaceMatchPhase::Countdown);
	TestTrue(TEXT("ReturnToMenuHint empty in Countdown"), PrimaryHud->GetCachedHudState().ReturnToMenuHint.IsEmpty());
	TestFalse(TEXT("GameMode::ReturnToMainMenu blocked in Countdown"), Mode->ReturnToMainMenu());
	TestFalse(TEXT("PC0::RequestReturnToMainMenu blocked in Countdown"), PC0->RequestReturnToMainMenu());
	TestFalse(TEXT("Returning flag stays false in Countdown"), Mode->IsReturningToMainMenu());
	TestTrue(TEXT("TravelURL stays empty in Countdown"), Context->TravelURL.IsEmpty());
	TestTrue(TEXT("Confirmed lobby roster untouched in Countdown"), Session.GameInstance->HasConfirmedLobbyRoster());

	// 4. Playing phase: return-to-menu is blocked and ReturnToMenuHint is empty.
	if (!Session.AdvanceToPhase(*this, Mode, ERatRaceMatchPhase::Playing))
	{
		return false;
	}
	TestTrue(TEXT("ReturnToMenuHint empty in Playing"), PrimaryHud->GetCachedHudState().ReturnToMenuHint.IsEmpty());
	TestFalse(TEXT("GameMode::ReturnToMainMenu blocked in Playing"), Mode->ReturnToMainMenu());
	TestFalse(TEXT("PC1::RequestReturnToMainMenu blocked in Playing"), PC1->RequestReturnToMainMenu());
	TestFalse(TEXT("Returning flag stays false in Playing"), Mode->IsReturningToMainMenu());
	TestTrue(TEXT("TravelURL stays empty in Playing"), Context->TravelURL.IsEmpty());
	TestTrue(TEXT("Confirmed lobby roster untouched in Playing"), Session.GameInstance->HasConfirmedLobbyRoster());

	// 5. RoundResults phase: return-to-menu is blocked and ReturnToMenuHint is empty.
	Mode->FinishCurrentRound();
	Session.TickWorld(0.016f);
	TestEqual(TEXT("Phase is RoundResults"), Mode->GetMatchPhase(), ERatRaceMatchPhase::RoundResults);
	TestTrue(TEXT("ReturnToMenuHint empty in RoundResults"), PrimaryHud->GetCachedHudState().ReturnToMenuHint.IsEmpty());
	TestFalse(TEXT("GameMode::ReturnToMainMenu blocked in RoundResults"), Mode->ReturnToMainMenu());
	TestFalse(TEXT("PC0::RequestReturnToMainMenu blocked in RoundResults"), PC0->RequestReturnToMainMenu());
	TestFalse(TEXT("Returning flag stays false in RoundResults"), Mode->IsReturningToMainMenu());
	TestTrue(TEXT("TravelURL stays empty in RoundResults"), Context->TravelURL.IsEmpty());
	TestTrue(TEXT("Confirmed lobby roster untouched in RoundResults"), Session.GameInstance->HasConfirmedLobbyRoster());

	// Complete remaining rounds to reach MatchResults.
	for (int32 Round = 2; Round <= Mode->GetTotalRounds(); ++Round)
	{
		if (!Session.AdvanceToPhase(*this, Mode, ERatRaceMatchPhase::Countdown) ||
			!Session.AdvanceToPhase(*this, Mode, ERatRaceMatchPhase::Playing))
		{
			return false;
		}
		Mode->FinishCurrentRound();
		Session.TickWorld(0.016f);
	}
	if (!Session.AdvanceToPhase(*this, Mode, ERatRaceMatchPhase::MatchResults))
	{
		return false;
	}

	// 6. MatchResults HUD hints & HitTestInvisible root widget.
	{
		const FRatRaceMatchHudState& HudState = PrimaryHud->GetCachedHudState();
		TestFalse(TEXT("RematchHint populated in MatchResults"), HudState.RematchHint.IsEmpty());
		TestFalse(TEXT("ReturnToMenuHint populated in MatchResults"), HudState.ReturnToMenuHint.IsEmpty());
		if (TestTrue(TEXT("Primary HUD widget valid in MatchResults"), PrimaryHud->GetHudWidget().IsValid()))
		{
			TestTrue(TEXT("SRatRaceMatchHUD root stays HitTestInvisible"),
				PrimaryHud->GetHudWidget()->GetVisibility() == EVisibility::HitTestInvisible);
			const FString OverlayHints = PrimaryHud->GetHudWidget()->GetOverlayHintText().ToString();
			TestTrue(TEXT("OverlayHintText includes RematchHint"), OverlayHints.Contains(HudState.RematchHint.ToString()));
			TestTrue(TEXT("OverlayHintText includes ReturnToMenuHint"), OverlayHints.Contains(HudState.ReturnToMenuHint.ToString()));
		}
	}

	// 7. StartNextMatch clears ReturnToMenuHint, then reach MatchResults again.
	TestTrue(TEXT("StartNextMatch succeeds from MatchResults"), Mode->StartNextMatch());
	Session.TickWorld(0.016f);
	TestEqual(TEXT("Rematch returns to Countdown"), Mode->GetMatchPhase(), ERatRaceMatchPhase::Countdown);
	TestTrue(TEXT("ReturnToMenuHint cleared after StartNextMatch"), PrimaryHud->GetCachedHudState().ReturnToMenuHint.IsEmpty());

	if (!Session.PlayAllRoundsToMatchResults(*this, Mode))
	{
		return false;
	}

	// 8. Empty or nonexistent MainMenuMapPath in MatchResults fails cleanly without setting return flag or travel.
	Mode->SetMainMenuMapPath(TEXT(""));
	TestFalse(TEXT("ReturnToMainMenu fails with empty map path"), Mode->ReturnToMainMenu());
	TestFalse(TEXT("Returning flag stays false after empty map path"), Mode->IsReturningToMainMenu());
	TestTrue(TEXT("TravelURL stays empty after empty map path"), Context->TravelURL.IsEmpty());
	TestTrue(TEXT("Lobby roster stays confirmed after empty map path"), Session.GameInstance->HasConfirmedLobbyRoster());

	Mode->SetMainMenuMapPath(TEXT("/Game/UI/Maps/L_NonExistentMenuMap"));
	TestFalse(TEXT("RequestReturnToMainMenu fails with nonexistent map path"), PC0->RequestReturnToMainMenu());
	TestFalse(TEXT("Returning flag stays false after nonexistent map path"), Mode->IsReturningToMainMenu());
	TestTrue(TEXT("TravelURL stays empty after nonexistent map path"), Context->TravelURL.IsEmpty());
	TestTrue(TEXT("Lobby roster stays confirmed after nonexistent map path"), Session.GameInstance->HasConfirmedLobbyRoster());

	// 9. Valid MainMenuMapPath in MatchResults initiates absolute travel, resets lobby state (removing extra players), and blocks repeated calls.
	Mode->SetMainMenuMapPath(ExpectedMenuMap);
	TestTrue(TEXT("ReturnToMainMenu succeeds in MatchResults"), PC0->RequestReturnToMainMenu());
	TestTrue(TEXT("Returning flag set after ReturnToMainMenu"), Mode->IsReturningToMainMenu());
	TestEqual(TEXT("WorldContext TravelURL set to /Game/UI/Maps/L_MainMenu"), Context->TravelURL, ExpectedMenuMap);
	TestEqual(TEXT("WorldContext TravelType is TRAVEL_Absolute"), Context->TravelType, TRAVEL_Absolute);
	TestEqual(TEXT("Extra local players removed leaving primary player 0"), Session.GameInstance->GetJoinedPlayerCount(), 1);
	TestFalse(TEXT("Extra controller PC1 destroyed on return"), IsValid(PC1));
	TestFalse(TEXT("Confirmed lobby roster cleared on return"), Session.GameInstance->HasConfirmedLobbyRoster());
	TestEqual(TEXT("Confirmed player count reset to 0"), Session.GameInstance->GetConfirmedPlayerCount(), 0);
	TestEqual(TEXT("Ready player count reset to 0"), Session.GameInstance->GetReadyPlayerCount(), 0);
	TestFalse(TEXT("Player 0 readiness reset"), Session.GameInstance->IsPlayerReady(0));
	TestFalse(TEXT("Player 1 readiness reset"), Session.GameInstance->IsPlayerReady(1));
	TestFalse(TEXT("Selected mini-game cleared on return"), Session.GameInstance->HasValidSelectedMiniGame());

	// Repeated return and rematch calls are blocked once travel has started.
	TestFalse(TEXT("Second ReturnToMainMenu call blocked"), Mode->ReturnToMainMenu());
	TestFalse(TEXT("Second RequestReturnToMainMenu call blocked"), PC0->RequestReturnToMainMenu());
	TestFalse(TEXT("StartNextMatch blocked after ReturnToMainMenu"), Mode->StartNextMatch());
	TestEqual(TEXT("Phase stays MatchResults after blocked StartNextMatch"), Mode->GetMatchPhase(), ERatRaceMatchPhase::MatchResults);

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FRatRaceTaskMatchResultsToMainMenuRoundTripTest,
	"RatRace.Task.T77bd94c164353f5d.MatchResultsToMainMenuRoundTrip",
	ReturnToMenuTestFlags)

bool FRatRaceTaskMatchResultsToMainMenuRoundTripTest::RunTest(const FString& Parameters)
{
	FRatRaceReturnToMenuTestSession Session;
	if (!Session.StartMenuWorld(*this))
	{
		return false;
	}

	UGameViewportClient* InitialViewport = Session.PersistentViewport;

	// Load WBP_MainMenu and prepare a 2-player lobby session.
	UWidgetBlueprintGeneratedClass* MenuClass = LoadObject<UWidgetBlueprintGeneratedClass>(
		nullptr, TEXT("/Game/UI/Blueprints/WBP_MainMenu.WBP_MainMenu_C"));
	if (!TestNotNull(TEXT("WBP_MainMenu class loaded"), MenuClass))
	{
		return false;
	}

	APlayerController* MenuPC = Session.CurrentWorld->GetFirstPlayerController();
	UUserWidget* MenuWidget = MenuPC ? CreateWidget<UUserWidget>(MenuPC, MenuClass) : nullptr;
	TStrongObjectPtr<UUserWidget> MenuWidgetGuard(MenuWidget);
	URatRaceLobbySubsystem* InitialLobby = Session.CurrentWorld->GetSubsystem<URatRaceLobbySubsystem>();
	if (!TestNotNull(TEXT("Initial menu PC valid"), MenuPC) ||
		!TestNotNull(TEXT("Initial WBP_MainMenu created"), MenuWidget) ||
		!TestNotNull(TEXT("Initial URatRaceLobbySubsystem valid"), InitialLobby) ||
		!TestTrue(TEXT("Lobby attaches to initial WBP_MainMenu"), InitialLobby->AttachToMainMenu(MenuWidget)))
	{
		return false;
	}

	UWidgetSwitcher* InitialSwitcher = Cast<UWidgetSwitcher>(MenuWidget->WidgetTree->FindWidget(TEXT("PageSwitcher")));
	if (!TestNotNull(TEXT("Initial PageSwitcher valid"), InitialSwitcher))
	{
		return false;
	}
	InitialSwitcher->SetActiveWidgetIndex(1);
	Session.TickWorld(0.016f);

	Session.SimulateMenuUIOnlyMode();

	if (!TestTrue(TEXT("Join player 2 in initial lobby"), InitialLobby->HandleJoinNextPlayer()) ||
		!TestTrue(TEXT("Ready player 1 in initial lobby"), InitialLobby->HandleTogglePlayerReady(0)) ||
		!TestTrue(TEXT("Ready player 2 in initial lobby"), InitialLobby->HandleTogglePlayerReady(1)) ||
		!TestTrue(TEXT("Initial Start Match button enabled"), InitialLobby->GetStartMatchButton()->GetIsEnabled()) ||
		!TestTrue(TEXT("Confirm 2-player roster before arena"), Session.GameInstance->ConfirmLobbyRoster()))
	{
		return false;
	}

	// Transition Menu -> Arena preserving the same UGameViewportClient.
	MenuWidgetGuard.Reset();
	if (!Session.TransitionToWorldPreservingViewport(*this, ARatRaceGameMode::StaticClass()))
	{
		return false;
	}

	TestEqual(TEXT("Same UGameViewportClient preserved on Menu -> Arena"), Session.PersistentViewport, InitialViewport);

	ARatRaceGameMode* Mode = Cast<ARatRaceGameMode>(Session.CurrentWorld->GetAuthGameMode());
	ARatRacePlayerController* PC0 = Session.GetArenaPlayerController(0);
	ARatRacePlayerController* PC1 = Session.GetArenaPlayerController(1);
	ARatRaceHUD* PrimaryHud = PC0 ? Cast<ARatRaceHUD>(PC0->GetHUD()) : nullptr;
	FWorldContext* Context = Session.GameInstance->GetWorldContext();

	if (!TestNotNull(TEXT("Arena GameMode valid"), Mode) ||
		!TestNotNull(TEXT("Arena PC0 valid"), PC0) ||
		!TestNotNull(TEXT("Arena PC1 valid"), PC1) ||
		!TestNotNull(TEXT("Arena primary HUD valid"), PrimaryHud) ||
		!TestNotNull(TEXT("WorldContext valid"), Context))
	{
		return false;
	}

	TestEqual(TEXT("Arena active player count is 2"), Mode->GetActivePlayerCount(), 2);
	TestTrue(TEXT("Primary HUD widget mounted on arena"), PrimaryHud->IsHudWidgetMounted());
	TestEqual(TEXT("Viewport overlay has 1 mounted HUD widget"), Session.GetMountedOverlayWidgetCount(), 1);
	TestTrue(TEXT("PC0 has gameplay mapping context on arena"), PC0->HasGameplayMappingContext());
	TestTrue(TEXT("PC1 has gameplay mapping context on arena"), PC1->HasGameplayMappingContext());

	// Play 3 rounds to reach MatchResults.
	if (!Session.PlayAllRoundsToMatchResults(*this, Mode))
	{
		return false;
	}

	// Return to main menu via ARatRacePlayerController.
	TestTrue(TEXT("PC0 initiates return to main menu from MatchResults"), PC0->RequestReturnToMainMenu());
	TestEqual(TEXT("TravelURL targets L_MainMenu"), Context->TravelURL, FString(TEXT("/Game/UI/Maps/L_MainMenu")));
	TestEqual(TEXT("TravelType is TRAVEL_Absolute"), Context->TravelType, TRAVEL_Absolute);

	// Transition Arena -> Menu preserving the same UGameViewportClient and verify EndPlay cleanup.
	bool bHudUnmountedOnEndPlay = false;
	bool bHudWidgetReleasedOnEndPlay = false;
	int32 OverlayWidgetCountAfterEndPlay = -1;
	bool bPC0ContextRemovedOnEndPlay = false;
	bool bPC1ContextRemovedOnEndPlay = false;

	if (!Session.TransitionToWorldPreservingViewport(
		*this,
		AGameModeBase::StaticClass(),
		[&]()
		{
			bHudUnmountedOnEndPlay = !PrimaryHud->IsHudWidgetMounted();
			bHudWidgetReleasedOnEndPlay = !PrimaryHud->GetHudWidget().IsValid();
			OverlayWidgetCountAfterEndPlay = Session.GetMountedOverlayWidgetCount();
			bPC0ContextRemovedOnEndPlay = !PC0->HasGameplayMappingContext();
			bPC1ContextRemovedOnEndPlay = !PC1->HasGameplayMappingContext();
		}))
	{
		return false;
	}

	TestEqual(TEXT("Same UGameViewportClient preserved on Arena -> Menu"), Session.PersistentViewport, InitialViewport);
	TestTrue(TEXT("ARatRaceHUD unmounts widget on EndPlay"), bHudUnmountedOnEndPlay);
	TestTrue(TEXT("ARatRaceHUD releases Slate widget on EndPlay"), bHudWidgetReleasedOnEndPlay);
	TestEqual(TEXT("Viewport overlay removes HUD widget on EndPlay"), OverlayWidgetCountAfterEndPlay, 0);
	TestTrue(TEXT("PC0 removes Enhanced Input mapping context on EndPlay"), bPC0ContextRemovedOnEndPlay);
	TestTrue(TEXT("PC1 removes Enhanced Input mapping context on EndPlay"), bPC1ContextRemovedOnEndPlay);

	// Verify CoopGameInstance reset readiness, confirmed roster, selected mini-game, and extra local players (keeping primary player 0).
	TestEqual(TEXT("Extra local players cleared leaving primary player 0 in menu"), Session.GameInstance->GetJoinedPlayerCount(), 1);
	TestEqual(TEXT("Ready player count is 0 on return to menu"), Session.GameInstance->GetReadyPlayerCount(), 0);
	TestFalse(TEXT("Player 0 is not ready on return to menu"), Session.GameInstance->IsPlayerReady(0));
	TestFalse(TEXT("Player 1 is no longer joined or ready on return to menu"), Session.GameInstance->IsPlayerReady(1));
	TestFalse(TEXT("Confirmed lobby roster flag cleared on return to menu"), Session.GameInstance->HasConfirmedLobbyRoster());
	TestEqual(TEXT("Confirmed player count is 0 on return to menu"), Session.GameInstance->GetConfirmedPlayerCount(), 0);
	TestFalse(TEXT("Selected mini-game cleared before menu re-attaches"), Session.GameInstance->HasValidSelectedMiniGame());
	TestFalse(TEXT("CanStartMatch is false until players join and ready up again"), Session.GameInstance->CanStartMatch());

	// Re-attach URatRaceLobbySubsystem to WBP_MainMenu in the returned menu world.
	APlayerController* ReturnedMenuPC = Session.CurrentWorld->GetFirstPlayerController();
	UUserWidget* ReturnedMenuWidget = ReturnedMenuPC ? CreateWidget<UUserWidget>(ReturnedMenuPC, MenuClass) : nullptr;
	TStrongObjectPtr<UUserWidget> ReturnedMenuWidgetGuard(ReturnedMenuWidget);
	URatRaceLobbySubsystem* ReturnedLobby = Session.CurrentWorld->GetSubsystem<URatRaceLobbySubsystem>();
	if (!TestNotNull(TEXT("Returned menu PC valid"), ReturnedMenuPC) ||
		!TestNotNull(TEXT("Returned WBP_MainMenu created"), ReturnedMenuWidget) ||
		!TestNotNull(TEXT("Returned URatRaceLobbySubsystem valid"), ReturnedLobby) ||
		!TestTrue(TEXT("Lobby subsystem re-attaches cleanly to WBP_MainMenu"), ReturnedLobby->AttachToMainMenu(ReturnedMenuWidget)))
	{
		return false;
	}

	UWidgetSwitcher* ReturnedSwitcher = Cast<UWidgetSwitcher>(ReturnedMenuWidget->WidgetTree->FindWidget(TEXT("PageSwitcher")));
	if (!TestNotNull(TEXT("Returned PageSwitcher valid"), ReturnedSwitcher) ||
		!TestNotNull(TEXT("Returned Start Match button valid"), ReturnedLobby->GetStartMatchButton()))
	{
		return false;
	}
	ReturnedSwitcher->SetActiveWidgetIndex(1);
	Session.TickWorld(0.016f);

	TestTrue(TEXT("Returned lobby recognizes active lobby page"), ReturnedLobby->IsOnLobbyPage());
	TestFalse(TEXT("Start Match button disabled with only 1 player"), ReturnedLobby->GetStartMatchButton()->GetIsEnabled());
	TestFalse(TEXT("HandleStartMatch blocked before new roster & readiness"), ReturnedLobby->HandleStartMatch());

	// Re-join Player 2, ready both players, and confirm a new match cleanly.
	TestTrue(TEXT("Player 1 readies up for next match"), ReturnedLobby->HandleTogglePlayerReady(0));
	TestFalse(TEXT("Start Match button still disabled with only 1 ready player"), ReturnedLobby->GetStartMatchButton()->GetIsEnabled());
	TestTrue(TEXT("Player 2 re-joins in returned lobby"), ReturnedLobby->HandleJoinNextPlayer());
	TestEqual(TEXT("Joined player count is 2 after re-join"), Session.GameInstance->GetJoinedPlayerCount(), 2);
	TestFalse(TEXT("Start Match button still disabled with 1/2 ready"), ReturnedLobby->GetStartMatchButton()->GetIsEnabled());
	TestTrue(TEXT("Player 2 readies up for next match"), ReturnedLobby->HandleTogglePlayerReady(1));
	TestTrue(TEXT("Start Match button re-enabled when 2/2 ready"), ReturnedLobby->GetStartMatchButton()->GetIsEnabled());
	TestTrue(TEXT("CanLaunchSelectedMiniGame true for new match"), Session.GameInstance->CanLaunchSelectedMiniGame());
	TestTrue(TEXT("Lobby can confirm roster for a new match"), Session.GameInstance->ConfirmLobbyRoster());
	TestTrue(TEXT("Confirmed lobby roster flag restored for new match"), Session.GameInstance->HasConfirmedLobbyRoster());
	TestEqual(TEXT("Confirmed player count is 2 for new match"), Session.GameInstance->GetConfirmedPlayerCount(), 2);

	return true;
}

#endif
