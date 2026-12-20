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
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/CanvasPanel.h"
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
#include "Slate/SGameLayerManager.h"
#include "UObject/StrongObjectPtr.h"
#include "Widgets/SOverlay.h"

namespace
{
	constexpr EAutomationTestFlags ReturnToMenuCleanupTestFlags =
		EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter;

	struct FRatRaceCleanupTestSession
	{
		~FRatRaceCleanupTestSession()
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

		bool StartDirectArenaWorld(FAutomationTestBase& Test)
		{
			Cleanup();

			GameInstance = NewObject<UCoopGameInstance>(GEngine);
			if (!Test.TestNotNull(TEXT("CoopGameInstance created for direct arena"), GameInstance))
			{
				return false;
			}

			GameInstance->AddToRoot();
			GameInstance->InitializeStandalone();

			FWorldContext* Context = GameInstance->GetWorldContext();
			if (!Test.TestNotNull(TEXT("WorldContext initialized for direct arena"), Context))
			{
				Cleanup();
				return false;
			}

			CurrentWorld = Context->World();
			if (!Test.TestNotNull(TEXT("Direct arena world created"), CurrentWorld))
			{
				Cleanup();
				return false;
			}

			PersistentViewport = NewObject<UGameViewportClient>(GEngine);
			Context->GameViewport = PersistentViewport;
			PersistentViewport->Init(*Context, GameInstance, false);
			AttachViewportOverlay(PersistentViewport);
			CurrentWorld->GetWorldSettings()->DefaultGameMode = ARatRaceGameMode::StaticClass();

			FString Error;
			ULocalPlayer* FirstPlayer = GameInstance->CreateLocalPlayer(0, Error, false);
			if (!Test.TestNotNull(FString::Printf(TEXT("Direct arena first local player: %s"), *Error), FirstPlayer))
			{
				Cleanup();
				return false;
			}

			if (!BeginPlayCurrentWorld(Test))
			{
				Cleanup();
				return false;
			}

			UWorld* PreviousGWorld = GWorld;
			GWorld = CurrentWorld;
			const bool bSpawned = FirstPlayer->SpawnPlayActor(TEXT(""), Error, CurrentWorld);
			GWorld = PreviousGWorld;
			if (!Test.TestTrue(FString::Printf(TEXT("Direct arena spawns first player: %s"), *Error), bSpawned))
			{
				Cleanup();
				return false;
			}

			TickWorld(0.016f);
			TickWorld(0.016f);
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

		ARatRaceCharacter* GetRat(int32 PlayerIndex) const
		{
			ARatRacePlayerController* PC = GetArenaPlayerController(PlayerIndex);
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
			return Test.TestTrue(TEXT("Tail grab established before return to menu"), bGrabbed && Grabber->GetTail()->IsHoldingTail());
		}

		void VerifyGameOnlyInputMode(FAutomationTestBase& Test, APlayerController* PrimaryPC, const TCHAR* ContextLabel) const
		{
			if (!Test.TestNotNull(FString::Printf(TEXT("%s: PrimaryPC valid"), ContextLabel), PrimaryPC) ||
				!Test.TestNotNull(FString::Printf(TEXT("%s: PersistentViewport valid"), ContextLabel), PersistentViewport))
			{
				return;
			}

			Test.TestFalse(FString::Printf(TEXT("%s: Viewport IgnoreInput is false in GameOnly"), ContextLabel),
				PersistentViewport->IgnoreInput());
			Test.TestEqual(FString::Printf(TEXT("%s: Viewport MouseLockMode is LockOnCapture"), ContextLabel),
				PersistentViewport->GetMouseLockMode(), EMouseLockMode::LockOnCapture);
			Test.TestEqual(FString::Printf(TEXT("%s: Viewport MouseCaptureMode is CapturePermanently_IncludingInitialMouseDown"), ContextLabel),
				PersistentViewport->GetMouseCaptureMode(), EMouseCaptureMode::CapturePermanently_IncludingInitialMouseDown);
			Test.TestFalse(FString::Printf(TEXT("%s: Cursor hidden in GameOnly"), ContextLabel),
				PrimaryPC->bShowMouseCursor);
		}

		void VerifyMenuUIOnlyInputMode(FAutomationTestBase& Test, APlayerController* PrimaryPC, const TCHAR* ContextLabel) const
		{
			if (!Test.TestNotNull(FString::Printf(TEXT("%s: PrimaryPC valid"), ContextLabel), PrimaryPC) ||
				!Test.TestNotNull(FString::Printf(TEXT("%s: PersistentViewport valid"), ContextLabel), PersistentViewport))
			{
				return;
			}

			Test.TestTrue(FString::Printf(TEXT("%s: Viewport IgnoreInput is true in UIOnly"), ContextLabel),
				PersistentViewport->IgnoreInput());
			Test.TestEqual(FString::Printf(TEXT("%s: Viewport MouseLockMode is DoNotLock"), ContextLabel),
				PersistentViewport->GetMouseLockMode(), EMouseLockMode::DoNotLock);
			Test.TestEqual(FString::Printf(TEXT("%s: Viewport MouseCaptureMode is NoCapture"), ContextLabel),
				PersistentViewport->GetMouseCaptureMode(), EMouseCaptureMode::NoCapture);
			Test.TestTrue(FString::Printf(TEXT("%s: Cursor shown in UIOnly"), ContextLabel),
				PrimaryPC->bShowMouseCursor);
			Test.TestFalse(FString::Printf(TEXT("%s: Move input not ignored in menu"), ContextLabel),
				PrimaryPC->IsMoveInputIgnored());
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

	int32 CountLobbyPanelsInCanvas(UCanvasPanel* Canvas)
	{
		if (!Canvas)
		{
			return 0;
		}

		int32 Count = 0;
		const int32 ChildCount = Canvas->GetChildrenCount();
		for (int32 Index = 0; Index < ChildCount; ++Index)
		{
			if (UWidget* Child = Canvas->GetChildAt(Index))
			{
				if (Child->GetName().StartsWith(TEXT("RatRaceLobbyPanel")))
				{
					++Count;
				}
			}
		}
		return Count;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FRatRaceTaskReturnToMenuCleansHudControllersAndInputModeTest,
	"RatRace.Task.Ta266034dd5d7f1d1.ReturnToMenuCleansHudControllersAndInputMode",
	ReturnToMenuCleanupTestFlags)

bool FRatRaceTaskReturnToMenuCleansHudControllersAndInputModeTest::RunTest(const FString& Parameters)
{
	// Part 1: Return from MatchResults via ARatRacePlayerController::RequestReturnToMainMenu().
	{
		FRatRaceCleanupTestSession Session;
		if (!Session.StartMenuWorld(*this))
		{
			return false;
		}

		if (!TestTrue(TEXT("Select Cat Paws"),
				Session.GameInstance->SetSelectedMiniGame(TEXT("/Game/coop/maps/L_RatRace"), FText::FromString(TEXT("Cat Paws")))) ||
			!TestTrue(TEXT("Join player 2"), Session.GameInstance->TryJoinNextPlayer()) ||
			!TestTrue(TEXT("Ready player 1"), Session.GameInstance->SetPlayerReady(0, true)) ||
			!TestTrue(TEXT("Ready player 2"), Session.GameInstance->SetPlayerReady(1, true)) ||
			!TestTrue(TEXT("Confirm 2-player roster"), Session.GameInstance->ConfirmLobbyRoster()))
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

		if (!TestNotNull(TEXT("Arena GameMode valid"), Mode) ||
			!TestNotNull(TEXT("Arena PC0 valid"), PC0) ||
			!TestNotNull(TEXT("Arena PC1 valid"), PC1) ||
			!TestNotNull(TEXT("Arena PrimaryHud valid"), PrimaryHud))
		{
			return false;
		}

		Session.VerifyGameOnlyInputMode(*this, PC0, TEXT("Arena before MatchResults return"));
		if (FSlateApplication::IsInitialized())
		{
			TestTrue(TEXT("GamepadRouter active during arena match"), Mode->HasActiveGamepadRouter());
		}
		TestTrue(TEXT("Primary HUD mounted during arena match"), PrimaryHud->IsHudWidgetMounted());
		TestTrue(TEXT("Primary HUD Slate widget valid during arena match"), PrimaryHud->GetHudWidget().IsValid());
		TestEqual(TEXT("Viewport overlay has 1 HUD widget during arena match"), Session.GetMountedOverlayWidgetCount(), 1);

		if (!Session.PlayAllRoundsToMatchResults(*this, Mode))
		{
			return false;
		}

		TestTrue(TEXT("PC0 move input locked in MatchResults"), PC0->IsMoveInputIgnored());
		TestTrue(TEXT("PC1 move input locked in MatchResults"), PC1->IsMoveInputIgnored());

		if (!Session.EstablishTailGrab(*this, 0, 1))
		{
			return false;
		}

		// Trigger return to main menu from MatchResults.
		TestTrue(TEXT("RequestReturnToMainMenu succeeds in MatchResults"), PC0->RequestReturnToMainMenu());

		// Immediate cleanup assertions BEFORE world teardown / EndPlay.
		TestTrue(TEXT("GameMode marked returning to main menu"), Mode->IsReturningToMainMenu());
		TestNull(TEXT("CatPaws hazard stopped on return"), Mode->GetActiveCatPawsHazard());
		TestEqual(TEXT("Phase timer cleared on return"), Mode->GetPhaseTimeRemaining(), 0.f);
		TestFalse(TEXT("GamepadRouter immediately unregistered on return"), Mode->HasActiveGamepadRouter());

		TestFalse(TEXT("HUD immediately unmounted on return"), PrimaryHud->IsHudWidgetMounted());
		TestFalse(TEXT("SRatRaceMatchHUD immediately released on return"), PrimaryHud->GetHudWidget().IsValid());
		TestEqual(TEXT("Viewport overlay count immediately zeroed on return"), Session.GetMountedOverlayWidgetCount(), 0);
		{
			const FRatRaceMatchHudState& ClearedState = PrimaryHud->GetCachedHudState();
			TestFalse(TEXT("CachedHudState.bVisible reset to false"), ClearedState.bVisible);
			TestTrue(TEXT("CachedHudState.RematchHint cleared"), ClearedState.RematchHint.IsEmpty());
			TestTrue(TEXT("CachedHudState.ReturnToMenuHint cleared"), ClearedState.ReturnToMenuHint.IsEmpty());
			TestTrue(TEXT("CachedHudState.OutcomeSummary cleared"), ClearedState.OutcomeSummary.IsEmpty());
			TestTrue(TEXT("CachedHudState.Players cleared"), ClearedState.Players.IsEmpty());
		}

		TestFalse(TEXT("PC0 Enhanced Input MappingContext removed immediately"), PC0->HasGameplayMappingContext());
		TestFalse(TEXT("PC1 Enhanced Input MappingContext removed immediately"), PC1->HasGameplayMappingContext());
		TestFalse(TEXT("PC0 IgnoreMoveInput cleared immediately"), PC0->IsMoveInputIgnored());
		TestFalse(TEXT("PC1 IgnoreMoveInput cleared immediately"), PC1->IsMoveInputIgnored());
		TestEqual(TEXT("Extra local player removed immediately on return"), Session.GameInstance->GetJoinedPlayerCount(), 1);
		TestFalse(TEXT("Extra controller PC1 destroyed on return"), IsValid(PC1));
		TestFalse(TEXT("Active tail grab released immediately"), Session.GetRat(0)->GetTail()->IsHoldingTail());
		Session.VerifyMenuUIOnlyInputMode(*this, PC0, TEXT("Arena immediately after MatchResults return"));

		// Subsequent arena ticks before level switch must NOT remount HUD or repopulate CachedHudState.
		for (int32 Frame = 0; Frame < 5; ++Frame)
		{
			Session.TickWorld(0.016f);
		}
		TestFalse(TEXT("HUD does not remount in subsequent arena ticks"), PrimaryHud->IsHudWidgetMounted());
		TestFalse(TEXT("SRatRaceMatchHUD stays released in subsequent arena ticks"), PrimaryHud->GetHudWidget().IsValid());
		TestEqual(TEXT("Viewport overlay stays 0 in subsequent arena ticks"), Session.GetMountedOverlayWidgetCount(), 0);
		TestFalse(TEXT("CachedHudState.bVisible stays false in subsequent arena ticks"), PrimaryHud->GetCachedHudState().bVisible);
		TestTrue(TEXT("CachedHudState.Players stays empty in subsequent arena ticks"), PrimaryHud->GetCachedHudState().Players.IsEmpty());

		// Transition to Menu world preserving the same UGameViewportClient and verify UIOnly persists even on a page without an explicit focus widget.
		if (!Session.TransitionToWorldPreservingViewport(*this, AGameModeBase::StaticClass()))
		{
			return false;
		}

		UWidgetBlueprintGeneratedClass* MenuClass = LoadObject<UWidgetBlueprintGeneratedClass>(
			nullptr, TEXT("/Game/UI/Blueprints/WBP_MainMenu.WBP_MainMenu_C"));
		APlayerController* MenuPC = Session.CurrentWorld->GetFirstPlayerController();
		UUserWidget* MenuWidget = (MenuPC && MenuClass) ? CreateWidget<UUserWidget>(MenuPC, MenuClass) : nullptr;
		TStrongObjectPtr<UUserWidget> MenuWidgetGuard(MenuWidget);
		URatRaceLobbySubsystem* Lobby = Session.CurrentWorld->GetSubsystem<URatRaceLobbySubsystem>();
		if (!TestNotNull(TEXT("MenuClass loaded"), MenuClass) ||
			!TestNotNull(TEXT("MenuPC valid"), MenuPC) ||
			!TestNotNull(TEXT("MenuWidget created"), MenuWidget) ||
			!TestNotNull(TEXT("Lobby subsystem valid"), Lobby) ||
			!TestTrue(TEXT("Lobby attaches to WBP_MainMenu"), Lobby->AttachToMainMenu(MenuWidget)))
		{
			return false;
		}

		Session.VerifyMenuUIOnlyInputMode(*this, MenuPC, TEXT("Returned Menu after Lobby attach"));

		// Dirty the persistent viewport back to GameOnly + locked movement, then switch to a menu page without an explicit focus widget.
		MenuPC->SetShowMouseCursor(false);
		MenuPC->SetIgnoreMoveInput(true);
		Session.PersistentViewport->SetIgnoreInput(false);
		Session.PersistentViewport->SetMouseLockMode(EMouseLockMode::LockOnCapture);
		Session.PersistentViewport->SetMouseCaptureMode(EMouseCaptureMode::CapturePermanently_IncludingInitialMouseDown);

		UWidgetSwitcher* Switcher = Cast<UWidgetSwitcher>(MenuWidget->WidgetTree->FindWidget(TEXT("PageSwitcher")));
		if (Switcher && Switcher->GetNumWidgets() > 2)
		{
			Switcher->SetActiveWidgetIndex(2);
			Session.TickWorld(0.016f);
		}
		else
		{
			Lobby->RestoreMenuInputMode(nullptr);
		}

		Session.VerifyMenuUIOnlyInputMode(*this, MenuPC, TEXT("Menu page without explicit focus widget"));
	}

	// Part 2: Direct call to UCoopGameInstance::ReturnToMainMenu() during active Playing phase.
	{
		FRatRaceCleanupTestSession DirectSession;
		if (!DirectSession.StartDirectArenaWorld(*this))
		{
			return false;
		}

		ARatRaceGameMode* Mode = Cast<ARatRaceGameMode>(DirectSession.CurrentWorld->GetAuthGameMode());
		ARatRacePlayerController* PC0 = DirectSession.GetArenaPlayerController(0);
		ARatRacePlayerController* PC1 = DirectSession.GetArenaPlayerController(1);
		ARatRaceHUD* PrimaryHud = PC0 ? Cast<ARatRaceHUD>(PC0->GetHUD()) : nullptr;

		if (!TestNotNull(TEXT("Direct arena GameMode valid"), Mode) ||
			!TestNotNull(TEXT("Direct arena PC0 valid"), PC0) ||
			!TestNotNull(TEXT("Direct arena PC1 valid"), PC1) ||
			!TestNotNull(TEXT("Direct arena PrimaryHud valid"), PrimaryHud))
		{
			return false;
		}

		if (!DirectSession.AdvanceToPhase(*this, Mode, ERatRaceMatchPhase::Playing))
		{
			return false;
		}

		TestNotNull(TEXT("CatPaws hazard active in Playing before direct ReturnToMainMenu"), Mode->GetActiveCatPawsHazard());
		TestTrue(TEXT("Round timer active in Playing before direct ReturnToMainMenu"), Mode->GetPhaseTimeRemaining() > 0.f);
		if (FSlateApplication::IsInitialized())
		{
			TestTrue(TEXT("GamepadRouter active in Playing before direct ReturnToMainMenu"), Mode->HasActiveGamepadRouter());
		}
		DirectSession.VerifyGameOnlyInputMode(*this, PC0, TEXT("Direct arena Playing before ReturnToMainMenu"));

		if (!DirectSession.EstablishTailGrab(*this, 0, 1))
		{
			return false;
		}

		// Simulate movement lock on a controller as well to ensure direct ReturnToMainMenu clears it.
		PC1->SetIgnoreMoveInput(true);

		TestTrue(TEXT("Direct UCoopGameInstance::ReturnToMainMenu succeeds"),
			DirectSession.GameInstance->ReturnToMainMenu(DirectSession.CurrentWorld, TEXT("/Game/UI/Maps/L_MainMenu")));

		TestTrue(TEXT("GameMode marked returning after direct ReturnToMainMenu"), Mode->IsReturningToMainMenu());
		TestNull(TEXT("CatPaws hazard stopped after direct ReturnToMainMenu"), Mode->GetActiveCatPawsHazard());
		TestEqual(TEXT("Round timer cleared after direct ReturnToMainMenu"), Mode->GetPhaseTimeRemaining(), 0.f);
		TestFalse(TEXT("GamepadRouter unregistered after direct ReturnToMainMenu"), Mode->HasActiveGamepadRouter());

		TestFalse(TEXT("HUD unmounted after direct ReturnToMainMenu"), PrimaryHud->IsHudWidgetMounted());
		TestFalse(TEXT("SRatRaceMatchHUD released after direct ReturnToMainMenu"), PrimaryHud->GetHudWidget().IsValid());
		TestEqual(TEXT("Viewport overlay zeroed after direct ReturnToMainMenu"), DirectSession.GetMountedOverlayWidgetCount(), 0);
		TestFalse(TEXT("CachedHudState.bVisible false after direct ReturnToMainMenu"), PrimaryHud->GetCachedHudState().bVisible);
		TestTrue(TEXT("CachedHudState.Players empty after direct ReturnToMainMenu"), PrimaryHud->GetCachedHudState().Players.IsEmpty());

		TestFalse(TEXT("PC0 MappingContext removed after direct ReturnToMainMenu"), PC0->HasGameplayMappingContext());
		TestFalse(TEXT("PC1 MappingContext removed after direct ReturnToMainMenu"), PC1->HasGameplayMappingContext());
		TestFalse(TEXT("PC0 IgnoreMoveInput cleared after direct ReturnToMainMenu"), PC0->IsMoveInputIgnored());
		TestFalse(TEXT("PC1 IgnoreMoveInput cleared after direct ReturnToMainMenu"), PC1->IsMoveInputIgnored());
		TestFalse(TEXT("Active tail grab released after direct ReturnToMainMenu"), DirectSession.GetRat(0)->GetTail()->IsHoldingTail());
		DirectSession.VerifyMenuUIOnlyInputMode(*this, PC0, TEXT("Direct arena after UCoopGameInstance::ReturnToMainMenu"));

		for (int32 Frame = 0; Frame < 4; ++Frame)
		{
			DirectSession.TickWorld(0.016f);
		}
		TestFalse(TEXT("HUD stays unmounted on subsequent ticks after direct ReturnToMainMenu"), PrimaryHud->IsHudWidgetMounted());
		TestEqual(TEXT("Overlay count stays 0 on subsequent ticks after direct ReturnToMainMenu"), DirectSession.GetMountedOverlayWidgetCount(), 0);
	}

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FRatRaceTaskMultiCycleRosterChangeAndLobbyCleanupTest,
	"RatRace.Task.Ta266034dd5d7f1d1.MultiCycleRosterChangeAndLobbyCleanup",
	ReturnToMenuCleanupTestFlags)

bool FRatRaceTaskMultiCycleRosterChangeAndLobbyCleanupTest::RunTest(const FString& Parameters)
{
	UWidgetBlueprintGeneratedClass* MenuClass = LoadObject<UWidgetBlueprintGeneratedClass>(
		nullptr, TEXT("/Game/UI/Blueprints/WBP_MainMenu.WBP_MainMenu_C"));
	if (!TestNotNull(TEXT("WBP_MainMenu class loaded"), MenuClass))
	{
		return false;
	}

	// Cycle 1: Direct arena launch with 4 players.
	FRatRaceCleanupTestSession Session;
	if (!Session.StartDirectArenaWorld(*this))
	{
		return false;
	}

	UGameViewportClient* InitialViewport = Session.PersistentViewport;

	{
		ARatRaceGameMode* Mode4 = Cast<ARatRaceGameMode>(Session.CurrentWorld->GetAuthGameMode());
		ARatRacePlayerController* PC0 = Session.GetArenaPlayerController(0);
		ARatRaceHUD* PrimaryHud4 = PC0 ? Cast<ARatRaceHUD>(PC0->GetHUD()) : nullptr;
		if (!TestNotNull(TEXT("Cycle 1 GameMode valid"), Mode4) ||
			!TestNotNull(TEXT("Cycle 1 PC0 valid"), PC0) ||
			!TestNotNull(TEXT("Cycle 1 PrimaryHud valid"), PrimaryHud4))
		{
			return false;
		}

		TestEqual(TEXT("Cycle 1 active player count is 4"), Mode4->GetActivePlayerCount(), 4);
		TestEqual(TEXT("Cycle 1 joined local players is 4"), Session.GameInstance->GetJoinedPlayerCount(), 4);
		TestTrue(TEXT("Cycle 1 HUD mounted"), PrimaryHud4->IsHudWidgetMounted());
		TestEqual(TEXT("Cycle 1 viewport overlay has exactly 1 HUD widget"), Session.GetMountedOverlayWidgetCount(), 1);
		TestEqual(TEXT("Cycle 1 HUD has 4 player cards"), PrimaryHud4->GetCachedHudState().Players.Num(), 4);
		Session.VerifyGameOnlyInputMode(*this, PC0, TEXT("Cycle 1 Arena (4 players)"));

		if (!Session.PlayAllRoundsToMatchResults(*this, Mode4))
		{
			return false;
		}

		TestTrue(TEXT("Cycle 1 returns to main menu"), PC0->RequestReturnToMainMenu());
	}

	// Return to L_MainMenu #1: extra players removed (only primary player 0 remains), readiness/confirmation/mini-game cleared, UIOnly restored.
	if (!Session.TransitionToWorldPreservingViewport(*this, AGameModeBase::StaticClass()))
	{
		return false;
	}
	TestEqual(TEXT("Same UGameViewportClient preserved after Cycle 1"), Session.PersistentViewport, InitialViewport);
	TestEqual(TEXT("Only primary local player remains in Menu #1 after 4-player match"), Session.GameInstance->GetJoinedPlayerCount(), 1);
	TestEqual(TEXT("Ready player count reset to 0 in Menu #1"), Session.GameInstance->GetReadyPlayerCount(), 0);
	TestFalse(TEXT("Confirmed lobby roster cleared in Menu #1"), Session.GameInstance->HasConfirmedLobbyRoster());
	TestEqual(TEXT("Confirmed player count reset to 0 in Menu #1"), Session.GameInstance->GetConfirmedPlayerCount(), 0);
	TestFalse(TEXT("Selected mini-game cleared in Menu #1 before lobby attach"), Session.GameInstance->HasValidSelectedMiniGame());

	{
		APlayerController* MenuPC1 = Session.CurrentWorld->GetFirstPlayerController();
		UUserWidget* MenuWidget1 = MenuPC1 ? CreateWidget<UUserWidget>(MenuPC1, MenuClass) : nullptr;
		TStrongObjectPtr<UUserWidget> MenuWidget1Guard(MenuWidget1);
		URatRaceLobbySubsystem* Lobby1 = Session.CurrentWorld->GetSubsystem<URatRaceLobbySubsystem>();
		if (!TestNotNull(TEXT("Menu #1 PC valid"), MenuPC1) ||
			!TestNotNull(TEXT("Menu #1 widget created"), MenuWidget1) ||
			!TestNotNull(TEXT("Menu #1 lobby valid"), Lobby1) ||
			!TestTrue(TEXT("Menu #1 lobby attaches"), Lobby1->AttachToMainMenu(MenuWidget1)))
		{
			return false;
		}

		UWidgetSwitcher* Switcher1 = Cast<UWidgetSwitcher>(MenuWidget1->WidgetTree->FindWidget(TEXT("PageSwitcher")));
		if (!TestNotNull(TEXT("Menu #1 PageSwitcher valid"), Switcher1))
		{
			return false;
		}
		Switcher1->SetActiveWidgetIndex(1);
		Session.TickWorld(0.016f);
		Session.VerifyMenuUIOnlyInputMode(*this, MenuPC1, TEXT("Menu #1 Lobby"));

		// Verify player count can both increase and decrease cleanly after returning to menu (1 -> 3 -> 2).
		TestTrue(TEXT("Join player 2 in Menu #1"), Lobby1->HandleJoinNextPlayer());
		TestTrue(TEXT("Join player 3 in Menu #1"), Lobby1->HandleJoinNextPlayer());
		TestEqual(TEXT("Joined player count increased to 3 in Menu #1"), Session.GameInstance->GetJoinedPlayerCount(), 3);
		TestTrue(TEXT("Leave player 3 in Menu #1"), Lobby1->HandleLeaveLastPlayer());
		TestEqual(TEXT("Joined player count reduced to 2 in Menu #1"), Session.GameInstance->GetJoinedPlayerCount(), 2);

		// Ready 2 players and start match.
		TestFalse(TEXT("Start blocked before readiness in Menu #1"), Lobby1->HandleStartMatch());
		TestTrue(TEXT("Ready P1 for 2-player match"), Lobby1->HandleTogglePlayerReady(0));
		TestFalse(TEXT("Start blocked with 1/2 ready in Menu #1"), Lobby1->HandleStartMatch());
		TestTrue(TEXT("Ready P2 for 2-player match"), Lobby1->HandleTogglePlayerReady(1));
		TestTrue(TEXT("Launch 2-player match from lobby"), Lobby1->HandleStartMatch());
		TestTrue(TEXT("Confirmed lobby roster set for 2 players"), Session.GameInstance->HasConfirmedLobbyRoster());
		TestEqual(TEXT("Confirmed player count is 2"), Session.GameInstance->GetConfirmedPlayerCount(), 2);
	}

	// Cycle 2: Arena match with 2 players.
	if (!Session.TransitionToWorldPreservingViewport(*this, ARatRaceGameMode::StaticClass()))
	{
		return false;
	}
	TestEqual(TEXT("Same UGameViewportClient preserved in Cycle 2 Arena"), Session.PersistentViewport, InitialViewport);

	{
		ARatRaceGameMode* Mode2 = Cast<ARatRaceGameMode>(Session.CurrentWorld->GetAuthGameMode());
		ARatRacePlayerController* PC0 = Session.GetArenaPlayerController(0);
		ARatRaceHUD* PrimaryHud2 = PC0 ? Cast<ARatRaceHUD>(PC0->GetHUD()) : nullptr;
		if (!TestNotNull(TEXT("Cycle 2 GameMode valid"), Mode2) ||
			!TestNotNull(TEXT("Cycle 2 PC0 valid"), PC0) ||
			!TestNotNull(TEXT("Cycle 2 PrimaryHud valid"), PrimaryHud2))
		{
			return false;
		}

		TestEqual(TEXT("Cycle 2 active player count is 2"), Mode2->GetActivePlayerCount(), 2);
		TestEqual(TEXT("Cycle 2 joined local players is 2"), Session.GameInstance->GetJoinedPlayerCount(), 2);
		TestTrue(TEXT("Cycle 2 HUD mounted"), PrimaryHud2->IsHudWidgetMounted());
		TestEqual(TEXT("Cycle 2 viewport overlay has exactly 1 HUD widget"), Session.GetMountedOverlayWidgetCount(), 1);
		TestEqual(TEXT("Cycle 2 HUD has 2 player cards"), PrimaryHud2->GetCachedHudState().Players.Num(), 2);
		Session.VerifyGameOnlyInputMode(*this, PC0, TEXT("Cycle 2 Arena (2 players)"));

		if (!Session.PlayAllRoundsToMatchResults(*this, Mode2))
		{
			return false;
		}

		TestTrue(TEXT("Cycle 2 returns to main menu"), PC0->RequestReturnToMainMenu());
	}

	// Return to L_MainMenu #2: extra player removed (only primary player 0 remains), assemble 3-player roster.
	if (!Session.TransitionToWorldPreservingViewport(*this, AGameModeBase::StaticClass()))
	{
		return false;
	}
	TestEqual(TEXT("Same UGameViewportClient preserved after Cycle 2"), Session.PersistentViewport, InitialViewport);
	TestEqual(TEXT("Only primary local player remains in Menu #2 after 2-player match"), Session.GameInstance->GetJoinedPlayerCount(), 1);
	TestEqual(TEXT("Ready player count reset to 0 in Menu #2"), Session.GameInstance->GetReadyPlayerCount(), 0);
	TestFalse(TEXT("Confirmed lobby roster cleared in Menu #2"), Session.GameInstance->HasConfirmedLobbyRoster());

	{
		APlayerController* MenuPC2 = Session.CurrentWorld->GetFirstPlayerController();
		UUserWidget* MenuWidget2 = MenuPC2 ? CreateWidget<UUserWidget>(MenuPC2, MenuClass) : nullptr;
		TStrongObjectPtr<UUserWidget> MenuWidget2Guard(MenuWidget2);
		URatRaceLobbySubsystem* Lobby2 = Session.CurrentWorld->GetSubsystem<URatRaceLobbySubsystem>();
		if (!TestNotNull(TEXT("Menu #2 PC valid"), MenuPC2) ||
			!TestNotNull(TEXT("Menu #2 widget created"), MenuWidget2) ||
			!TestNotNull(TEXT("Menu #2 lobby valid"), Lobby2) ||
			!TestTrue(TEXT("Menu #2 lobby attaches"), Lobby2->AttachToMainMenu(MenuWidget2)))
		{
			return false;
		}

		UWidgetSwitcher* Switcher2 = Cast<UWidgetSwitcher>(MenuWidget2->WidgetTree->FindWidget(TEXT("PageSwitcher")));
		if (!TestNotNull(TEXT("Menu #2 PageSwitcher valid"), Switcher2))
		{
			return false;
		}
		Switcher2->SetActiveWidgetIndex(1);
		Session.TickWorld(0.016f);
		Session.VerifyMenuUIOnlyInputMode(*this, MenuPC2, TEXT("Menu #2 Lobby"));

		TestTrue(TEXT("Join 2nd player in Menu #2"), Lobby2->HandleJoinNextPlayer());
		TestTrue(TEXT("Join 3rd player in Menu #2"), Lobby2->HandleJoinNextPlayer());
		TestEqual(TEXT("Joined player count increased to 3"), Session.GameInstance->GetJoinedPlayerCount(), 3);

		TestTrue(TEXT("Ready P1 for 3-player match"), Lobby2->HandleTogglePlayerReady(0));
		TestTrue(TEXT("Ready P2 for 3-player match"), Lobby2->HandleTogglePlayerReady(1));
		TestTrue(TEXT("Ready P3 for 3-player match"), Lobby2->HandleTogglePlayerReady(2));
		TestTrue(TEXT("Launch 3-player match from lobby"), Lobby2->HandleStartMatch());
		TestTrue(TEXT("Confirmed lobby roster set for 3 players"), Session.GameInstance->HasConfirmedLobbyRoster());
		TestEqual(TEXT("Confirmed player count is 3"), Session.GameInstance->GetConfirmedPlayerCount(), 3);
	}

	// Cycle 3: Arena match with 3 players.
	if (!Session.TransitionToWorldPreservingViewport(*this, ARatRaceGameMode::StaticClass()))
	{
		return false;
	}
	TestEqual(TEXT("Same UGameViewportClient preserved in Cycle 3 Arena"), Session.PersistentViewport, InitialViewport);

	{
		ARatRaceGameMode* Mode3 = Cast<ARatRaceGameMode>(Session.CurrentWorld->GetAuthGameMode());
		ARatRacePlayerController* PC0 = Session.GetArenaPlayerController(0);
		ARatRaceHUD* PrimaryHud3 = PC0 ? Cast<ARatRaceHUD>(PC0->GetHUD()) : nullptr;
		if (!TestNotNull(TEXT("Cycle 3 GameMode valid"), Mode3) ||
			!TestNotNull(TEXT("Cycle 3 PC0 valid"), PC0) ||
			!TestNotNull(TEXT("Cycle 3 PrimaryHud valid"), PrimaryHud3))
		{
			return false;
		}

		TestEqual(TEXT("Cycle 3 active player count is 3"), Mode3->GetActivePlayerCount(), 3);
		TestEqual(TEXT("Cycle 3 joined local players is 3"), Session.GameInstance->GetJoinedPlayerCount(), 3);
		TestTrue(TEXT("Cycle 3 HUD mounted"), PrimaryHud3->IsHudWidgetMounted());
		TestEqual(TEXT("Cycle 3 viewport overlay has exactly 1 HUD widget"), Session.GetMountedOverlayWidgetCount(), 1);
		TestEqual(TEXT("Cycle 3 HUD has 3 player cards"), PrimaryHud3->GetCachedHudState().Players.Num(), 3);
		Session.VerifyGameOnlyInputMode(*this, PC0, TEXT("Cycle 3 Arena (3 players)"));

		TestTrue(TEXT("Direct return to menu for lobby cleanup check"),
			Session.GameInstance->ReturnToMainMenu(Session.CurrentWorld, TEXT("/Game/UI/Maps/L_MainMenu")));
	}

	// Part 2: WBP_MainMenu loss and recreation in URatRaceLobbySubsystem.
	if (!Session.TransitionToWorldPreservingViewport(*this, AGameModeBase::StaticClass()))
	{
		return false;
	}

	APlayerController* CleanupMenuPC = Session.CurrentWorld->GetFirstPlayerController();
	URatRaceLobbySubsystem* CleanupLobby = Session.CurrentWorld->GetSubsystem<URatRaceLobbySubsystem>();
	UUserWidget* LostMenuWidget = CleanupMenuPC ? CreateWidget<UUserWidget>(CleanupMenuPC, MenuClass) : nullptr;
	if (!TestNotNull(TEXT("Cleanup menu PC valid"), CleanupMenuPC) ||
		!TestNotNull(TEXT("Cleanup lobby subsystem valid"), CleanupLobby) ||
		!TestNotNull(TEXT("Initial WBP_MainMenu for loss test created"), LostMenuWidget) ||
		!TestTrue(TEXT("Lobby attaches to first WBP_MainMenu"), CleanupLobby->AttachToMainMenu(LostMenuWidget)))
	{
		return false;
	}

	if (FSlateApplication::IsInitialized())
	{
		TestTrue(TEXT("Lobby registered Slate InputProcessor while attached"), CleanupLobby->HasRegisteredInputProcessor());
	}
	TestTrue(TEXT("Lobby subscribed to OnLobbyStateChanged while attached"), CleanupLobby->HasLobbyStateChangedBinding());
	TestTrue(TEXT("Lobby created ActionRelays while attached"), CleanupLobby->GetActionRelayCount() > 0);
	TestNotNull(TEXT("Lobby panel root valid while attached"), CleanupLobby->GetLobbyPanelRoot());

	// Populate TransientNoticeText by selecting an unavailable mini-game card if present.
	if (CleanupLobby->GetDiscoveredMiniGameCardCount() > 1)
	{
		for (int32 CardIdx = 0; CardIdx < CleanupLobby->GetDiscoveredMiniGameCardCount(); ++CardIdx)
		{
			if (!CleanupLobby->SelectMiniGameCard(CardIdx))
			{
				break;
			}
		}
		TestFalse(TEXT("TransientNoticeText populated before menu loss"), CleanupLobby->GetTransientNoticeText().IsEmpty());
	}

	// Simulate WBP_MainMenu loss and let Tick() detect and detach cleanly.
	LostMenuWidget->RemoveFromParent();
	LostMenuWidget->MarkAsGarbage();
	Session.TickWorld(0.016f);

	TestFalse(TEXT("Lobby detached after WBP_MainMenu loss"), CleanupLobby->IsAttachedToMainMenu());
	TestFalse(TEXT("Lobby unregistered Slate InputProcessor on menu loss"), CleanupLobby->HasRegisteredInputProcessor());
	TestFalse(TEXT("Lobby unsubscribed from OnLobbyStateChanged on menu loss"), CleanupLobby->HasLobbyStateChangedBinding());
	TestTrue(TEXT("Lobby cleared TransientNoticeText on menu loss"), CleanupLobby->GetTransientNoticeText().IsEmpty());
	TestEqual(TEXT("Lobby cleared ActionRelays on menu loss"), CleanupLobby->GetActionRelayCount(), 0);
	TestNull(TEXT("Lobby cleared LobbyPanelRoot ref on menu loss"), CleanupLobby->GetLobbyPanelRoot());
	TestNull(TEXT("Lobby cleared JoinPlayerButton ref on menu loss"), CleanupLobby->GetJoinButton());
	TestNull(TEXT("Lobby cleared StartMatchButton ref on menu loss"), CleanupLobby->GetStartMatchButton());

	// Recreate WBP_MainMenu and verify clean re-attachment with no duplicated lobby panel.
	UUserWidget* RecreatedMenuWidget = CreateWidget<UUserWidget>(CleanupMenuPC, MenuClass);
	TStrongObjectPtr<UUserWidget> RecreatedMenuWidgetGuard(RecreatedMenuWidget);
	if (!TestNotNull(TEXT("Recreated WBP_MainMenu created"), RecreatedMenuWidget) ||
		!TestTrue(TEXT("Lobby re-attaches cleanly to recreated WBP_MainMenu"), CleanupLobby->AttachToMainMenu(RecreatedMenuWidget)))
	{
		return false;
	}

	UCanvasPanel* RecreatedPageLevels = Cast<UCanvasPanel>(RecreatedMenuWidget->WidgetTree->FindWidget(TEXT("Page_Levels")));
	if (!TestNotNull(TEXT("Recreated Page_Levels valid"), RecreatedPageLevels))
	{
		return false;
	}

	TestTrue(TEXT("Lobby attached to recreated WBP_MainMenu"), CleanupLobby->IsAttachedToMainMenu());
	if (FSlateApplication::IsInitialized())
	{
		TestTrue(TEXT("Lobby re-registered Slate InputProcessor on recreated menu"), CleanupLobby->HasRegisteredInputProcessor());
	}
	TestTrue(TEXT("Lobby re-subscribed to OnLobbyStateChanged on recreated menu"), CleanupLobby->HasLobbyStateChangedBinding());
	TestTrue(TEXT("TransientNoticeText remains empty on recreated menu"), CleanupLobby->GetTransientNoticeText().IsEmpty());
	TestEqual(TEXT("Recreated menu has exactly 1 RatRaceLobbyPanel"), CountLobbyPanelsInCanvas(RecreatedPageLevels), 1);

	// Detach and re-attach to the same menu widget instance: must reuse panel without duplicating it and keep controls functional.
	CleanupLobby->DetachFromMainMenu();
	TestFalse(TEXT("Explicit DetachFromMainMenu clears InputProcessor"), CleanupLobby->HasRegisteredInputProcessor());
	TestFalse(TEXT("Explicit DetachFromMainMenu clears OnLobbyStateChanged"), CleanupLobby->HasLobbyStateChangedBinding());
	TestEqual(TEXT("Explicit DetachFromMainMenu clears ActionRelays"), CleanupLobby->GetActionRelayCount(), 0);

	TestTrue(TEXT("Re-attaching to same WBP_MainMenu succeeds"), CleanupLobby->AttachToMainMenu(RecreatedMenuWidget));
	TestEqual(TEXT("Same WBP_MainMenu still has exactly 1 RatRaceLobbyPanel"), CountLobbyPanelsInCanvas(RecreatedPageLevels), 1);
	TestNotNull(TEXT("Re-attached JoinPlayerButton valid"), CleanupLobby->GetJoinButton());
	TestNotNull(TEXT("Re-attached StartMatchButton valid"), CleanupLobby->GetStartMatchButton());
	TestTrue(TEXT("Re-attached ActionRelays populated"), CleanupLobby->GetActionRelayCount() > 0);

	return true;
}

#endif
