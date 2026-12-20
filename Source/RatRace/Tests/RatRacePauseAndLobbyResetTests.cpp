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
#include "../SRatRacePauseMenu.h"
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
#include "Input/Events.h"
#include "InputCoreTypes.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/AutomationTest.h"
#include "Slate/SGameLayerManager.h"
#include "UObject/StrongObjectPtr.h"
#include "Widgets/SOverlay.h"

namespace
{
	constexpr EAutomationTestFlags PauseAndLobbyResetTestFlags =
		EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter;

	struct FRatRacePauseTestSession
	{
		~FRatRacePauseTestSession()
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
			if (!Test.TestNotNull(TEXT("Menu world created"), CurrentWorld))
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

			if (!Test.TestTrue(TEXT("Primary local player 0 created"), GameInstance->TryJoinNextPlayer()))
			{
				Cleanup();
				return false;
			}

			return true;
		}

		bool TransitionToWorldPreservingViewport(
			FAutomationTestBase& Test,
			TSubclassOf<AGameModeBase> NextGameModeClass)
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
				if (!Test.TestTrue(FString::Printf(TEXT("Spawn player actor: %s"), *Error), bSpawned))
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

		bool ConfigureLobbyAndLaunchArena(FAutomationTestBase& Test, int32 TargetRosterSize)
		{
			UWidgetBlueprintGeneratedClass* MenuClass = LoadObject<UWidgetBlueprintGeneratedClass>(
				nullptr, TEXT("/Game/UI/Blueprints/WBP_MainMenu.WBP_MainMenu_C"));
			APlayerController* MenuPC = CurrentWorld ? CurrentWorld->GetFirstPlayerController() : nullptr;
			UUserWidget* MenuWidget = (MenuPC && MenuClass) ? CreateWidget<UUserWidget>(MenuPC, MenuClass) : nullptr;
			TStrongObjectPtr<UUserWidget> MenuWidgetGuard(MenuWidget);
			URatRaceLobbySubsystem* Lobby = CurrentWorld ? CurrentWorld->GetSubsystem<URatRaceLobbySubsystem>() : nullptr;
			if (!Test.TestNotNull(TEXT("MenuClass loaded"), MenuClass) ||
				!Test.TestNotNull(TEXT("MenuPC valid"), MenuPC) ||
				!Test.TestNotNull(TEXT("MenuWidget created"), MenuWidget) ||
				!Test.TestNotNull(TEXT("Lobby subsystem valid"), Lobby) ||
				!Test.TestTrue(TEXT("Lobby attaches to WBP_MainMenu"), Lobby->AttachToMainMenu(MenuWidget)))
			{
				return false;
			}

			UWidgetSwitcher* Switcher = Cast<UWidgetSwitcher>(MenuWidget->WidgetTree->FindWidget(TEXT("PageSwitcher")));
			if (!Test.TestNotNull(TEXT("PageSwitcher valid"), Switcher))
			{
				return false;
			}
			Switcher->SetActiveWidgetIndex(1);
			TickWorld(0.016f);

			while (GameInstance->GetJoinedPlayerCount() < TargetRosterSize)
			{
				if (!Test.TestTrue(TEXT("Join lobby player"), Lobby->HandleJoinNextPlayer()))
				{
					return false;
				}
			}
			while (GameInstance->GetJoinedPlayerCount() > TargetRosterSize)
			{
				if (!Test.TestTrue(TEXT("Leave lobby player"), Lobby->HandleLeaveLastPlayer()))
				{
					return false;
				}
			}

			Test.TestFalse(TEXT("Start blocked before readiness"), Lobby->HandleStartMatch());

			for (int32 Index = 0; Index < TargetRosterSize; ++Index)
			{
				if (!Test.TestTrue(TEXT("Ready lobby player"), Lobby->HandleTogglePlayerReady(Index)))
				{
					return false;
				}
			}

			if (!Test.TestTrue(TEXT("Start match from lobby succeeds"), Lobby->HandleStartMatch()) ||
				!Test.TestTrue(TEXT("Lobby roster confirmed"), GameInstance->HasConfirmedLobbyRoster()) ||
				!Test.TestEqual(TEXT("Confirmed player count matches target"), GameInstance->GetConfirmedPlayerCount(), TargetRosterSize))
			{
				return false;
			}

			MenuWidgetGuard.Reset();
			return TransitionToWorldPreservingViewport(Test, ARatRaceGameMode::StaticClass());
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
			if (!Test.TestNotNull(TEXT("GameMode valid"), Mode))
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

				const ERatRaceMatchPhase Target = Round < TotalRounds
					? ERatRaceMatchPhase::Countdown
					: ERatRaceMatchPhase::MatchResults;
				if (!AdvanceToPhase(Test, Mode, Target))
				{
					return false;
				}
			}
			return true;
		}

		ARatRacePlayerController* GetArenaPC(int32 PlayerIndex) const
		{
			if (!GameInstance || !CurrentWorld)
			{
				return nullptr;
			}
			const TArray<ULocalPlayer*>& Players = GameInstance->GetLocalPlayers();
			return Players.IsValidIndex(PlayerIndex) && Players[PlayerIndex]
				? Cast<ARatRacePlayerController>(Players[PlayerIndex]->GetPlayerController(CurrentWorld))
				: nullptr;
		}

		ARatRaceCharacter* GetRat(int32 PlayerIndex) const
		{
			ARatRacePlayerController* PC = GetArenaPC(PlayerIndex);
			return PC ? Cast<ARatRaceCharacter>(PC->GetPawn()) : nullptr;
		}

		int32 GetMountedOverlayWidgetCount() const
		{
			return ViewportOverlay.IsValid()
				? (ViewportOverlay->GetChildren()->Num() - BaselineOverlayWidgetCount)
				: 0;
		}

		bool EstablishTailGrab(FAutomationTestBase& Test, int32 GrabberIndex, int32 TargetIndex)
		{
			ARatRaceCharacter* Grabber = GetRat(GrabberIndex);
			ARatRaceCharacter* Target = GetRat(TargetIndex);
			if (!Test.TestNotNull(TEXT("Grabber rat valid"), Grabber) ||
				!Test.TestNotNull(TEXT("Target rat valid"), Target) ||
				!Test.TestNotNull(TEXT("Grabber tail valid"), Grabber->GetTail()) ||
				!Test.TestNotNull(TEXT("Target tail valid"), Target->GetTail()))
			{
				return false;
			}

			Grabber->SetActorRotation(FRotator::ZeroRotator);
			const FVector TargetTailLoc = Target->GetTail()->GetComponentLocation();
			const FVector GrabberOffset = Grabber->GetTail()->GetGrabPointLocation() - Grabber->GetActorLocation();
			Grabber->SetActorLocation(TargetTailLoc - GrabberOffset, false, nullptr, ETeleportType::TeleportPhysics);

			const bool bGrabbed = Grabber->GetTail()->TryGrab();
			return Test.TestTrue(TEXT("Tail grab established"), bGrabbed && Grabber->GetTail()->IsHoldingTail());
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
	FRatRaceRematchPreservesAndMenuResetsRosterTest,
	"RatRace.Lobby.RematchPreservesAndMenuResetsRoster",
	PauseAndLobbyResetTestFlags)

bool FRatRaceRematchPreservesAndMenuResetsRosterTest::RunTest(const FString& Parameters)
{
	FRatRacePauseTestSession Session;
	if (!Session.StartMenuWorld(*this))
	{
		return false;
	}

	// Cycle 1: 4 players -> Match -> Rematch (Scenario A) -> Return to Main Menu (Scenario B).
	if (!Session.ConfigureLobbyAndLaunchArena(*this, 4))
	{
		return false;
	}

	{
		ARatRaceGameMode* Mode = Cast<ARatRaceGameMode>(Session.CurrentWorld->GetAuthGameMode());
		ARatRacePlayerController* PC0 = Session.GetArenaPC(0);
		if (!TestNotNull(TEXT("4P GameMode valid"), Mode) || !TestNotNull(TEXT("4P PC0 valid"), PC0))
		{
			return false;
		}

		TestEqual(TEXT("4P arena active player count is 4"), Mode->GetActivePlayerCount(), 4);
		TestEqual(TEXT("4P joined local player count is 4"), Session.GameInstance->GetJoinedPlayerCount(), 4);

		TArray<ULocalPlayer*> PreRematchPlayers;
		TArray<FLinearColor> PreRematchColors;
		for (int32 i = 0; i < 4; ++i)
		{
			PreRematchPlayers.Add(Session.GameInstance->GetLocalPlayers()[i]);
			PreRematchColors.Add(Session.GetRat(i)->GetPlayerColor());
		}

		if (!Session.PlayAllRoundsToMatchResults(*this, Mode))
		{
			return false;
		}

		// Scenario A: Rematch keeps exact same roster, local players, and rat colors while resetting match state.
		TestTrue(TEXT("Rematch starts cleanly from MatchResults"), Mode->StartNextMatch());
		TestEqual(TEXT("Rematch preserves 4 active players"), Mode->GetActivePlayerCount(), 4);
		TestEqual(TEXT("Rematch preserves 4 local players"), Session.GameInstance->GetJoinedPlayerCount(), 4);
		TestTrue(TEXT("Rematch keeps ConfirmedLobbyRoster"), Session.GameInstance->HasConfirmedLobbyRoster());
		TestEqual(TEXT("Rematch resets to Round 1"), Mode->GetCurrentRound(), 1);
		TestEqual(TEXT("Rematch starts in Countdown"), Mode->GetMatchPhase(), ERatRaceMatchPhase::Countdown);
		for (int32 i = 0; i < 4; ++i)
		{
			TestEqual(TEXT("Rematch preserves same ULocalPlayer instance"), Session.GameInstance->GetLocalPlayers()[i], PreRematchPlayers[i]);
			TestTrue(TEXT("Rematch preserves rat color"), Session.GetRat(i)->GetPlayerColor().Equals(PreRematchColors[i]));
			TestEqual(TEXT("Rematch resets player score to 0"), Mode->GetPlayerScore(i), 0);
		}

		if (!Session.PlayAllRoundsToMatchResults(*this, Mode))
		{
			return false;
		}

		// Scenario B: Return to Main Menu removes extra players, resets confirmed roster, readiness, and selected mini-game.
		TestTrue(TEXT("Return to main menu succeeds after 4P match"), PC0->RequestReturnToMainMenu());
		TestEqual(TEXT("Extra local players removed on return (4 -> 1)"), Session.GameInstance->GetJoinedPlayerCount(), 1);
		TestFalse(TEXT("Confirmed roster cleared on return"), Session.GameInstance->HasConfirmedLobbyRoster());
		TestEqual(TEXT("Ready player count cleared on return"), Session.GameInstance->GetReadyPlayerCount(), 0);
		TestFalse(TEXT("Selected mini-game cleared on return"), Session.GameInstance->HasValidSelectedMiniGame());
	}

	// Cycle 2: Main Menu -> 2 players -> Match -> Main Menu.
	if (!Session.TransitionToWorldPreservingViewport(*this, AGameModeBase::StaticClass()))
	{
		return false;
	}
	TestEqual(TEXT("Menu after 4P match has exactly 1 local player"), Session.GameInstance->GetJoinedPlayerCount(), 1);

	if (!Session.ConfigureLobbyAndLaunchArena(*this, 2))
	{
		return false;
	}

	{
		ARatRaceGameMode* Mode = Cast<ARatRaceGameMode>(Session.CurrentWorld->GetAuthGameMode());
		ARatRacePlayerController* PC0 = Session.GetArenaPC(0);
		if (!TestNotNull(TEXT("2P GameMode valid"), Mode) || !TestNotNull(TEXT("2P PC0 valid"), PC0))
		{
			return false;
		}

		TestEqual(TEXT("2P arena active player count is 2"), Mode->GetActivePlayerCount(), 2);
		TestEqual(TEXT("2P joined local player count is 2"), Session.GameInstance->GetJoinedPlayerCount(), 2);
		TestEqual(TEXT("2P HUD has 2 player cards"), Mode->BuildMatchHudState().Players.Num(), 2);
		for (int32 i = 0; i < 2; ++i)
		{
			TestTrue(TEXT("2P rat color matches lobby palette"),
				Session.GetRat(i)->GetPlayerColor().Equals(UCoopGameInstance::GetDefaultPlayerColor(i)));
		}

		if (!Session.PlayAllRoundsToMatchResults(*this, Mode))
		{
			return false;
		}
		TestTrue(TEXT("Return to main menu succeeds after 2P match"), PC0->RequestReturnToMainMenu());
		TestEqual(TEXT("Extra local player removed on return (2 -> 1)"), Session.GameInstance->GetJoinedPlayerCount(), 1);
	}

	// Cycle 3: Main Menu -> 3 players -> Match.
	if (!Session.TransitionToWorldPreservingViewport(*this, AGameModeBase::StaticClass()))
	{
		return false;
	}
	TestEqual(TEXT("Menu after 2P match has exactly 1 local player"), Session.GameInstance->GetJoinedPlayerCount(), 1);

	if (!Session.ConfigureLobbyAndLaunchArena(*this, 3))
	{
		return false;
	}

	{
		ARatRaceGameMode* Mode = Cast<ARatRaceGameMode>(Session.CurrentWorld->GetAuthGameMode());
		if (!TestNotNull(TEXT("3P GameMode valid"), Mode))
		{
			return false;
		}

		TestEqual(TEXT("3P arena active player count is 3"), Mode->GetActivePlayerCount(), 3);
		TestEqual(TEXT("3P joined local player count is 3"), Session.GameInstance->GetJoinedPlayerCount(), 3);
		TestEqual(TEXT("3P HUD has 3 player cards"), Mode->BuildMatchHudState().Players.Num(), 3);
		for (int32 i = 0; i < 3; ++i)
		{
			TestTrue(TEXT("3P rat color matches lobby palette"),
				Session.GetRat(i)->GetPlayerColor().Equals(UCoopGameInstance::GetDefaultPlayerColor(i)));
		}
	}

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FRatRacePauseOpenResumeTimersAndInputTest,
	"RatRace.Pause.OpenResumeTimersAndInputRecovery",
	PauseAndLobbyResetTestFlags)

bool FRatRacePauseOpenResumeTimersAndInputTest::RunTest(const FString& Parameters)
{
	FRatRacePauseTestSession Session;
	if (!Session.StartMenuWorld(*this) || !Session.ConfigureLobbyAndLaunchArena(*this, 2))
	{
		return false;
	}

	ARatRaceGameMode* Mode = Cast<ARatRaceGameMode>(Session.CurrentWorld->GetAuthGameMode());
	ARatRacePlayerController* PC0 = Session.GetArenaPC(0);
	ARatRacePlayerController* PC1 = Session.GetArenaPC(1);
	ARatRaceHUD* PrimaryHud = PC0 ? Cast<ARatRaceHUD>(PC0->GetHUD()) : nullptr;
	if (!TestNotNull(TEXT("GameMode valid"), Mode) ||
		!TestNotNull(TEXT("PC0 valid"), PC0) ||
		!TestNotNull(TEXT("PC1 valid"), PC1) ||
		!TestNotNull(TEXT("PrimaryHud valid"), PrimaryHud))
	{
		return false;
	}

	// Verify pause bindings coexist cleanly with return-to-menu bindings.
	TestTrue(TEXT("PC0 has pause mappings (Start + Esc)"), PC0->HasPauseMappings());
	TestTrue(TEXT("PC1 has pause mappings (Start only)"), PC1->HasPauseMappings());
	TestTrue(TEXT("PC0 still has return-to-menu mappings"), PC0->HasReturnToMenuMappings());
	TestTrue(TEXT("PC1 still has return-to-menu mappings"), PC1->HasReturnToMenuMappings());

	if (!Session.AdvanceToPhase(*this, Mode, ERatRaceMatchPhase::Playing))
	{
		return false;
	}

	ARatRaceCatPawsHazard* Hazard = Mode->GetActiveCatPawsHazard();
	if (!TestNotNull(TEXT("Cat Paws hazard active in Playing"), Hazard))
	{
		return false;
	}

	if (!Session.EstablishTailGrab(*this, 0, 1))
	{
		return false;
	}

	const float RoundTimeBeforePause = Mode->GetPhaseTimeRemaining();
	const float HazardTimeBeforePause = Hazard->GetAttackTimerRemaining();
	const int32 AttackCountBeforePause = Hazard->GetAttackCount();
	TestTrue(TEXT("Round timer positive before pause"), RoundTimeBeforePause > 1.f);
	TestTrue(TEXT("Hazard timer active before pause"), Hazard->IsAttackTimerActive() && HazardTimeBeforePause > 0.f);

	// Open pause menu via PlayerController (same entry point as Esc / Start).
	TestTrue(TEXT("RequestTogglePause opens pause menu during Playing"), PC0->RequestTogglePause());
	TestTrue(TEXT("GameMode reports paused"), Mode->IsMatchPaused());
	TestTrue(TEXT("World reports paused"), UGameplayStatics::IsGamePaused(Session.CurrentWorld));
	TestFalse(TEXT("Tail grab released on pause"), Session.GetRat(0)->GetTail()->IsHoldingTail());
	TestTrue(TEXT("Viewport switches to UIOnly IgnoreInput=true on pause"), Session.PersistentViewport->IgnoreInput());
	TestTrue(TEXT("Mouse cursor shown on pause"), PC0->ShouldShowMouseCursor());
	TestEqual(TEXT("Mouse lock mode is DoNotLock on pause"), Session.PersistentViewport->GetMouseLockMode(), EMouseLockMode::DoNotLock);
	TestEqual(TEXT("Mouse capture mode is NoCapture on pause"), Session.PersistentViewport->GetMouseCaptureMode(), EMouseCaptureMode::NoCapture);
	TestFalse(TEXT("Direct ReturnToMainMenu blocked while paused"), Mode->ReturnToMainMenu());
	TestFalse(TEXT("StartNextMatch blocked while paused"), Mode->StartNextMatch());

	if (FSlateApplication::IsInitialized())
	{
		TestTrue(TEXT("Pause menu Slate widget mounted"), PrimaryHud->IsPauseMenuMounted());
		TestEqual(TEXT("Viewport overlay has HUD + PauseMenu (2)"), Session.GetMountedOverlayWidgetCount(), 2);
	}

	// Tick for 3 seconds while paused: round timer and hazard timer MUST NOT advance.
	for (int32 Frame = 0; Frame < 30; ++Frame)
	{
		Session.TickWorld(0.1f);
	}

	TestEqual(TEXT("Match remains in Playing phase while paused"), Mode->GetMatchPhase(), ERatRaceMatchPhase::Playing);
	TestEqual(TEXT("Round timer frozen during pause"), Mode->GetPhaseTimeRemaining(), RoundTimeBeforePause);
	TestEqual(TEXT("Cat Paws attack timer frozen during pause"), Hazard->GetAttackTimerRemaining(), HazardTimeBeforePause);
	TestEqual(TEXT("Cat Paws attack count unchanged during pause"), Hazard->GetAttackCount(), AttackCountBeforePause);

	// Exercise keyboard navigation on SRatRacePauseMenu: select Main Menu -> Enter -> confirmation -> Esc cancels -> Esc resumes.
	if (TSharedPtr<SRatRacePauseMenu> PauseWidget = PrimaryHud->GetPauseMenuWidget())
	{
		const FGeometry DummyGeometry;
		TestFalse(TEXT("Starts on main pause view"), PauseWidget->IsInConfirmExitMode());
		TestEqual(TEXT("Default option is Resume (0)"), PauseWidget->GetSelectedOptionIndex(), 0);

		PauseWidget->OnKeyDown(DummyGeometry, FKeyEvent(EKeys::Down, FModifierKeysState(), 0, false, 0, 0));
		TestEqual(TEXT("Down selects Main Menu (1)"), PauseWidget->GetSelectedOptionIndex(), 1);

		PauseWidget->OnKeyDown(DummyGeometry, FKeyEvent(EKeys::Enter, FModifierKeysState(), 0, false, 0, 0));
		TestTrue(TEXT("Enter on Main Menu opens confirmation view"), Mode->IsPauseExitConfirmationOpen());
		TestTrue(TEXT("Widget switches to confirmation mode"), PauseWidget->IsInConfirmExitMode());
		TestEqual(TEXT("Confirmation defaults to Cancel (1)"), PauseWidget->GetSelectedOptionIndex(), 1);

		PauseWidget->OnKeyDown(DummyGeometry, FKeyEvent(EKeys::Escape, FModifierKeysState(), 0, false, 0, 0));
		TestFalse(TEXT("Escape in confirmation cancels back to pause menu"), Mode->IsPauseExitConfirmationOpen());
		TestTrue(TEXT("Match stays paused after cancelling confirmation"), Mode->IsMatchPaused());

		PauseWidget->OnKeyDown(DummyGeometry, FKeyEvent(EKeys::Escape, FModifierKeysState(), 0, false, 0, 0));
	}
	else
	{
		TestTrue(TEXT("ResumeMatch closes pause"), Mode->ResumeMatch());
	}

	// Verify clean resume: unpaused, pause menu unmounted, GameOnly input restored, movement & timers resume.
	TestFalse(TEXT("GameMode no longer paused after resume"), Mode->IsMatchPaused());
	TestFalse(TEXT("World no longer paused after resume"), UGameplayStatics::IsGamePaused(Session.CurrentWorld));
	TestFalse(TEXT("Pause menu unmounted after resume"), PrimaryHud->IsPauseMenuMounted());
	TestTrue(TEXT("Match HUD stays mounted after resume"), PrimaryHud->IsHudWidgetMounted());
	if (FSlateApplication::IsInitialized())
	{
		TestEqual(TEXT("Viewport overlay returns to 1 HUD widget"), Session.GetMountedOverlayWidgetCount(), 1);
	}
	TestFalse(TEXT("Viewport IgnoreInput cleared after resume"), Session.PersistentViewport->IgnoreInput());
	TestFalse(TEXT("Mouse cursor hidden after resume"), PC0->ShouldShowMouseCursor());
	TestEqual(TEXT("Mouse lock mode restored to LockOnCapture"), Session.PersistentViewport->GetMouseLockMode(), EMouseLockMode::LockOnCapture);
	TestEqual(TEXT("Mouse capture mode restored"),
		Session.PersistentViewport->GetMouseCaptureMode(), EMouseCaptureMode::CapturePermanently_IncludingInitialMouseDown);

	ARatRaceCharacter* Rat0 = Session.GetRat(0);
	const FVector BeforeMove = Rat0->GetActorLocation();
	for (int32 Frame = 0; Frame < 10; ++Frame)
	{
		Rat0->AddMovementInput(FVector::ForwardVector, 1.0f);
		Session.TickWorld(0.05f);
	}
	TestTrue(TEXT("Player 0 can move again after resuming from pause"), Rat0->GetActorLocation().X > BeforeMove.X + 1.f);
	TestTrue(TEXT("Round timer resumes counting down after unpause"), Mode->GetPhaseTimeRemaining() < RoundTimeBeforePause - 0.1f);

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FRatRacePauseExitFromAllPhasesTest,
	"RatRace.Pause.ExitFromAllPhasesAndCleanup",
	PauseAndLobbyResetTestFlags)

bool FRatRacePauseExitFromAllPhasesTest::RunTest(const FString& Parameters)
{
	const ERatRaceMatchPhase ActivePhases[] = {
		ERatRaceMatchPhase::Countdown,
		ERatRaceMatchPhase::Playing,
		ERatRaceMatchPhase::RoundResults
	};

	for (const ERatRaceMatchPhase TargetPhase : ActivePhases)
	{
		FRatRacePauseTestSession Session;
		if (!Session.StartMenuWorld(*this) || !Session.ConfigureLobbyAndLaunchArena(*this, 3))
		{
			return false;
		}

		ARatRaceGameMode* Mode = Cast<ARatRaceGameMode>(Session.CurrentWorld->GetAuthGameMode());
		ARatRacePlayerController* PC0 = Session.GetArenaPC(0);
		ARatRaceHUD* PrimaryHud = PC0 ? Cast<ARatRaceHUD>(PC0->GetHUD()) : nullptr;
		FWorldContext* Context = Session.GameInstance->GetWorldContext();
		if (!TestNotNull(TEXT("GameMode valid"), Mode) ||
			!TestNotNull(TEXT("PC0 valid"), PC0) ||
			!TestNotNull(TEXT("PrimaryHud valid"), PrimaryHud) ||
			!TestNotNull(TEXT("WorldContext valid"), Context))
		{
			return false;
		}

		if (TargetPhase == ERatRaceMatchPhase::Playing)
		{
			if (!Session.AdvanceToPhase(*this, Mode, ERatRaceMatchPhase::Playing))
			{
				return false;
			}
			TestNotNull(TEXT("Cat Paws hazard active in Playing before pause exit"), Mode->GetActiveCatPawsHazard());
			Session.EstablishTailGrab(*this, 0, 1);
		}
		else if (TargetPhase == ERatRaceMatchPhase::RoundResults)
		{
			if (!Session.AdvanceToPhase(*this, Mode, ERatRaceMatchPhase::Playing))
			{
				return false;
			}
			Mode->FinishCurrentRound();
			Session.TickWorld(0.016f);
			TestEqual(TEXT("Reached RoundResults"), Mode->GetMatchPhase(), ERatRaceMatchPhase::RoundResults);
		}
		else
		{
			TestEqual(TEXT("Starts in Countdown"), Mode->GetMatchPhase(), ERatRaceMatchPhase::Countdown);
		}

		// Open pause, verify invalid map path fails cleanly without closing pause, then confirm valid exit.
		TestTrue(TEXT("OpenPauseMenu succeeds in active phase"), Mode->OpenPauseMenu());
		TestTrue(TEXT("World paused"), UGameplayStatics::IsGamePaused(Session.CurrentWorld));

		Mode->RequestExitToMainMenuConfirmation();
		TestTrue(TEXT("Exit confirmation open"), Mode->IsPauseExitConfirmationOpen());

		Mode->SetMainMenuMapPath(TEXT("/Game/UI/Maps/L_DoesNotExist"));
		TestFalse(TEXT("ConfirmExit rejects invalid map path"), Mode->ConfirmExitMatchToMainMenu());
		TestTrue(TEXT("Pause stays open after invalid map path"), Mode->IsMatchPaused());
		TestFalse(TEXT("Returning flag stays false after invalid map path"), Mode->IsReturningToMainMenu());

		Mode->SetMainMenuMapPath(TEXT("/Game/UI/Maps/L_MainMenu"));
		TestTrue(TEXT("ConfirmExit succeeds with valid menu map"), Mode->ConfirmExitMatchToMainMenu());

		TestFalse(TEXT("GameMode unpaused on exit"), Mode->IsMatchPaused());
		TestFalse(TEXT("World unpaused on exit"), UGameplayStatics::IsGamePaused(Session.CurrentWorld));
		TestTrue(TEXT("GameMode marked returning to main menu"), Mode->IsReturningToMainMenu());
		TestNull(TEXT("Cat Paws hazard stopped and destroyed on exit"), Mode->GetActiveCatPawsHazard());
		TestEqual(TEXT("Phase timer cleared on exit"), Mode->GetPhaseTimeRemaining(), 0.f);
		TestFalse(TEXT("GamepadRouter unregistered on exit"), Mode->HasActiveGamepadRouter());
		TestFalse(TEXT("Match HUD unmounted on exit"), PrimaryHud->IsHudWidgetMounted());
		TestFalse(TEXT("Pause menu unmounted on exit"), PrimaryHud->IsPauseMenuMounted());
		TestEqual(TEXT("Viewport overlay widgets zeroed on exit"), Session.GetMountedOverlayWidgetCount(), 0);
		TestEqual(TEXT("Extra local players removed (3 -> 1) on exit"), Session.GameInstance->GetJoinedPlayerCount(), 1);
		TestFalse(TEXT("Confirmed lobby roster cleared on exit"), Session.GameInstance->HasConfirmedLobbyRoster());
		TestEqual(TEXT("TravelURL set to L_MainMenu"), Context->TravelURL, FString(TEXT("/Game/UI/Maps/L_MainMenu")));
		TestFalse(TEXT("Tail grab released on exit"), Session.GetRat(0)->GetTail()->IsHoldingTail());
	}

	// MatchResults phase: pause menu must NOT open (direct ReturnToMainMenu and StartNextMatch stay conflict-free).
	{
		FRatRacePauseTestSession Session;
		if (!Session.StartMenuWorld(*this) || !Session.ConfigureLobbyAndLaunchArena(*this, 2))
		{
			return false;
		}
		ARatRaceGameMode* Mode = Cast<ARatRaceGameMode>(Session.CurrentWorld->GetAuthGameMode());
		ARatRacePlayerController* PC0 = Session.GetArenaPC(0);
		if (!TestNotNull(TEXT("MatchResults GameMode valid"), Mode) ||
			!TestNotNull(TEXT("MatchResults PC0 valid"), PC0) ||
			!Session.PlayAllRoundsToMatchResults(*this, Mode))
		{
			return false;
		}

		TestFalse(TEXT("OpenPauseMenu blocked in MatchResults"), Mode->OpenPauseMenu());
		TestFalse(TEXT("RequestTogglePause blocked in MatchResults"), PC0->RequestTogglePause());
		TestTrue(TEXT("Direct ReturnToMainMenu still works in MatchResults"), PC0->RequestReturnToMainMenu());
		TestEqual(TEXT("Extra players cleared on MatchResults return"), Session.GameInstance->GetJoinedPlayerCount(), 1);
	}

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FRatRacePauseExitMidMatchAndRelaunchNewRosterTest,
	"RatRace.Pause.ExitMidMatchAndRelaunchWithNewRoster",
	PauseAndLobbyResetTestFlags)

bool FRatRacePauseExitMidMatchAndRelaunchNewRosterTest::RunTest(const FString& Parameters)
{
	FRatRacePauseTestSession Session;
	if (!Session.StartMenuWorld(*this))
	{
		return false;
	}

	// Start a 4-player match, pause mid-round during Playing, exit to main menu, then launch a fresh 2-player match.
	if (!Session.ConfigureLobbyAndLaunchArena(*this, 4))
	{
		return false;
	}

	{
		ARatRaceGameMode* Mode4 = Cast<ARatRaceGameMode>(Session.CurrentWorld->GetAuthGameMode());
		if (!TestNotNull(TEXT("4P GameMode valid"), Mode4) ||
			!Session.AdvanceToPhase(*this, Mode4, ERatRaceMatchPhase::Playing))
		{
			return false;
		}

		TestNotNull(TEXT("Cat Paws active before mid-match exit"), Mode4->GetActiveCatPawsHazard());
		TestTrue(TEXT("Pause opens mid-match"), Mode4->OpenPauseMenu());
		Mode4->RequestExitToMainMenuConfirmation();
		TestTrue(TEXT("Confirm exit from mid-match succeeds"), Mode4->ConfirmExitMatchToMainMenu());
	}

	// Return to L_MainMenu and build a fresh 2-player roster.
	if (!Session.TransitionToWorldPreservingViewport(*this, AGameModeBase::StaticClass()))
	{
		return false;
	}

	TestFalse(TEXT("Menu world is not paused"), UGameplayStatics::IsGamePaused(Session.CurrentWorld));
	TestEqual(TEXT("Menu has only primary player 0 after mid-match exit"), Session.GameInstance->GetJoinedPlayerCount(), 1);
	TestFalse(TEXT("Cannot launch without joining & readying new roster"), Session.GameInstance->CanStartMatch());

	if (!Session.ConfigureLobbyAndLaunchArena(*this, 2))
	{
		return false;
	}

	ARatRaceGameMode* Mode2 = Cast<ARatRaceGameMode>(Session.CurrentWorld->GetAuthGameMode());
	ARatRacePlayerController* PC0 = Session.GetArenaPC(0);
	ARatRaceHUD* PrimaryHud2 = PC0 ? Cast<ARatRaceHUD>(PC0->GetHUD()) : nullptr;
	if (!TestNotNull(TEXT("2P GameMode valid"), Mode2) ||
		!TestNotNull(TEXT("2P PC0 valid"), PC0) ||
		!TestNotNull(TEXT("2P PrimaryHud valid"), PrimaryHud2))
	{
		return false;
	}

	TestFalse(TEXT("New 2P arena is not paused"), Mode2->IsMatchPaused());
	TestFalse(TEXT("New 2P world is not paused"), UGameplayStatics::IsGamePaused(Session.CurrentWorld));
	TestEqual(TEXT("New arena has 2 active players"), Mode2->GetActivePlayerCount(), 2);
	TestEqual(TEXT("New arena has 2 joined local players"), Session.GameInstance->GetJoinedPlayerCount(), 2);
	TestEqual(TEXT("New arena HUD has 2 player cards"), PrimaryHud2->GetCachedHudState().Players.Num(), 2);
	TestTrue(TEXT("New arena HUD mounted"), PrimaryHud2->IsHudWidgetMounted());
	TestFalse(TEXT("New arena pause menu not mounted"), PrimaryHud2->IsPauseMenuMounted());
	TestFalse(TEXT("New arena input restored (IgnoreInput=false)"), Session.PersistentViewport->IgnoreInput());

	return true;
}

#endif
