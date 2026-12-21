#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "../CoopGameInstance.h"
#include "../RatRaceCatPawsHazard.h"
#include "../RatRaceCharacter.h"
#include "../RatRaceGameMode.h"
#include "../RatRaceHUD.h"
#include "../RatRaceLobbySubsystem.h"
#include "../RatRacePlayerController.h"
#include "../RatRaceTailComponent.h"
#include "../SRatRaceMatchHUD.h"
#include "Blueprint/UserWidget.h"
#include "Blueprint/WidgetBlueprintGeneratedClass.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Button.h"
#include "Components/TextBlock.h"
#include "Components/WidgetSwitcher.h"
#include "CoreGlobals.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/WorldSettings.h"
#include "InputCoreTypes.h"
#include "Misc/AutomationTest.h"
#include "UObject/StrongObjectPtr.h"

namespace
{
	constexpr EAutomationTestFlags InputLobbyTestFlags =
		EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter;

	/**
	 * Test harness that keeps the SAME UGameViewportClient across a menu -> arena transition,
	 * reproducing real UEngine::LoadMap behavior (where UIOnly viewport flags persist unless cleared).
	 */
	struct FPersistentViewportTransitionSession
	{
		~FPersistentViewportTransitionSession()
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
			CurrentWorld->GetWorldSettings()->DefaultGameMode = AGameModeBase::StaticClass();

			if (!BeginPlayCurrentWorld(Test))
			{
				Cleanup();
				return false;
			}

			// Simulate standard player 0 present on L_MainMenu.
			if (!Test.TestTrue(TEXT("Create initial primary local player 0"), GameInstance->TryJoinNextPlayer()))
			{
				Cleanup();
				return false;
			}

			return true;
		}

		void SimulateMenuUIOnlyMode(FAutomationTestBase& Test)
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

			// Mirror the exact persistent UGameViewportClient state applied by FInputModeUIOnly::ApplyInputMode
			// in interactive PIE (even when headless tests have no SViewport).
			PersistentViewport->SetIgnoreInput(true);
			PersistentViewport->SetMouseLockMode(EMouseLockMode::DoNotLock);
			PersistentViewport->SetMouseCaptureMode(EMouseCaptureMode::NoCapture);

			Test.TestTrue(TEXT("Precondition: viewport ignores input in UIOnly menu"), PersistentViewport->IgnoreInput());
			Test.TestEqual(TEXT("Precondition: viewport mouse capture is NoCapture in UIOnly menu"),
				PersistentViewport->GetMouseCaptureMode(), EMouseCaptureMode::NoCapture);
			Test.TestEqual(TEXT("Precondition: viewport mouse lock is DoNotLock in UIOnly menu"),
				PersistentViewport->GetMouseLockMode(), EMouseLockMode::DoNotLock);
		}

		bool TransitionToArenaPreservingViewport(FAutomationTestBase& Test)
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

			// Detach old controllers just as UEngine::LoadMap does while keeping the SAME UGameViewportClient.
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
			// Re-point the SAME persistent UGameViewportClient to the new world (no reset of bIgnoreInput!).
			PersistentViewport->Init(*Context, GameInstance, false);
			for (ULocalPlayer* LocalPlayer : GameInstance->GetLocalPlayers())
			{
				if (LocalPlayer)
				{
					LocalPlayer->ViewportClient = PersistentViewport;
				}
			}

			OldWorld->DestroyWorld(false);
			CurrentWorld = ArenaWorld;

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

		void Cleanup()
		{
			if (!GameInstance)
			{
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

	private:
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
	FRatRaceMenuToArenaInputRecoveryTest,
	"RatRace.Input.MenuToArenaRecovery",
	InputLobbyTestFlags)

bool FRatRaceMenuToArenaInputRecoveryTest::RunTest(const FString& Parameters)
{
	FPersistentViewportTransitionSession Session;
	if (!Session.StartMenuWorld(*this))
	{
		return false;
	}

	// Put persistent viewport into the exact UIOnly state left behind by BP_MainMenuBootstrap.
	Session.SimulateMenuUIOnlyMode(*this);

	// Join second player and confirm a 2-player roster before transitioning.
	if (!TestTrue(TEXT("Join player 2 in menu"), Session.GameInstance->TryJoinNextPlayer()) ||
		!TestTrue(TEXT("Ready player 1"), Session.GameInstance->SetPlayerReady(0, true)) ||
		!TestTrue(TEXT("Ready player 2"), Session.GameInstance->SetPlayerReady(1, true)) ||
		!TestTrue(TEXT("Confirm 2-player roster"), Session.GameInstance->ConfirmLobbyRoster()))
	{
		return false;
	}

	if (!Session.TransitionToArenaPreservingViewport(*this))
	{
		return false;
	}

	ARatRaceGameMode* Mode = Cast<ARatRaceGameMode>(Session.CurrentWorld->GetAuthGameMode());
	if (!TestNotNull(TEXT("Arena GameMode valid"), Mode))
	{
		return false;
	}

	ARatRacePlayerController* PC0 = Cast<ARatRacePlayerController>(
		Session.GameInstance->GetLocalPlayers()[0]->GetPlayerController(Session.CurrentWorld));
	if (!TestNotNull(TEXT("Player 0 has ARatRacePlayerController"), PC0))
	{
		return false;
	}

	// Core regression assertions: persistent viewport must no longer ignore input or stay stuck in UIOnly capture/lock.
	TestFalse(TEXT("Viewport IgnoreInput cleared after menu -> arena transition"), Session.PersistentViewport->IgnoreInput());
	TestEqual(TEXT("Viewport MouseCaptureMode restored for gameplay"),
		Session.PersistentViewport->GetMouseCaptureMode(),
		EMouseCaptureMode::CapturePermanently_IncludingInitialMouseDown);
	TestEqual(TEXT("Viewport MouseLockMode restored for gameplay"),
		Session.PersistentViewport->GetMouseLockMode(),
		EMouseLockMode::LockOnCapture);
	TestFalse(TEXT("Mouse cursor hidden on arena"), PC0->ShouldShowMouseCursor());
	TestTrue(TEXT("Player 0 Enhanced Input mapping context registered"), PC0->HasGameplayMappingContext());
	TestTrue(TEXT("Player 0 keyboard mappings (W/Space/E) present"), PC0->HasKeyboardMappings());

	// Advance Countdown -> Playing and verify movement, jump, and tail grab/release work.
	if (!Session.AdvanceToPhase(*this, Mode, ERatRaceMatchPhase::Playing))
	{
		return false;
	}

	TestFalse(TEXT("Player 0 move input unlocked in Playing"), PC0->IsMoveInputIgnored());
	ARatRaceCharacter* Rat0 = Cast<ARatRaceCharacter>(PC0->GetPawn());
	ARatRacePlayerController* PC1 = Cast<ARatRacePlayerController>(
		Session.GameInstance->GetLocalPlayers()[1]->GetPlayerController(Session.CurrentWorld));
	ARatRaceCharacter* Rat1 = PC1 ? Cast<ARatRaceCharacter>(PC1->GetPawn()) : nullptr;
	if (!TestNotNull(TEXT("Rat 0 valid"), Rat0) || !TestNotNull(TEXT("Rat 1 valid"), Rat1))
	{
		return false;
	}

	const FVector BeforeMove = Rat0->GetActorLocation();
	for (int32 Frame = 0; Frame < 8; ++Frame)
	{
		Rat0->AddMovementInput(FVector::ForwardVector, 1.0f);
		Session.TickWorld(0.02f);
	}
	TestTrue(TEXT("Player 0 rat moves after menu -> arena transition"), Rat0->GetActorLocation().X > BeforeMove.X + 1.f);

	Rat0->Jump();
	Session.TickWorld(0.05f);
	TestTrue(TEXT("Player 0 rat can jump after menu -> arena transition"),
		Rat0->GetCharacterMovement()->IsFalling() || Rat0->GetVelocity().Z > 0.f);
	Rat0->StopJumping();

	// Tail grab and release after menu transition.
	Rat0->SetActorLocationAndRotation(FVector(0.f, -1800.f, 100.f), FRotator::ZeroRotator);
	Rat1->SetActorLocationAndRotation(FVector(200.f, -1800.f, 100.f), FRotator::ZeroRotator);
	const FVector DesiredTailLoc = Rat0->GetTail()->GetGrabPointLocation() + FVector::ForwardVector * 90.f;
	Rat1->SetActorLocation(Rat1->GetActorLocation() + DesiredTailLoc - Rat1->GetTail()->GetComponentLocation());
	TestTrue(TEXT("Tail grab works after menu transition"), Rat0->GetTail()->TryGrab());
	Rat0->GetTail()->Release();
	TestFalse(TEXT("Tail release works after menu transition"), Rat0->GetTail()->IsHoldingTail());

	// Finish all 3 rounds and verify MatchResults keeps viewport accepting rematch input.
	for (int32 Round = 1; Round <= 3; ++Round)
	{
		if (Mode->GetMatchPhase() != ERatRaceMatchPhase::Playing)
		{
			if (!Session.AdvanceToPhase(*this, Mode, ERatRaceMatchPhase::Playing))
			{
				return false;
			}
		}
		Mode->FinishCurrentRound();
		if (!Session.AdvanceToPhase(*this, Mode, Round < 3 ? ERatRaceMatchPhase::Countdown : ERatRaceMatchPhase::MatchResults))
		{
			return false;
		}
	}

	TestFalse(TEXT("Viewport IgnoreInput remains false in MatchResults"), Session.PersistentViewport->IgnoreInput());
	TestTrue(TEXT("Rematch succeeds from MatchResults"), Mode->StartNextMatch());
	TestEqual(TEXT("Rematch restarts at Round 1"), Mode->GetCurrentRound(), 1);
	TestEqual(TEXT("Rematch restarts in Countdown"), Mode->GetMatchPhase(), ERatRaceMatchPhase::Countdown);

	// EndPlay cleans up Enhanced Input mapping context cleanly.
	PC0->RouteEndPlay(EEndPlayReason::LevelTransition);
	TestFalse(TEXT("Player 0 removes Enhanced Input mapping context on EndPlay"), PC0->HasGameplayMappingContext());

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FRatRaceMainMenuLobbyIntegrationTest,
	"RatRace.Menu.LobbyIntegrationAndStartGating",
	InputLobbyTestFlags)

bool FRatRaceMainMenuLobbyIntegrationTest::RunTest(const FString& Parameters)
{
	FPersistentViewportTransitionSession Session;
	if (!Session.StartMenuWorld(*this))
	{
		return false;
	}

	UWidgetBlueprintGeneratedClass* MenuClass = LoadObject<UWidgetBlueprintGeneratedClass>(
		nullptr, TEXT("/Game/UI/Blueprints/WBP_MainMenu.WBP_MainMenu_C"));
	if (!TestNotNull(TEXT("WBP_MainMenu class loaded"), MenuClass))
	{
		return false;
	}

	APlayerController* MenuPC = Session.CurrentWorld->GetFirstPlayerController();
	if (!TestNotNull(TEXT("Menu PlayerController exists"), MenuPC))
	{
		return false;
	}

	UUserWidget* MenuWidget = CreateWidget<UUserWidget>(MenuPC, MenuClass);
	if (!TestNotNull(TEXT("WBP_MainMenu instantiated"), MenuWidget))
	{
		return false;
	}
	TStrongObjectPtr<UUserWidget> MenuWidgetGuard(MenuWidget);

	URatRaceLobbySubsystem* LobbySubsystem = Session.CurrentWorld->GetSubsystem<URatRaceLobbySubsystem>();
	if (!TestNotNull(TEXT("URatRaceLobbySubsystem active in game world"), LobbySubsystem))
	{
		return false;
	}

	if (!TestTrue(TEXT("Lobby subsystem attaches cleanly to authored WBP_MainMenu"), LobbySubsystem->AttachToMainMenu(MenuWidget)))
	{
		return false;
	}

	// Switch to Page_Levels (index 1) where mini-games and lobby live.
	UWidgetSwitcher* PageSwitcher = Cast<UWidgetSwitcher>(MenuWidget->WidgetTree->FindWidget(TEXT("PageSwitcher")));
	if (!TestNotNull(TEXT("WBP_MainMenu has PageSwitcher"), PageSwitcher))
	{
		return false;
	}
	PageSwitcher->SetActiveWidgetIndex(1);
	Session.TickWorld(0.016f);

	TestTrue(TEXT("Lobby recognizes active lobby page"), LobbySubsystem->IsOnLobbyPage());
	TestEqual(TEXT("All 5 mini-game cards discovered"), LobbySubsystem->GetDiscoveredMiniGameCardCount(), 5);
	TestEqual(TEXT("Cat Paws card auto-selected"), LobbySubsystem->GetSelectedMiniGameCardIndex(), 0);
	TestEqual(TEXT("GameInstance selected map is L_RatRace"),
		Session.GameInstance->GetSelectedLevelMapPath(), FString(TEXT("/Game/coop/maps/L_RatRace")));
	TestNotNull(TEXT("Lobby panel constructed inside WBP_MainMenu"), LobbySubsystem->GetLobbyPanelRoot());
	TestNotNull(TEXT("Join button constructed"), LobbySubsystem->GetJoinButton());
	TestNotNull(TEXT("Start Match button constructed"), LobbySubsystem->GetStartMatchButton());

	// Card 2 (Plague Rat) is now playable, while Card 3 remains unimplemented and must be rejected cleanly.
	TestTrue(TEXT("Selecting Plague Rat card 2 succeeds"), LobbySubsystem->SelectMiniGameCard(1));
	TestEqual(TEXT("GameInstance selected map switches to L_PlagueRat"),
		Session.GameInstance->GetSelectedLevelMapPath(), FString(TEXT("/Game/coop/maps/L_PlagueRat")));
	TestTrue(TEXT("Switching back to Cat Paws card 1 succeeds"), LobbySubsystem->SelectMiniGameCard(0));
	TestEqual(TEXT("GameInstance selected map switches back to L_RatRace"),
		Session.GameInstance->GetSelectedLevelMapPath(), FString(TEXT("/Game/coop/maps/L_RatRace")));
	TestFalse(TEXT("Selecting unimplemented card 4 fails cleanly"), LobbySubsystem->SelectMiniGameCard(3));
	TestFalse(TEXT("Selecting unimplemented card 5 fails cleanly"), LobbySubsystem->SelectMiniGameCard(4));
	TestEqual(TEXT("Cat Paws remains selected after clicking unimplemented card"),
		Session.GameInstance->GetSelectedLevelMapPath(), FString(TEXT("/Game/coop/maps/L_RatRace")));

	// 1 player (Host): cannot leave, cannot start even when ready.
	TestEqual(TEXT("Starts with 1 local player"), Session.GameInstance->GetJoinedPlayerCount(), 1);
	TestFalse(TEXT("Host player 0 cannot leave"), Session.GameInstance->CanPlayerLeave(0));
	TestFalse(TEXT("TryLeavePlayer(0) rejected"), LobbySubsystem->HandleLeavePlayer(0));
	TestTrue(TEXT("Player 1 ready toggle succeeds via keyboard 1"),
		LobbySubsystem->HandleLobbyKeyInput(EKeys::One, FInputDeviceId()));
	TestTrue(TEXT("Player 1 marked ready"), Session.GameInstance->IsPlayerReady(0));
	TestFalse(TEXT("Start button disabled with only 1 player"), LobbySubsystem->GetStartMatchButton()->GetIsEnabled());
	TestFalse(TEXT("HandleStartMatch blocked with 1 player"), LobbySubsystem->HandleStartMatch());

	// Join Player 2 via keyboard J: overall readiness blocked until P2 is ready.
	TestTrue(TEXT("Keyboard J joins Player 2"), LobbySubsystem->HandleLobbyKeyInput(EKeys::J, FInputDeviceId()));
	TestEqual(TEXT("Player count is 2"), Session.GameInstance->GetJoinedPlayerCount(), 2);
	TestFalse(TEXT("Player 2 starts not ready"), Session.GameInstance->IsPlayerReady(1));
	TestFalse(TEXT("Start button still disabled until P2 is ready"), LobbySubsystem->GetStartMatchButton()->GetIsEnabled());

	// Ready Player 2 via keyboard 2: Start button unlocks.
	TestTrue(TEXT("Keyboard 2 toggles Player 2 ready"), LobbySubsystem->HandleLobbyKeyInput(EKeys::Two, FInputDeviceId()));
	TestTrue(TEXT("Player 2 is ready"), Session.GameInstance->IsPlayerReady(1));
	TestTrue(TEXT("CanLaunchSelectedMiniGame true with 2 ready players"), Session.GameInstance->CanLaunchSelectedMiniGame());
	TestTrue(TEXT("Start button enabled when 2/2 players ready"), LobbySubsystem->GetStartMatchButton()->GetIsEnabled());

	// Cancel Player 2 ready: Start button re-locks.
	TestTrue(TEXT("Player 2 cancels ready"), LobbySubsystem->HandleTogglePlayerReady(1));
	TestFalse(TEXT("Player 2 no longer ready"), Session.GameInstance->IsPlayerReady(1));
	TestFalse(TEXT("Start button disabled after unready"), LobbySubsystem->GetStartMatchButton()->GetIsEnabled());

	// Re-ready P2, then join P3 and P4 up to cap (4).
	TestTrue(TEXT("Re-ready Player 2"), LobbySubsystem->HandleTogglePlayerReady(1));
	TestTrue(TEXT("Join Player 3"), LobbySubsystem->HandleJoinNextPlayer());
	TestTrue(TEXT("Join Player 4"), LobbySubsystem->HandleJoinNextPlayer());
	TestEqual(TEXT("Player count is 4"), Session.GameInstance->GetJoinedPlayerCount(), 4);
	TestFalse(TEXT("Join button disabled at max 4 players"), LobbySubsystem->GetJoinButton()->GetIsEnabled());
	TestFalse(TEXT("5th player join rejected"), LobbySubsystem->HandleJoinNextPlayer());

	// Mark P3 ready, keep P4 unready, then have P2 leave from the middle: P3 shifts to slot 1 keeping ready=true!
	TestTrue(TEXT("Mark P3 ready"), Session.GameInstance->SetPlayerReady(2, true));
	TestTrue(TEXT("P2 leaves lobby"), LobbySubsystem->HandleLeavePlayer(1));
	TestEqual(TEXT("Player count drops to 3 after P2 leaves"), Session.GameInstance->GetJoinedPlayerCount(), 3);
	TestTrue(TEXT("Join button re-enabled when below 4 players"), LobbySubsystem->GetJoinButton()->GetIsEnabled());
	TestTrue(TEXT("P0 stays ready after P2 leaves"), Session.GameInstance->IsPlayerReady(0));
	TestTrue(TEXT("Former P3 shifted to slot 1 stays ready"), Session.GameInstance->IsPlayerReady(1));
	TestFalse(TEXT("Former P4 shifted to slot 2 stays not ready"), Session.GameInstance->IsPlayerReady(2));
	TestFalse(TEXT("Start still blocked while slot 2 is not ready"), LobbySubsystem->GetStartMatchButton()->GetIsEnabled());

	// Leave last player via Backspace -> back to 2 ready players -> Start unlocks!
	TestTrue(TEXT("Backspace removes last player"), LobbySubsystem->HandleLobbyKeyInput(EKeys::BackSpace, FInputDeviceId()));
	TestEqual(TEXT("Player count drops to 2"), Session.GameInstance->GetJoinedPlayerCount(), 2);
	TestTrue(TEXT("Remaining 2 players are both ready and can launch"), Session.GameInstance->CanLaunchSelectedMiniGame());
	TestTrue(TEXT("Start button enabled for remaining 2 ready players"), LobbySubsystem->GetStartMatchButton()->GetIsEnabled());

	// Escape returns to main page (index 0).
	TestTrue(TEXT("Escape returns to main page"), LobbySubsystem->HandleLobbyKeyInput(EKeys::Escape, FInputDeviceId()));
	TestEqual(TEXT("PageSwitcher returned to Main page"), PageSwitcher->GetActiveWidgetIndex(), 0);

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FRatRaceFullLoopRosterSizesTest,
	"RatRace.World.FullGameLoop.TwoThreeFourPlayers",
	InputLobbyTestFlags)

bool FRatRaceFullLoopRosterSizesTest::RunTest(const FString& Parameters)
{
	// End-to-end verification: Menu (UIOnly + lobby) -> Confirmed 2/3/4 roster -> Arena -> 3 rounds -> Results -> Rematch.
	for (int32 RosterSize = 2; RosterSize <= 4; ++RosterSize)
	{
		FPersistentViewportTransitionSession Session;
		if (!Session.StartMenuWorld(*this))
		{
			return false;
		}

		Session.SimulateMenuUIOnlyMode(*this);

		if (!TestTrue(TEXT("Select Cat Paws map"),
			Session.GameInstance->SetSelectedMiniGame(TEXT("/Game/coop/maps/L_RatRace"), FText::FromString(TEXT("Cat Paws")))))
		{
			return false;
		}

		// Player 0 is already joined in StartMenuWorld; join players 1..RosterSize-1.
		for (int32 Index = 1; Index < RosterSize; ++Index)
		{
			if (!TestTrue(TEXT("Join additional player"), Session.GameInstance->TryJoinNextPlayer()))
			{
				return false;
			}
		}

		for (int32 Index = 0; Index < RosterSize; ++Index)
		{
			if (!TestTrue(TEXT("Ready player"), Session.GameInstance->SetPlayerReady(Index, true)))
			{
				return false;
			}
		}

		if (!TestTrue(TEXT("Roster can launch"), Session.GameInstance->CanLaunchSelectedMiniGame()) ||
			!TestTrue(TEXT("Roster confirmed"), Session.GameInstance->ConfirmLobbyRoster()) ||
			!TestTrue(TEXT("Confirmed flag set"), Session.GameInstance->HasConfirmedLobbyRoster()))
		{
			return false;
		}

		if (!Session.TransitionToArenaPreservingViewport(*this))
		{
			return false;
		}

		ARatRaceGameMode* Mode = Cast<ARatRaceGameMode>(Session.CurrentWorld->GetAuthGameMode());
		if (!TestNotNull(TEXT("Arena GameMode valid"), Mode))
		{
			return false;
		}

		TestFalse(TEXT("Viewport IgnoreInput cleared for roster size"), Session.PersistentViewport->IgnoreInput());
		TestEqual(TEXT("No extra local players auto-created"), Session.GameInstance->GetJoinedPlayerCount(), RosterSize);
		TestEqual(TEXT("GameMode ActivePlayerCount matches confirmed lobby roster"), Mode->GetActivePlayerCount(), RosterSize);
		TestEqual(TEXT("GameMode AlivePlayerCount matches confirmed lobby roster"), Mode->GetAlivePlayerCount(), RosterSize);

		// Verify colors match between lobby helper, GameMode, and spawned rats.
		for (int32 Index = 0; Index < RosterSize; ++Index)
		{
			APlayerController* PC = Session.GameInstance->GetLocalPlayers()[Index]->GetPlayerController(Session.CurrentWorld);
			ARatRaceCharacter* Rat = PC ? Cast<ARatRaceCharacter>(PC->GetPawn()) : nullptr;
			if (!TestNotNull(TEXT("Roster player has rat"), Rat))
			{
				return false;
			}
			const FLinearColor LobbyColor = UCoopGameInstance::GetDefaultPlayerColor(Index);
			TestTrue(TEXT("Rat color matches lobby color"), Rat->GetPlayerColor().Equals(LobbyColor));
			TestTrue(TEXT("GameMode color matches lobby color"), Mode->GetPlayerColor(Index).Equals(LobbyColor));
		}

		// Play through all 3 rounds and verify Cat Paws hazard spawns/cleans up, scores update, winner computed, rematch works.
		for (int32 Round = 1; Round <= 3; ++Round)
		{
			if (!Session.AdvanceToPhase(*this, Mode, ERatRaceMatchPhase::Playing))
			{
				return false;
			}
			TestNotNull(TEXT("Cat Paws hazard active during Playing"), Mode->GetActiveCatPawsHazard());

			// Eliminate player 0 in Round 1 so remaining players take the lead cleanly.
			if (Round == 1)
			{
				APlayerController* PC0 = Session.GameInstance->GetLocalPlayers()[0]->GetPlayerController(Session.CurrentWorld);
				Mode->EliminatePlayerForRound(PC0);
			}

			if (Mode->GetMatchPhase() == ERatRaceMatchPhase::Playing)
			{
				Mode->FinishCurrentRound();
			}

			TestEqual(TEXT("Round transitions to RoundResults"), Mode->GetMatchPhase(), ERatRaceMatchPhase::RoundResults);
			TestNull(TEXT("Cat Paws hazard cleaned up on round finish"), Mode->GetActiveCatPawsHazard());

			if (!Session.AdvanceToPhase(*this, Mode, Round < 3 ? ERatRaceMatchPhase::Countdown : ERatRaceMatchPhase::MatchResults))
			{
				return false;
			}
		}

		TestEqual(TEXT("Reached MatchResults"), Mode->GetMatchPhase(), ERatRaceMatchPhase::MatchResults);
		TestEqual(TEXT("Player 0 scored 2 points"), Mode->GetPlayerScore(0), 2);
		for (int32 Index = 1; Index < RosterSize; ++Index)
		{
			TestEqual(TEXT("Surviving leader scored 3 points"), Mode->GetPlayerScore(Index), 3);
		}
		TestEqual(TEXT("Expected number of match winners"), Mode->GetMatchWinnerPlayerIndices().Num(), RosterSize - 1);

		// Rematch preserves exact roster size and resets scores.
		TestTrue(TEXT("Rematch starts cleanly"), Mode->StartNextMatch());
		TestEqual(TEXT("Rematch preserves exact roster count"), Mode->GetActivePlayerCount(), RosterSize);
		TestEqual(TEXT("Rematch resets to Round 1"), Mode->GetCurrentRound(), 1);
		for (int32 Index = 0; Index < RosterSize; ++Index)
		{
			TestEqual(TEXT("Rematch resets scores to 0"), Mode->GetPlayerScore(Index), 0);
		}
	}

	return true;
}

#endif
