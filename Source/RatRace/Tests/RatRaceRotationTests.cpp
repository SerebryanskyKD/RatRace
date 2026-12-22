#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "../CoopGameInstance.h"
#include "../RatRaceGameMode.h"
#include "../RatRaceCharacter.h"
#include "../RatRaceHUD.h"
#include "../RatRaceLobbySubsystem.h"
#include "../RatRacePlagueMode.h"
#include "../RatRacePlayerController.h"
#include "../RatRaceRotation.h"
#include "../RatRaceTugArena.h"
#include "../RatRaceTugMode.h"
#include "../SRatRaceMatchHUD.h"
#include "Blueprint/UserWidget.h"
#include "Blueprint/WidgetBlueprintGeneratedClass.h"
#include "Blueprint/WidgetTree.h"
#include "Animation/AnimSingleNodeInstance.h"
#include "Components/Button.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextBlock.h"
#include "Components/WidgetSwitcher.h"
#include "CoreGlobals.h"
#include "Engine/DirectionalLight.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "Engine/SkyLight.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/WorldSettings.h"
#include "InputKeyEventArgs.h"
#include "Misc/AutomationTest.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Slate/SGameLayerManager.h"
#include "UObject/StrongObjectPtr.h"
#include "Widgets/SOverlay.h"

namespace
{
	constexpr EAutomationTestFlags RotationTestFlags =
		EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter;

	TSubclassOf<ARatRaceGameMode> ResolveModeClassForMapPath(const FString& MapPath)
	{
		if (const FRatRaceMiniGameDef* Def = RatRaceMiniGames::FindByMapPath(RatRaceMiniGames::GetCatalog(), MapPath))
		{
			if (Def->Id == RatRaceMiniGames::PlagueRatId())
			{
				return ARatRacePlagueMode::StaticClass();
			}
			if (Def->Id == RatRaceMiniGames::TugOfWarId())
			{
				return ARatRaceTugMode::StaticClass();
			}
		}
		return ARatRaceGameMode::StaticClass();
	}

	struct FRatRaceRotationTestSession
	{
		~FRatRaceRotationTestSession()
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

		bool JoinAndReadyPlayers(FAutomationTestBase& Test, int32 PlayerCount)
		{
			while (GameInstance->GetJoinedPlayerCount() < PlayerCount)
			{
				if (!Test.TestTrue(TEXT("Join lobby player"), GameInstance->TryJoinNextPlayer()))
				{
					return false;
				}
			}
			for (int32 Index = 0; Index < PlayerCount; ++Index)
			{
				if (!Test.TestTrue(TEXT("Set lobby player ready"), GameInstance->SetPlayerReady(Index, true)))
				{
					return false;
				}
			}
			return true;
		}

		ARatRaceTugMode* StartTugArena(FAutomationTestBase& Test, int32 PlayerCount)
		{
			if (!StartMenuWorld(Test) || !JoinAndReadyPlayers(Test, PlayerCount))
			{
				return nullptr;
			}
			const FString Map = TEXT("/Game/coop/maps/L_TugOfWar");
			GameInstance->MapTravelHandler = [&Map](UObject*, const FString& Path) { return Path == Map; };
			const bool bLaunched = GameInstance->SetSelectedMiniGame(Map, FText::FromString(TEXT("Tug of War")))
				&& GameInstance->LaunchSelectedMiniGame(CurrentWorld);
			GameInstance->MapTravelHandler = {};
			if (!Test.TestTrue(TEXT("Tug launches directly without rotation"), bLaunched && !GameInstance->IsRandomMatchActive())
				|| !TransitionToWorldPreservingViewport(Test, ResolveModeClassForMapPath(Map)))
			{
				return nullptr;
			}
			return CurrentWorld->GetAuthGameMode<ARatRaceTugMode>();
		}

		ARatRacePlayerController* GetPlayer(int32 Index) const
		{
			ULocalPlayer* LocalPlayer = GameInstance->GetLocalPlayerByIndex(Index);
			return LocalPlayer ? Cast<ARatRacePlayerController>(LocalPlayer->PlayerController) : nullptr;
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

		bool AdvanceToPhase(FAutomationTestBase& Test, ARatRaceGameMode* Mode, ERatRaceMatchPhase Phase, int32 MaxFrames = 150)
		{
			for (int32 Frame = 0; Frame < MaxFrames && Mode && Mode->GetMatchPhase() != Phase; ++Frame)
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

	private:
		bool BeginPlayCurrentWorld(FAutomationTestBase& Test)
		{
			if (!CurrentWorld)
			{
				return false;
			}

			UWorld* PreviousGWorld = GWorld;
			GWorld = CurrentWorld;

			if (!CurrentWorld->bIsWorldInitialized)
			{
				CurrentWorld->InitWorld();
			}

			FURL Url;
			if (!CurrentWorld->SetGameMode(Url))
			{
				GWorld = PreviousGWorld;
				Test.AddError(TEXT("Failed to set GameMode for test world"));
				return false;
			}

			CurrentWorld->InitializeActorsForPlay(Url);
			CurrentWorld->BeginPlay();
			GWorld = PreviousGWorld;
			return true;
		}

		void AttachViewportOverlay(UGameViewportClient* ViewportClient)
		{
			if (!ViewportClient)
			{
				return;
			}

			OverlayWidget = SNew(SOverlay);
			LayerManager = SNew(SGameLayerManager);
			ViewportClient->SetViewportOverlayWidget(nullptr, OverlayWidget.ToSharedRef());
			ViewportClient->SetGameLayerManager(LayerManager);
		}

		void DetachViewportOverlay()
		{
			LayerManager.Reset();
			OverlayWidget.Reset();
		}

		static void EndPlayActors(UWorld* World, EEndPlayReason::Type Reason)
		{
			if (!World)
			{
				return;
			}

			for (FActorIterator It(World); It; ++It)
			{
				if (AActor* Actor = *It)
				{
					Actor->RouteEndPlay(Reason);
				}
			}
		}

		TSharedPtr<SOverlay> OverlayWidget;
		TSharedPtr<SGameLayerManager> LayerManager;
	};

	int32 FindActiveCue(const FRatRaceMatchHudState& Hud, int32 Index)
	{
		for (int32 Cue = 0; Cue < ARatRaceTugMode::CueCount; ++Cue)
		{
			const FString Key = ARatRaceTugMode::GetCueKey(Index, Cue).GetDisplayName(false).ToString();
			if (Hud.Players.IsValidIndex(Index) && Hud.Players[Index].QtePrompt.StartsWith(Key + TEXT(" /")))
			{
				return Cue;
			}
		}
		return INDEX_NONE;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FRatRaceShuffleBagAndPoolTest,
	"RatRace.Rotation.ShuffleBagAndPoolFiltering",
	RotationTestFlags)

bool FRatRaceShuffleBagAndPoolTest::RunTest(const FString& Parameters)
{
	// Empty and single-entry pools.
	FRatRaceShuffleBag Bag;
	Bag.Seed(42);
	TestTrue(TEXT("Empty pool returns NAME_None"), Bag.Next(TArray<FName>()).IsNone());

	const TArray<FName> SinglePool = { RatRaceMiniGames::CatPawsId() };
	TestEqual(TEXT("Single-entry pool returns its only item"), Bag.Next(SinglePool), RatRaceMiniGames::CatPawsId());
	TestEqual(TEXT("Single-entry pool repeats cleanly"), Bag.Next(SinglePool), RatRaceMiniGames::CatPawsId());

	// 2-game pool: never repeats consecutively across 20 draws (including cycle boundaries) and covers both per cycle.
	const TArray<FName> TwoPool = { RatRaceMiniGames::CatPawsId(), RatRaceMiniGames::PlagueRatId() };
	Bag.Seed(1337);
	FName Prev = NAME_None;
	for (int32 Draw = 0; Draw < 20; ++Draw)
	{
		const FName Current = Bag.Next(TwoPool);
		TestTrue(TEXT("Draw belongs to 2-game pool"), TwoPool.Contains(Current));
		if (!Prev.IsNone())
		{
			TestNotEqual(TEXT("2-game pool never repeats consecutively"), Current, Prev);
		}
		Prev = Current;
	}

	// 3-game pool: every cycle of 3 contains all 3 distinct games, and no consecutive repeats across boundaries.
	const TArray<FName> ThreePool = { FName(TEXT("GameA")), FName(TEXT("GameB")), FName(TEXT("GameC")) };
	Bag.Seed(2026);
	Prev = NAME_None;
	for (int32 Cycle = 0; Cycle < 6; ++Cycle)
	{
		TSet<FName> SeenInCycle;
		for (int32 Step = 0; Step < 3; ++Step)
		{
			const FName Current = Bag.Next(ThreePool);
			TestTrue(TEXT("Draw belongs to 3-game pool"), ThreePool.Contains(Current));
			if (!Prev.IsNone())
			{
				TestNotEqual(TEXT("3-game pool never repeats across cycle boundary"), Current, Prev);
			}
			SeenInCycle.Add(Current);
			Prev = Current;
		}
		TestEqual(TEXT("Each cycle covers every game in 3-game pool"), SeenInCycle.Num(), 3);
	}

	// Determinism for same seed.
	FRatRaceShuffleBag BagA;
	FRatRaceShuffleBag BagB;
	BagA.Seed(999);
	BagB.Seed(999);
	for (int32 i = 0; i < 10; ++i)
	{
		TestEqual(TEXT("Same seed produces identical sequence"), BagA.Next(ThreePool), BagB.Next(ThreePool));
	}

	// Pool filtering rules.
	TArray<FRatRaceMiniGameDef> SyntheticCatalog;
	{
		FRatRaceMiniGameDef& Good = SyntheticCatalog.AddDefaulted_GetRef();
		Good.Id = FName(TEXT("Good"));
		Good.MapPath = TEXT("/Game/ValidMap");
		Good.MinPlayers = 2;
		Good.MaxPlayers = 4;

		FRatRaceMiniGameDef& Disabled = SyntheticCatalog.AddDefaulted_GetRef();
		Disabled.Id = FName(TEXT("Disabled"));
		Disabled.MapPath = TEXT("/Game/ValidMap");
		Disabled.bEnabled = false;

		FRatRaceMiniGameDef& Excluded = SyntheticCatalog.AddDefaulted_GetRef();
		Excluded.Id = FName(TEXT("Excluded"));
		Excluded.MapPath = TEXT("/Game/ValidMap");
		Excluded.bInRandomRotation = false;

		FRatRaceMiniGameDef& MissingMap = SyntheticCatalog.AddDefaulted_GetRef();
		MissingMap.Id = FName(TEXT("MissingMap"));
		MissingMap.MapPath = TEXT("/Game/MissingMap");

		FRatRaceMiniGameDef& ThreePlus = SyntheticCatalog.AddDefaulted_GetRef();
		ThreePlus.Id = FName(TEXT("ThreePlus"));
		ThreePlus.MapPath = TEXT("/Game/ValidMap");
		ThreePlus.MinPlayers = 3;
		ThreePlus.MaxPlayers = 4;
	}

	const auto MapExists = [](const FString& Path) { return Path == TEXT("/Game/ValidMap"); };
	const TArray<FName> Pool2 = RatRaceMiniGames::BuildRotationPool(SyntheticCatalog, 2, MapExists);
	TestEqual(TEXT("2-player pool has only Good"), Pool2.Num(), 1);
	if (Pool2.Num() == 1)
	{
		TestEqual(TEXT("2-player pool entry is Good"), Pool2[0], FName(TEXT("Good")));
	}

	const TArray<FName> Pool3 = RatRaceMiniGames::BuildRotationPool(SyntheticCatalog, 3, MapExists);
	TestEqual(TEXT("3-player pool has Good and ThreePlus"), Pool3.Num(), 2);

	// Production catalog sanity.
	const TArray<FRatRaceMiniGameDef>& Catalog = RatRaceMiniGames::GetCatalog();
	TestNotNull(TEXT("Catalog contains CatPaws"), RatRaceMiniGames::FindById(Catalog, RatRaceMiniGames::CatPawsId()));
	TestNotNull(TEXT("Catalog contains PlagueRat"), RatRaceMiniGames::FindById(Catalog, RatRaceMiniGames::PlagueRatId()));
	TestNotNull(TEXT("Catalog contains Tug of War"), RatRaceMiniGames::FindById(Catalog, RatRaceMiniGames::TugOfWarId()));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FRatRaceRotationStateGuardsTest,
	"RatRace.Rotation.GameInstanceStateAndGuards",
	RotationTestFlags)

bool FRatRaceRotationStateGuardsTest::RunTest(const FString& Parameters)
{
	FRatRaceRotationTestSession Session;
	if (!Session.StartMenuWorld(*this))
	{
		return false;
	}

	UCoopGameInstance* GI = Session.GameInstance;
	GI->RandomMatchRounds = 3;

	if (!Session.JoinAndReadyPlayers(*this, 2))
	{
		return false;
	}

	// Failed travel on StartRandomMatch clears state cleanly.
	GI->MapTravelHandler = [](UObject*, const FString&) { return false; };
	TestFalse(TEXT("StartRandomMatch fails when travel handler rejects"), GI->StartRandomMatch(Session.CurrentWorld, 77));
	TestFalse(TEXT("Failed start leaves RandomMatch inactive"), GI->IsRandomMatchActive());

	// Successful start with captured travel path.
	TArray<FString> TraveledMaps;
	GI->MapTravelHandler = [&TraveledMaps](UObject*, const FString& MapPath)
	{
		TraveledMaps.Add(MapPath);
		return true;
	};

	GI->SetRandomMatchMode(true);
	TestTrue(TEXT("Random match mode selected"), GI->IsRandomMatchModeSelected());
	TestTrue(TEXT("CanLaunchSelectedMiniGame allows Random Match"), GI->CanLaunchSelectedMiniGame());
	TestTrue(TEXT("StartRandomMatch succeeds"), GI->StartRandomMatch(Session.CurrentWorld, 77));
	TestTrue(TEXT("RandomMatch active after start"), GI->IsRandomMatchActive());
	TestEqual(TEXT("First travel recorded"), TraveledMaps.Num(), 1);
	TestEqual(TEXT("Starts at round 1"), GI->GetRandomMatchState().CurrentRound, 1);

	// Cannot advance before committing scores for round 1.
	TestFalse(TEXT("Advance rejected before round 1 scores committed"), GI->AdvanceRandomMatchRound(Session.CurrentWorld, 1));

	// Commit round 1 scores once; duplicate commit rejected.
	TestTrue(TEXT("Commit round 1 scores"), GI->CommitRandomMatchRoundScores(1, { 1, 0 }));
	TestFalse(TEXT("Duplicate commit for round 1 rejected"), GI->CommitRandomMatchRoundScores(1, { 2, 0 }));
	TestFalse(TEXT("Mismatched round commit rejected"), GI->CommitRandomMatchRoundScores(2, { 2, 0 }));

	// Failed travel on advance rolls back state.
	const FRatRaceRotationMatchState BeforeFailedAdvance = GI->GetRandomMatchState();
	GI->MapTravelHandler = [](UObject*, const FString&) { return false; };
	TestFalse(TEXT("Advance fails when travel rejects"), GI->AdvanceRandomMatchRound(Session.CurrentWorld, 1));
	TestEqual(TEXT("Round preserved after failed travel"), GI->GetRandomMatchState().CurrentRound, BeforeFailedAdvance.CurrentRound);
	TestEqual(TEXT("CurrentGameId preserved after failed travel"), GI->GetRandomMatchState().CurrentGameId, BeforeFailedAdvance.CurrentGameId);

	// Real advance succeeds and picks a different game.
	GI->MapTravelHandler = [&TraveledMaps](UObject*, const FString& MapPath)
	{
		TraveledMaps.Add(MapPath);
		return true;
	};
	const FName Round1Game = GI->GetRandomMatchState().CurrentGameId;
	TestTrue(TEXT("Advance from round 1 to round 2"), GI->AdvanceRandomMatchRound(Session.CurrentWorld, 1));
	TestFalse(TEXT("Double advance with stale round 1 rejected"), GI->AdvanceRandomMatchRound(Session.CurrentWorld, 1));
	TestEqual(TEXT("Now at round 2"), GI->GetRandomMatchState().CurrentRound, 2);
	TestNotEqual(TEXT("Round 2 game differs from round 1"), GI->GetRandomMatchState().CurrentGameId, Round1Game);

	// Selecting a specific mini-game clears bRandomMatchModeSelected.
	TestTrue(TEXT("SetSelectedMiniGame succeeds"), GI->SetSelectedMiniGame(TEXT("/Game/coop/maps/L_RatRace"), FText::FromString(TEXT("Cat Paws"))));
	TestFalse(TEXT("SetSelectedMiniGame clears Random Match selection"), GI->IsRandomMatchModeSelected());

	// ResetLobbyForMainMenu clears RandomMatch active state too.
	GI->ResetLobbyForMainMenu();
	TestFalse(TEXT("ResetLobbyForMainMenu clears active RandomMatch"), GI->IsRandomMatchActive());
	TestFalse(TEXT("ResetLobbyForMainMenu clears RandomMatch selection"), GI->IsRandomMatchModeSelected());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FRatRaceRotationLobbyUiTest,
	"RatRace.Rotation.LobbySelectionAndStartGating",
	RotationTestFlags)

bool FRatRaceRotationLobbyUiTest::RunTest(const FString& Parameters)
{
	FRatRaceRotationTestSession Session;
	if (!Session.StartMenuWorld(*this))
	{
		return false;
	}

	UWidgetBlueprintGeneratedClass* MenuClass = LoadObject<UWidgetBlueprintGeneratedClass>(
		nullptr, TEXT("/Game/UI/Blueprints/WBP_MainMenu.WBP_MainMenu_C"));
	APlayerController* MenuPC = Session.CurrentWorld->GetFirstPlayerController();
	UUserWidget* MenuWidget = (MenuPC && MenuClass) ? CreateWidget<UUserWidget>(MenuPC, MenuClass) : nullptr;
	TStrongObjectPtr<UUserWidget> MenuGuard(MenuWidget);
	URatRaceLobbySubsystem* Lobby = Session.CurrentWorld->GetSubsystem<URatRaceLobbySubsystem>();
	if (!TestNotNull(TEXT("MenuWidget created"), MenuWidget) ||
		!TestNotNull(TEXT("Lobby subsystem valid"), Lobby))
	{
		return false;
	}

	MenuWidget->AddToViewport();
	if (!TestTrue(TEXT("Lobby attached to main menu"), Lobby->AttachToMainMenu(MenuWidget)))
	{
		return false;
	}

	if (UWidgetSwitcher* Switcher = Cast<UWidgetSwitcher>(MenuWidget->WidgetTree->FindWidget(TEXT("PageSwitcher"))))
	{
		Switcher->SetActiveWidgetIndex(1);
	}

	TestNotNull(TEXT("Random Match button constructed"), Lobby->GetRandomMatchButton());
	TestFalse(TEXT("Random Match is off initially (Cat Paws auto-selected)"), Lobby->IsRandomMatchModeSelected());
	TestEqual(TEXT("Card 0 selected initially"), Lobby->GetSelectedMiniGameCardIndex(), 0);

	// Select Random Match via button API.
	TestTrue(TEXT("SelectRandomMatchMode succeeds"), Lobby->SelectRandomMatchMode());
	TestTrue(TEXT("Random Match mode active in lobby"), Lobby->IsRandomMatchModeSelected());
	TestEqual(TEXT("Card selection cleared in Random Match mode"), Lobby->GetSelectedMiniGameCardIndex(), INDEX_NONE);
	TestTrue(TEXT("Selected text mentions Random Match"),
		Lobby->GetSelectedMiniGameTextBlock() && Lobby->GetSelectedMiniGameTextBlock()->GetText().ToString().Contains(TEXT("Random Match")));
	TestTrue(TEXT("Rules text mentions random mini-game"),
		Lobby->GetSelectedMiniGameRulesTextBlock() && Lobby->GetSelectedMiniGameRulesTextBlock()->GetText().ToString().Contains(TEXT("random mini-game")));
	TestTrue(TEXT("Each available game plays once before repeats"),
		Lobby->GetSelectedMiniGameRulesTextBlock() && Lobby->GetSelectedMiniGameRulesTextBlock()->GetText().ToString().Contains(TEXT("once before repeats")));

	// Start gating still enforces 2+ ready players.
	TestFalse(TEXT("Start disabled with 1 player in Random Match"), Lobby->GetStartMatchButton()->GetIsEnabled());
	Lobby->HandleTogglePlayerReady(0);
	TestFalse(TEXT("Start still disabled with 1 ready player"), Lobby->GetStartMatchButton()->GetIsEnabled());
	Lobby->HandleJoinNextPlayer();
	TestFalse(TEXT("Start disabled while P2 not ready"), Lobby->GetStartMatchButton()->GetIsEnabled());
	Lobby->HandleTogglePlayerReady(1);
	TestTrue(TEXT("Start enabled when 2/2 players ready in Random Match"), Lobby->GetStartMatchButton()->GetIsEnabled());

	// Keyboard M toggles Random Match off back to Cat Paws, and again back to Random Match.
	TestTrue(TEXT("Key M toggles Random Match off"), Lobby->HandleLobbyKeyInput(EKeys::M, FInputDeviceId()));
	TestFalse(TEXT("Random Match toggled off"), Lobby->IsRandomMatchModeSelected());
	TestEqual(TEXT("Cat Paws card re-selected"), Lobby->GetSelectedMiniGameCardIndex(), 0);

	TestTrue(TEXT("Key M toggles Random Match back on"), Lobby->HandleLobbyKeyInput(EKeys::M, FInputDeviceId()));
	TestTrue(TEXT("Random Match toggled back on"), Lobby->IsRandomMatchModeSelected());

	// Selecting a specific card turns off Random Match.
	TestTrue(TEXT("Selecting Plague Rat card clears Random Match"), Lobby->SelectMiniGameCard(1));
	TestFalse(TEXT("Random Match cleared after card click"), Lobby->IsRandomMatchModeSelected());
	TestTrue(TEXT("Tug of War card selectable"), Lobby->SelectMiniGameCard(2));
	TestEqual(TEXT("Tug of War card map"), Lobby->GetMiniGameCardMapPath(2), FString(TEXT("/Game/coop/maps/L_TugOfWar")));
	TestTrue(TEXT("Fourth and fifth cards still unavailable"), Lobby->GetMiniGameCardMapPath(3).IsEmpty() && Lobby->GetMiniGameCardMapPath(4).IsEmpty());

	Lobby->DetachFromMainMenu();
	MenuWidget->RemoveFromParent();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FRatRaceRotationEndToEndTest,
	"RatRace.Rotation.EndToEndMultiRoundCrossModeAndRematch",
	RotationTestFlags)

bool FRatRaceRotationEndToEndTest::RunTest(const FString& Parameters)
{
	FRatRaceRotationTestSession Session;
	if (!Session.StartMenuWorld(*this))
	{
		return false;
	}

	UCoopGameInstance* GI = Session.GameInstance;
	GI->RandomMatchRounds = 3;
	if (!Session.JoinAndReadyPlayers(*this, 2))
	{
		return false;
	}

	FString PendingTravelMap;
	GI->MapTravelHandler = [&PendingTravelMap](UObject*, const FString& MapPath)
	{
		PendingTravelMap = MapPath;
		return true;
	};

	GI->SetRandomMatchMode(true);
	if (!TestTrue(TEXT("Launch Random Match"), GI->LaunchSelectedMiniGame(Session.CurrentWorld)))
	{
		return false;
	}

	TArray<FName> PlayedIds;
	for (int32 ExpectedRound = 1; ExpectedRound <= 3; ++ExpectedRound)
	{
		const FString RoundMap = PendingTravelMap;
		PendingTravelMap.Reset();
		if (!TestFalse(TEXT("Travel map populated for round"), RoundMap.IsEmpty()))
		{
			return false;
		}

		const TSubclassOf<ARatRaceGameMode> ModeClass = ResolveModeClassForMapPath(RoundMap);
		if (!Session.TransitionToWorldPreservingViewport(*this, ModeClass))
		{
			return false;
		}

		ARatRaceGameMode* Mode = Session.CurrentWorld->GetAuthGameMode<ARatRaceGameMode>();
		if (!TestNotNull(TEXT("Arena GameMode active"), Mode))
		{
			return false;
		}

		TestTrue(TEXT("Arena recognizes active Random Match round"), Mode->IsRandomMatchRound());
		TestEqual(TEXT("Arena round matches Random Match round"), Mode->GetCurrentRound(), ExpectedRound);
		TestEqual(TEXT("Arena total rounds matches Random Match total"), Mode->GetTotalRounds(), 3);
		PlayedIds.Add(Mode->GetMiniGameId());

		if (!Session.AdvanceToPhase(*this, Mode, ERatRaceMatchPhase::Playing))
		{
			return false;
		}

		const FRatRaceMatchHudState PlayingHud = Mode->BuildMatchHudState();
		TestEqual(TEXT("HUD reports Random Match label"), PlayingHud.MatchModeLabel, FString(TEXT("Random Match")));
		TestEqual(TEXT("HUD reports current round"), PlayingHud.CurrentRound, ExpectedRound);

		// Let each mode resolve the round without player input.
		for (int32 Frame = 0; Frame < 150 && Mode->GetMatchPhase() == ERatRaceMatchPhase::Playing; ++Frame)
		{
			Session.TickWorld(0.5f);
		}
		Session.TickWorld(0.016f);
		if (!TestEqual(TEXT("Round reached RoundResults"), Mode->GetMatchPhase(), ERatRaceMatchPhase::RoundResults))
		{
			return false;
		}

		const FRatRaceMatchHudState ResultsHud = Mode->BuildMatchHudState();
		TestTrue(TEXT("Round results summary includes cumulative Scores line"),
			ResultsHud.OutcomeSummary.Contains(TEXT("Scores:")));
		TestTrue(TEXT("Round scores committed to GameInstance"), GI->GetRandomMatchState().bRoundScoresCommitted);

		// Let RoundResults timer expire -> travels to next arena for rounds 1-2, or enters MatchResults on round 3.
		if (ExpectedRound < 3)
		{
			for (int32 Frame = 0; Frame < 80 && PendingTravelMap.IsEmpty(); ++Frame)
			{
				Session.TickWorld(0.1f);
			}
			TestFalse(TEXT("Next arena travel triggered after round results"), PendingTravelMap.IsEmpty());
		}
		else
		{
			if (!Session.AdvanceToPhase(*this, Mode, ERatRaceMatchPhase::MatchResults))
			{
				return false;
			}
			TestTrue(TEXT("Random Match marked finished"), GI->GetRandomMatchState().bFinished);
			TestTrue(TEXT("No map travel triggered after final round"), PendingTravelMap.IsEmpty());

			// Trigger Rematch from MatchResults.
			TestTrue(TEXT("StartNextMatch triggers Random Match rematch"), Mode->StartNextMatch());
			TestFalse(TEXT("Rematch triggers travel to new round 1 map"), PendingTravelMap.IsEmpty());
			TestEqual(TEXT("Rematch resets CurrentRound to 1"), GI->GetRandomMatchState().CurrentRound, 1);
			TestEqual(TEXT("Rematch preserves 2-player roster"), GI->GetRandomMatchState().PlayerCount, 2);
			TestEqual(TEXT("Rematch resets player 0 score to 0"), GI->GetRandomMatchState().Scores[0], 0);
			TestEqual(TEXT("Rematch resets player 1 score to 0"), GI->GetRandomMatchState().Scores[1], 0);
		}
	}

	// Each catalog entry is used once across the three rounds.
	TestEqual(TEXT("Played 3 rounds"), PlayedIds.Num(), 3);
	TestNotEqual(TEXT("Round 2 differs from round 1"), PlayedIds[1], PlayedIds[0]);
	TestNotEqual(TEXT("Round 3 differs from round 2"), PlayedIds[2], PlayedIds[1]);
	TestTrue(TEXT("Cat Paws appeared in rotation"), PlayedIds.Contains(RatRaceMiniGames::CatPawsId()));
	TestTrue(TEXT("Plague Rat appeared in rotation"), PlayedIds.Contains(RatRaceMiniGames::PlagueRatId()));
	TestTrue(TEXT("Tug of War appeared in rotation"), PlayedIds.Contains(RatRaceMiniGames::TugOfWarId()));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FRatRaceRotationPauseExitAndIsolationTest,
	"RatRace.Rotation.PauseExitClearsRotationAndAllowsSingleMode",
	RotationTestFlags)

bool FRatRaceRotationPauseExitAndIsolationTest::RunTest(const FString& Parameters)
{
	FRatRaceRotationTestSession Session;
	if (!Session.StartMenuWorld(*this))
	{
		return false;
	}

	UCoopGameInstance* GI = Session.GameInstance;
	if (!Session.JoinAndReadyPlayers(*this, 3))
	{
		return false;
	}

	FString PendingTravelMap;
	GI->MapTravelHandler = [&PendingTravelMap](UObject*, const FString& MapPath)
	{
		PendingTravelMap = MapPath;
		return true;
	};

	GI->SetRandomMatchMode(true);
	if (!TestTrue(TEXT("Start 3-player Random Match"), GI->StartRandomMatch(Session.CurrentWorld, 123)))
	{
		return false;
	}

	if (!Session.TransitionToWorldPreservingViewport(*this, ResolveModeClassForMapPath(PendingTravelMap)))
	{
		return false;
	}

	ARatRaceGameMode* RotationMode = Session.CurrentWorld->GetAuthGameMode<ARatRaceGameMode>();
	if (!TestNotNull(TEXT("Rotation arena mode active"), RotationMode))
	{
		return false;
	}

	TestTrue(TEXT("Rotation mode active on 3-player arena"), RotationMode->IsRandomMatchRound());
	TestTrue(TEXT("Open pause menu during Random Match"), RotationMode->OpenPauseMenu());
	RotationMode->RequestExitToMainMenuConfirmation();

	// Reset lobby as ReturnToMainMenu does, then return to menu world and launch single Cat Paws match.
	GI->ResetLobbyForMainMenu();
	TestFalse(TEXT("RandomMatch inactive after menu reset"), GI->IsRandomMatchActive());
	TestFalse(TEXT("RandomMatch mode unselected after menu reset"), GI->IsRandomMatchModeSelected());
	TestEqual(TEXT("Lobby reset to 1 player"), GI->GetJoinedPlayerCount(), 1);

	if (!Session.TransitionToWorldPreservingViewport(*this, AGameModeBase::StaticClass()))
	{
		return false;
	}

	if (!Session.JoinAndReadyPlayers(*this, 2))
	{
		return false;
	}

	TestTrue(TEXT("Select Cat Paws directly"), GI->SetSelectedMiniGame(TEXT("/Game/coop/maps/L_RatRace"), FText::FromString(TEXT("Cat Paws"))));
	TestTrue(TEXT("Confirm single-mode roster"), GI->ConfirmLobbyRoster());

	if (!Session.TransitionToWorldPreservingViewport(*this, ARatRaceGameMode::StaticClass()))
	{
		return false;
	}

	ARatRaceGameMode* SingleMode = Session.CurrentWorld->GetAuthGameMode<ARatRaceGameMode>();
	if (!TestNotNull(TEXT("Single-mode arena active"), SingleMode))
	{
		return false;
	}

	TestFalse(TEXT("Single-mode arena is not a Random Match round"), SingleMode->IsRandomMatchRound());
	TestTrue(TEXT("Single-mode HUD has empty MatchModeLabel"), SingleMode->BuildMatchHudState().MatchModeLabel.IsEmpty());
	const ARatRaceCharacter* Rat = Cast<ARatRaceCharacter>(Session.GetPlayer(0)->GetPawn());
	if (TestNotNull(TEXT("New pawn after returning to menu and relaunching"), Rat))
	{
		TestEqual(TEXT("Relaunch shows the normal mesh"), GetFNameSafe(Rat->GetMesh()->GetSkeletalMeshAsset()), FName(TEXT("SK_Rat")));
		TestFalse(TEXT("Relaunch clears prior infection"), Rat->IsPlagueInfected());
		TestFalse(TEXT("Relaunch clears prior stun"), Rat->IsPlagueStunned());
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FRatRaceTugPlayerConfigurationTest,
	"RatRace.TugOfWar.PlayerConfigurationAndArena",
	RotationTestFlags)

bool FRatRaceTugPlayerConfigurationTest::RunTest(const FString& Parameters)
{
	for (const FRatRaceMiniGameDef& Entry : RatRaceMiniGames::GetCatalog())
	{
		UPackage* Package = LoadPackage(nullptr, *Entry.MapPath, LOAD_None);
		TestNotNull(*Entry.MapPath, Package ? UWorld::FindWorldInPackage(Package) : nullptr);
	}
	for (const int32 Count : { 2, 3, 4 })
	{
		FRatRaceRotationTestSession Session;
		ARatRaceTugMode* Mode = Session.StartTugArena(*this, Count);
		if (!TestNotNull(TEXT("Tug mode starts"), Mode) || !Session.AdvanceToPhase(*this, Mode, ERatRaceMatchPhase::Playing))
		{
			return false;
		}
		TestEqual(TEXT("Arena has exactly the confirmed roster"), Mode->GetAlivePlayerCount(), Count);
		TestEqual(TEXT("Local player count stays fixed"), Session.GameInstance->GetNumLocalPlayers(), Count);
		TestEqual(TEXT("Three compatible games for this roster"), Session.GameInstance->GetRandomMatchPool(Count).Num(), 3);
		TestNull(TEXT("Tug has no cat paws"), Mode->GetActiveCatPawsHazard());
		TActorIterator<ARatRaceTugArena> Builder(Session.CurrentWorld);
		if (!TestTrue(TEXT("Tug arena is built"), bool(Builder)))
		{
			return false;
		}
		TInlineComponentArray<UStaticMeshComponent*> Meshes(*Builder);
		int32 CollidingSections = 0;
		for (const UStaticMeshComponent* Mesh : Meshes)
		{
			CollidingSections += Mesh->GetCollisionEnabled() != ECollisionEnabled::NoCollision ? 1 : 0;
		}
		TestEqual(TEXT("Three walkable sections per player and a void elsewhere"), CollidingSections, Count * 3);
		const FRatRaceMatchHudState Hud = Mode->BuildMatchHudState();
		for (int32 Index = 0; Index < Count; ++Index)
		{
			ARatRacePlayerController* Controller = Session.GetPlayer(Index);
			if (!TestNotNull(TEXT("Roster controller is valid"), Controller))
			{
				return false;
			}
			TestTrue(TEXT("Tug Enhanced Input context is installed"), Controller->HasTugMappings());
			TestFalse(TEXT("Movement is disabled in Tug"), Mode->CanPlayerMoveOrJump(Controller));
			TestFalse(TEXT("Tail grab is disabled in Tug"), Mode->CanPlayerUseTailGrab(Controller));
			const ARatRaceCharacter* Rat = Cast<ARatRaceCharacter>(Controller->GetPawn());
			if (!TestNotNull(TEXT("Local controller has a rat"), Rat))
			{
				return false;
			}
			TestFalse(TEXT("Tug has no infection"), Rat->IsPlagueInfected());
			TestEqual(TEXT("Player color kept in HUD"), Hud.Players[Index].Color, UCoopGameInstance::GetDefaultPlayerColor(Index));
			TestTrue(TEXT("Each rat has a playable prompt"), FindActiveCue(Hud, Index) != INDEX_NONE);
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FRatRaceTugInputAndPauseTest,
	"RatRace.TugOfWar.QteInputAndPause",
	RotationTestFlags)

bool FRatRaceTugInputAndPauseTest::RunTest(const FString& Parameters)
{
	FRatRaceRotationTestSession Session;
	ARatRaceTugMode* Mode = Session.StartTugArena(*this, 3);
	if (!TestNotNull(TEXT("Tug mode starts"), Mode))
	{
		return false;
	}
	ARatRacePlayerController* First = Session.GetPlayer(0);
	ARatRacePlayerController* Second = Session.GetPlayer(1);
	if (!TestNotNull(TEXT("First player"), First) || !TestNotNull(TEXT("Second player"), Second))
	{
		return false;
	}
	TestFalse(TEXT("Inputs are ignored during countdown"), Mode->SubmitCue(First, 0, 0));
	if (!Session.AdvanceToPhase(*this, Mode, ERatRaceMatchPhase::Playing))
	{
		return false;
	}
	const FRatRaceMatchHudState Initial = Mode->BuildMatchHudState();
	const int32 FirstCue = FindActiveCue(Initial, 0);
	const int32 SecondCue = FindActiveCue(Initial, 1);
	if (!TestTrue(TEXT("Both players have independent current cues"), FirstCue >= 0 && SecondCue >= 0))
	{
		return false;
	}
	const FKey FirstKey = ARatRaceTugMode::GetCueKey(0, FirstCue);
	First->InputKey(FInputKeyEventArgs(nullptr, FInputDeviceId::CreateFromInternalId(0), FirstKey, IE_Pressed, 0u));
	Session.TickWorld();
	FRatRaceMatchHudState Hud = Mode->BuildMatchHudState();
	TestEqual(TEXT("Enhanced Input dispatches the correct keyboard key"), Hud.Players[0].QtePrompt, FString(TEXT("Pulled")));
	TestEqual(TEXT("Player 1 input does not answer player 2"), Hud.Players[1].QtePrompt, Initial.Players[1].QtePrompt);
	TestFalse(TEXT("Same window cannot be scored twice"), Mode->SubmitCue(First, 0, FirstCue));
	TestFalse(TEXT("Secondary controller cannot submit another keyboard slot"), Mode->SubmitCue(Second, 0, FirstCue));
	TestTrue(TEXT("Secondary controller can answer its own cue"), Mode->SubmitCue(Second, INDEX_NONE, (SecondCue + 1) % ARatRaceTugMode::CueCount));
	Hud = Mode->BuildMatchHudState();
	TestEqual(TEXT("Incorrect cue receives distinct feedback"), Hud.Players[1].QtePrompt, FString(TEXT("Wrong key")));

	for (int32 Frame = 0; Frame < 19 && FindActiveCue(Hud, 0) == INDEX_NONE; ++Frame)
	{
		Session.TickWorld(0.1f);
		Hud = Mode->BuildMatchHudState();
	}
	TestTrue(TEXT("Holding a key does not answer the next window"), FindActiveCue(Hud, 0) != INDEX_NONE);
	const FRatRaceMatchHudState BeforePause = Mode->BuildMatchHudState();
	TestTrue(TEXT("Escape/Start action opens shared pause"), First->RequestTogglePause());
	for (int32 Frame = 0; Frame < 18; ++Frame)
	{
		Session.TickWorld(0.1f);
	}
	Hud = Mode->BuildMatchHudState();
	TestEqual(TEXT("Round time freezes"), Hud.TimeRemainingSeconds, BeforePause.TimeRemainingSeconds);
	TestEqual(TEXT("Cue time freezes"), Hud.Players[0].QteWindowFraction, BeforePause.Players[0].QteWindowFraction);
	TestEqual(TEXT("Section timer and text freeze"), Hud.ModeStatusText, BeforePause.ModeStatusText);
	TestEqual(TEXT("Rat position freezes"), Hud.Players[0].QteWorldLocation, BeforePause.Players[0].QteWorldLocation);
	TestFalse(TEXT("Input while paused cannot resolve cue"), Mode->SubmitCue(First, 0, 0));
	Mode->RequestExitToMainMenuConfirmation();
	Mode->CancelExitToMainMenuConfirmation();
	TestTrue(TEXT("Cancel keeps the match paused"), Mode->IsMatchPaused());
	TestTrue(TEXT("Resume returns to the same cue"), Mode->ResumeMatch());
	First->FlushPressedKeys();
	First->InputKey(FInputKeyEventArgs(nullptr, FInputDeviceId::CreateFromInternalId(0), FirstKey, IE_Repeat, 0u));
	Session.TickWorld();
	const int32 ResumedCue = FindActiveCue(Mode->BuildMatchHudState(), 0);
	TestEqual(TEXT("A repeat from a held key cannot answer the cue after pause"), ResumedCue, FindActiveCue(BeforePause, 0));
	First->InputKey(FInputKeyEventArgs(nullptr, FInputDeviceId::CreateFromInternalId(0), FirstKey, IE_Released, 0u));
	TestTrue(TEXT("Resumed cue can be answered"), Mode->SubmitCue(First, 0, ResumedCue));
	bool bObservedMiss = false;
	for (int32 Frame = 0; Frame < 18 && !bObservedMiss; ++Frame)
	{
		Session.TickWorld(0.1f);
		bObservedMiss = Mode->BuildMatchHudState().Players[2].QtePrompt == TEXT("Missed");
	}
	TestTrue(TEXT("Unanswered cue expires with missed feedback"), bObservedMiss);
	TestFalse(TEXT("Input in the feedback gap is ignored"), Mode->SubmitCue(First, 0, 0));
	const ARatRaceHUD* RatHUD = Cast<ARatRaceHUD>(First->GetHUD());
	TestTrue(TEXT("Pause reopens after resume"), First->RequestTogglePause());
	Mode->RequestExitToMainMenuConfirmation();
	TestTrue(TEXT("Confirm Exit requests main-menu travel"), Mode->ConfirmExitMatchToMainMenu());
	TestEqual(TEXT("Pause exit map"), Session.GameInstance->GetWorldContext()->TravelURL, FString(TEXT("/Game/UI/Maps/L_MainMenu")));
	TestFalse(TEXT("Tug input is unregistered before travel"), First->HasTugMappings());
	TestTrue(TEXT("Tug HUD unmounts before travel"), RatHUD && !RatHUD->IsHudWidgetMounted());
	TestFalse(TEXT("No new cue is accepted while leaving"), Mode->SubmitCue(First, 0, 0));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FRatRaceTugSectionsAndScoringTest,
	"RatRace.TugOfWar.SectionsScoringAndRematch",
	RotationTestFlags)

bool FRatRaceTugSectionsAndScoringTest::RunTest(const FString& Parameters)
{
	FRatRaceRotationTestSession Session;
	ARatRaceTugMode* Mode = Session.StartTugArena(*this, 4);
	if (!TestNotNull(TEXT("Tug mode starts"), Mode) || !Session.AdvanceToPhase(*this, Mode, ERatRaceMatchPhase::Playing))
	{
		return false;
	}
	bool bSawFirstFall = false;
	bool bSawSecondFall = false;
	bool bSecondSectionIntactBefore20s = false;
	double ElapsedSeconds = 0.0;
	for (int32 Frame = 0; Frame < 330 && Mode->GetMatchPhase() == ERatRaceMatchPhase::Playing; ++Frame)
	{
		const FRatRaceMatchHudState Hud = Mode->BuildMatchHudState();
		const bool bSecondSection = Hud.ModeStatusText.StartsWith(TEXT("Section 2 drops"));
		const bool bThirdSection = Hud.ModeStatusText.StartsWith(TEXT("Section 3: safe"));
		if (ElapsedSeconds >= 18.0 && ElapsedSeconds < 19.5)
		{
			bSecondSectionIntactBefore20s |= bSecondSection && !Hud.Players[3].bIsEliminated;
		}
		bSawFirstFall |= bSecondSection && Hud.Players[2].bIsEliminated && !Hud.Players[3].bIsEliminated;
		bSawSecondFall |= bThirdSection && bSawFirstFall && ElapsedSeconds >= 19.9 && Hud.Players[3].bIsEliminated;
		for (const int32 Index : { 0, 1, 3 })
		{
			const int32 Cue = FindActiveCue(Hud, Index);
			if (Cue >= 0 && (Index != 3 || Hud.TimeRemainingSeconds > 14.5f))
			{
				Mode->SubmitCue(Session.GetPlayer(Index), INDEX_NONE, Cue);
			}
		}
		Session.TickWorld(0.1f);
		ElapsedSeconds += 0.1;
	}
	TestTrue(TEXT("Section 2 stays intact before 20 seconds"), bSecondSectionIntactBefore20s);
	TestTrue(TEXT("First drop removes only the rat on section 1"), bSawFirstFall);
	TestTrue(TEXT("Second drop removes the rat on section 2 at 20 seconds"), bSawSecondFall);
	TestTrue(TEXT("Round reaches 30 second timeout before ending"), ElapsedSeconds >= 29.9);
	if (TActorIterator<ARatRaceTugArena> ArenaIt(Session.CurrentWorld); TestTrue(TEXT("Tug arena still exists at timeout"), bool(ArenaIt)))
	{
		TInlineComponentArray<UStaticMeshComponent*> Meshes(*ArenaIt);
		int32 RemainingCollidingSections = 0;
		for (const UStaticMeshComponent* Mesh : Meshes)
		{
			RemainingCollidingSections += Mesh->GetCollisionEnabled() != ECollisionEnabled::NoCollision ? 1 : 0;
		}
		TestEqual(TEXT("Only the third (outer) section per player remains colliding after both drops"), RemainingCollidingSections, 4);
	}
	TestEqual(TEXT("Both players on section 3 survive to timeout"), Mode->GetAlivePlayerCount(), 2);
	TestEqual(TEXT("Timeout reaches round results"), Mode->GetMatchPhase(), ERatRaceMatchPhase::RoundResults);
	Mode->FinishCurrentRound();
	TestEqual(TEXT("P1 earns a single point"), Mode->GetPlayerScore(0), 1);
	TestEqual(TEXT("P2 earns a single point"), Mode->GetPlayerScore(1), 1);
	TestEqual(TEXT("Fallen P3 earns zero"), Mode->GetPlayerScore(2), 0);
	TestEqual(TEXT("Fallen P4 earns zero"), Mode->GetPlayerScore(3), 0);

	if (!Session.AdvanceToPhase(*this, Mode, ERatRaceMatchPhase::Playing))
	{
		return false;
	}
	TestEqual(TEXT("All rats reset to the platforms"), Mode->GetAlivePlayerCount(), 4);
	TestTrue(TEXT("New round starts from section 1"), Mode->BuildMatchHudState().ModeStatusText.StartsWith(TEXT("Section 1 drops")));
	Session.AdvanceToPhase(*this, Mode, ERatRaceMatchPhase::RoundResults);
	TestEqual(TEXT("Simultaneous falls can leave no survivors"), Mode->GetAlivePlayerCount(), 0);
	TestEqual(TEXT("Zero survivors leaves P1 score unchanged"), Mode->GetPlayerScore(0), 1);
	TestEqual(TEXT("Zero survivors leaves P2 score unchanged"), Mode->GetPlayerScore(1), 1);
	TestEqual(TEXT("Zero survivors leaves P3 score unchanged"), Mode->GetPlayerScore(2), 0);
	TestEqual(TEXT("Zero survivors leaves P4 score unchanged"), Mode->GetPlayerScore(3), 0);

	if (!Session.AdvanceToPhase(*this, Mode, ERatRaceMatchPhase::Playing))
	{
		return false;
	}
	for (int32 Frame = 0; Frame < 125 && Mode->GetMatchPhase() == ERatRaceMatchPhase::Playing; ++Frame)
	{
		const int32 Cue = FindActiveCue(Mode->BuildMatchHudState(), 0);
		if (Cue >= 0)
		{
			Mode->SubmitCue(Session.GetPlayer(0), INDEX_NONE, Cue);
		}
		Session.TickWorld(0.1f);
	}
	TestEqual(TEXT("Last rat wins before the match timer expires"), Mode->GetMatchPhase(), ERatRaceMatchPhase::RoundResults);
	TestEqual(TEXT("Only one rat is left"), Mode->GetAlivePlayerCount(), 1);
	TestEqual(TEXT("Last-survivor point added to total"), Mode->GetPlayerScore(0), 2);
	if (!Session.AdvanceToPhase(*this, Mode, ERatRaceMatchPhase::MatchResults))
	{
		return false;
	}
	ARatRacePlayerController* First = Session.GetPlayer(0);
	const FLinearColor Color = Mode->GetPlayerColor(0);
	TestTrue(TEXT("Direct-mode rematch starts"), Mode->StartNextMatch());
	TestEqual(TEXT("Rematch resets score"), Mode->GetPlayerScore(0), 0);
	TestEqual(TEXT("Rematch keeps player controller"), Session.GetPlayer(0), First);
	TestEqual(TEXT("Rematch keeps player color"), Mode->GetPlayerColor(0), Color);
	return Session.AdvanceToPhase(*this, Mode, ERatRaceMatchPhase::Playing)
		&& TestTrue(TEXT("Rematch opens a fresh cue with all platforms intact"), Mode->GetAlivePlayerCount() == 4
			&& FindActiveCue(Mode->BuildMatchHudState(), 0) >= 0);
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FRatRaceRotationCrossGameIsolationTest,
	"RatRace.Rotation.CrossGameIsolation",
	RotationTestFlags)

bool FRatRaceRotationCrossGameIsolationTest::RunTest(const FString& Parameters)
{
	TSet<FString> Directions;
	const TArray<FName> Pool = { RatRaceMiniGames::CatPawsId(), RatRaceMiniGames::PlagueRatId(), RatRaceMiniGames::TugOfWarId() };
	for (int32 Seed = 1; Seed <= 60 && Directions.Num() < 6; ++Seed)
	{
		FRatRaceShuffleBag Bag;
		Bag.Seed(Seed);
		const FName A = Bag.Next(Pool);
		const FName B = Bag.Next(Pool);
		const FString Direction = A.ToString() + TEXT(" -> ") + B.ToString();
		if (Directions.Contains(Direction))
		{
			continue;
		}
		Directions.Add(Direction);
		FRatRaceRotationTestSession Session;
		if (!Session.StartMenuWorld(*this) || !Session.JoinAndReadyPlayers(*this, 3))
		{
			return false;
		}
		FString PendingMap;
		UCoopGameInstance* Game = Session.GameInstance;
		Game->MapTravelHandler = [&PendingMap](UObject*, const FString& Path) { PendingMap = Path; return true; };
		if (!TestTrue(*Direction, Game->StartRandomMatch(Session.CurrentWorld, Seed)))
		{
			return false;
		}
		TArray<int32> PriorScores = { 0, 0, 0 };
		for (int32 Round = 1; Round <= 3; ++Round)
		{
			const FRatRaceMiniGameDef* Entry = RatRaceMiniGames::FindByMapPath(RatRaceMiniGames::GetCatalog(), PendingMap);
			if (!TestNotNull(TEXT("Rotation resolves a catalog map"), Entry) || !Session.TransitionToWorldPreservingViewport(*this, ResolveModeClassForMapPath(PendingMap)))
			{
				return false;
			}
			PendingMap.Reset();
			ARatRaceGameMode* Mode = Session.CurrentWorld->GetAuthGameMode<ARatRaceGameMode>();
			if (!TestNotNull(TEXT("Rotation spawns a RatRace mode"), Mode) || !Session.AdvanceToPhase(*this, Mode, ERatRaceMatchPhase::Playing))
			{
				return false;
			}
			const FName GameId = Entry->Id;
			const FRatRaceMatchHudState Hud = Mode->BuildMatchHudState();
			TestEqual(TEXT("The expected independent mode owns the round"), Mode->GetMiniGameId(), GameId);
			if (Round <= 2)
			{
				TestEqual(TEXT("Seed selects the expected directed transition"), GameId, Round == 1 ? A : B);
			}
			TestEqual(TEXT("Travel preserves the full roster"), Mode->GetAlivePlayerCount(), 3);
			TestEqual(TEXT("Cat paws exist exclusively in Cat Paws"), Mode->GetActiveCatPawsHazard() != nullptr, GameId == RatRaceMiniGames::CatPawsId());
			for (int32 Index = 0; Index < 3; ++Index)
			{
				TestEqual(TEXT("Travel preserves individual scores"), Mode->GetPlayerScore(Index), PriorScores[Index]);
				TestEqual(TEXT("Travel preserves individual colors"), Hud.Players[Index].Color, UCoopGameInstance::GetDefaultPlayerColor(Index));
				TestEqual(TEXT("QTE bindings exist exclusively in Tug"), Session.GetPlayer(Index)->HasTugMappings(), GameId == RatRaceMiniGames::TugOfWarId());
				TestEqual(TEXT("QTE prompts exist exclusively in Tug"), !Hud.Players[Index].QtePrompt.IsEmpty(), GameId == RatRaceMiniGames::TugOfWarId());
				TestFalse(TEXT("Plague effect does not cross modes"), Hud.Players[Index].bIsPlague && GameId != RatRaceMiniGames::PlagueRatId());
				const ARatRaceCharacter* Rat = Cast<ARatRaceCharacter>(Session.GetPlayer(Index)->GetPawn());
				if (!TestNotNull(TEXT("Local player owns the visible rat after travel"), Rat))
				{
					return false;
				}
				const FName ExpectedMesh = Hud.Players[Index].bIsPlague ? TEXT("SK_Rat_Plague") : TEXT("SK_Rat");
				TestEqual(TEXT("New arena uses the mesh for its actual infection state"),
					GetFNameSafe(Rat->GetMesh()->GetSkeletalMeshAsset()), ExpectedMesh);
				const USkeletalMeshComponent* Scarf = Cast<USkeletalMeshComponent>(Rat->GetMesh()->GetChildComponent(0));
				UMaterialInstanceDynamic* Cloth = Scarf
					? Cast<UMaterialInstanceDynamic>(Scarf->GetMaterialByName(TEXT("Scarf | Cloth"))) : nullptr;
				if (TestNotNull(TEXT("Scarf after travel"), Cloth))
				{
					TestEqual(TEXT("Scarf after travel matches the player's HUD slot"),
						Cloth->K2_GetVectorParameterValue(TEXT("Color")), Hud.Players[Index].Color);
				}
			}
			Mode->FinishCurrentRound();
			PriorScores = Game->GetRandomMatchState().Scores;
			if (Round < 3)
			{
				for (int32 Frame = 0; Frame < 40 && PendingMap.IsEmpty(); ++Frame)
				{
					Session.TickWorld(0.1f);
				}
			}
			else if (!Session.AdvanceToPhase(*this, Mode, ERatRaceMatchPhase::MatchResults))
			{
				return false;
			}
		}
		TestTrue(TEXT("Random Match completes after three arenas"), Game->GetRandomMatchState().bFinished);
	}
	return TestEqual(TEXT("All six directed arena transitions exercised"), Directions.Num(), 6);
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FRatRaceTugMenuCardDirectLaunchTest,
	"RatRace.TugOfWar.MenuCardIntegrationAndDirectLaunch",
	RotationTestFlags)

bool FRatRaceTugMenuCardDirectLaunchTest::RunTest(const FString& Parameters)
{
	FRatRaceRotationTestSession Session;
	if (!Session.StartMenuWorld(*this))
	{
		return false;
	}

	UWidgetBlueprintGeneratedClass* MenuClass = LoadObject<UWidgetBlueprintGeneratedClass>(
		nullptr, TEXT("/Game/UI/Blueprints/WBP_MainMenu.WBP_MainMenu_C"));
	APlayerController* MenuPC = Session.CurrentWorld->GetFirstPlayerController();
	UUserWidget* MenuWidget = (MenuPC && MenuClass) ? CreateWidget<UUserWidget>(MenuPC, MenuClass) : nullptr;
	TStrongObjectPtr<UUserWidget> MenuGuard(MenuWidget);
	URatRaceLobbySubsystem* Lobby = Session.CurrentWorld->GetSubsystem<URatRaceLobbySubsystem>();
	if (!TestNotNull(TEXT("MenuClass loaded"), MenuClass) ||
		!TestNotNull(TEXT("MenuWidget created"), MenuWidget) ||
		!TestNotNull(TEXT("Lobby subsystem active"), Lobby))
	{
		return false;
	}

	// Add to viewport so WBP_MiniGameCard PreConstruct/Construct (RefreshLevelTitle) actually execute.
	MenuWidget->AddToViewport();
	Session.TickWorld(0.016f);

	if (!TestTrue(TEXT("Lobby attaches to live WBP_MainMenu"), Lobby->AttachToMainMenu(MenuWidget)))
	{
		return false;
	}

	if (UWidgetSwitcher* Switcher = Cast<UWidgetSwitcher>(MenuWidget->WidgetTree->FindWidget(TEXT("PageSwitcher"))))
	{
		Switcher->SetActiveWidgetIndex(1);
	}
	Session.TickWorld(0.016f);

	// Exactly 3 playable cards are enabled; cards 4-5 stay disabled placeholders.
	TestEqual(TEXT("All 5 menu cards discovered"), Lobby->GetDiscoveredMiniGameCardCount(), 5);
	int32 EnabledCardCount = 0;
	for (int32 CardIdx = 0; CardIdx < 5; ++CardIdx)
	{
		UButton* CardButton = Lobby->GetMiniGameCardButton(CardIdx);
		if (!TestNotNull(FString::Printf(TEXT("Card %d has CardButton"), CardIdx + 1), CardButton))
		{
			return false;
		}
		const bool bExpectedEnabled = (CardIdx < 3);
		TestEqual(FString::Printf(TEXT("Card %d button enabled state"), CardIdx + 1), CardButton->GetIsEnabled(), bExpectedEnabled);
		if (CardButton->GetIsEnabled())
		{
			++EnabledCardCount;
		}
	}
	TestEqual(TEXT("Exactly 3 mini-game cards are enabled"), EnabledCardCount, 3);

	// Verify Card 3 title text is Tug of War (not "В разработке").
	UTextBlock* Card3Title = Lobby->GetMiniGameCardTitleTextBlock(2);
	if (TestNotNull(TEXT("Card 3 has CardTitle text block"), Card3Title))
	{
		TestEqual(TEXT("Card 3 displays Tug of War title"), Card3Title->GetText().ToString(), FString(TEXT("Tug of War")));
	}

	// Switching from Random Match to Tug of War via Card 3's actual button click clears Random Match.
	TestTrue(TEXT("Enable Random Match first"), Lobby->SelectRandomMatchMode());
	TestTrue(TEXT("Random Match is selected"), Lobby->IsRandomMatchModeSelected());

	UButton* TugCardButton = Lobby->GetMiniGameCardButton(2);
	TugCardButton->OnClicked.Broadcast();
	TestFalse(TEXT("Clicking Tug of War card disables Random Match"), Lobby->IsRandomMatchModeSelected());
	TestEqual(TEXT("Tug of War card is selected"), Lobby->GetSelectedMiniGameCardIndex(), 2);
	TestEqual(TEXT("Selected map is L_TugOfWar"),
		Session.GameInstance->GetSelectedLevelMapPath(), FString(TEXT("/Game/coop/maps/L_TugOfWar")));
	TestEqual(TEXT("Selected title is Tug of War"),
		Session.GameInstance->GetSelectedMiniGameTitle().ToString(), FString(TEXT("Tug of War")));
	TestTrue(TEXT("Lobby header shows Tug of War"),
		Lobby->GetSelectedMiniGameTextBlock() && Lobby->GetSelectedMiniGameTextBlock()->GetText().ToString().Contains(TEXT("Tug of War")));
	const FRatRaceMiniGameDef* TugDef = RatRaceMiniGames::FindById(RatRaceMiniGames::GetCatalog(), RatRaceMiniGames::TugOfWarId());
	TestTrue(TEXT("Lobby rules match Tug of War rules"),
		TugDef && Lobby->GetSelectedMiniGameRulesTextBlock() &&
		Lobby->GetSelectedMiniGameRulesTextBlock()->GetText().EqualTo(TugDef->LobbyRules));

	// Old cards 1 and 2 still work via their actual button clicks, then return to Tug of War.
	Lobby->GetMiniGameCardButton(0)->OnClicked.Broadcast();
	TestEqual(TEXT("Card 1 click selects L_RatRace"),
		Session.GameInstance->GetSelectedLevelMapPath(), FString(TEXT("/Game/coop/maps/L_RatRace")));
	Lobby->GetMiniGameCardButton(1)->OnClicked.Broadcast();
	TestEqual(TEXT("Card 2 click selects L_PlagueRat"),
		Session.GameInstance->GetSelectedLevelMapPath(), FString(TEXT("/Game/coop/maps/L_PlagueRat")));
	TugCardButton->OnClicked.Broadcast();
	TestEqual(TEXT("Card 3 click re-selects L_TugOfWar"),
		Session.GameInstance->GetSelectedLevelMapPath(), FString(TEXT("/Game/coop/maps/L_TugOfWar")));

	// Unfinished cards 4-5 remain unavailable.
	TestFalse(TEXT("Card 4 cannot be selected"), Lobby->SelectMiniGameCard(3));
	TestFalse(TEXT("Card 5 cannot be selected"), Lobby->SelectMiniGameCard(4));
	TestEqual(TEXT("Tug of War stays selected after unavailable card attempt"),
		Session.GameInstance->GetSelectedLevelMapPath(), FString(TEXT("/Game/coop/maps/L_TugOfWar")));

	// Random Match pool still includes all 3 mini-games for 2-4 players.
	for (int32 Count = 2; Count <= 4; ++Count)
	{
		const TArray<FName> Pool = Session.GameInstance->GetRandomMatchPool(Count);
		TestEqual(FString::Printf(TEXT("Random Match pool has 3 games for %d players"), Count), Pool.Num(), 3);
		TestTrue(TEXT("Pool contains CatPaws"), Pool.Contains(RatRaceMiniGames::CatPawsId()));
		TestTrue(TEXT("Pool contains PlagueRat"), Pool.Contains(RatRaceMiniGames::PlagueRatId()));
		TestTrue(TEXT("Pool contains TugOfWar"), Pool.Contains(RatRaceMiniGames::TugOfWarId()));
	}

	// Launch requires 2-4 ready players.
	TestFalse(TEXT("Cannot launch Tug of War with 1 unready player"), Session.GameInstance->CanLaunchSelectedMiniGame());
	Lobby->HandleTogglePlayerReady(0);
	TestFalse(TEXT("Cannot launch Tug of War with 1 ready player"), Session.GameInstance->CanLaunchSelectedMiniGame());
	TestFalse(TEXT("Start Match button disabled with 1 player"), Lobby->GetStartMatchButton()->GetIsEnabled());
	TestFalse(TEXT("HandleStartMatch blocked with 1 player"), Lobby->HandleStartMatch());

	Lobby->HandleJoinNextPlayer();
	TestFalse(TEXT("Cannot launch Tug of War while P2 not ready"), Session.GameInstance->CanLaunchSelectedMiniGame());
	Lobby->HandleTogglePlayerReady(1);
	TestTrue(TEXT("Can launch Tug of War when 2/2 players ready"), Session.GameInstance->CanLaunchSelectedMiniGame());
	TestTrue(TEXT("Start Match button enabled when 2/2 players ready"), Lobby->GetStartMatchButton()->GetIsEnabled());

	// Direct launch travels to L_TugOfWar without enabling Random Match rotation.
	TestTrue(TEXT("Direct launch of Tug of War succeeds"), Lobby->HandleStartMatch());
	TestFalse(TEXT("Direct launch does not activate Random Match rotation"), Session.GameInstance->IsRandomMatchActive());
	TestTrue(TEXT("Direct launch confirms lobby roster"), Session.GameInstance->HasConfirmedLobbyRoster());
	TestEqual(TEXT("Confirmed player count is 2"), Session.GameInstance->GetConfirmedPlayerCount(), 2);
	TestEqual(TEXT("Direct launch requests travel to L_TugOfWar"),
		Session.GameInstance->GetWorldContext()->TravelURL, FString(TEXT("/Game/coop/maps/L_TugOfWar")));

	Lobby->DetachFromMainMenu();
	MenuWidget->RemoveFromParent();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FRatRacePerformanceProfileAndCleanupTest,
	"RatRace.Performance.Radeon780MProfileAndCleanup",
	RotationTestFlags)

bool FRatRacePerformanceProfileAndCleanupTest::RunTest(const FString& Parameters)
{
	// 1. Verify Radeon 780M graphics profile settings in Config/DefaultEngine.ini.
	const FString EngineIniPath = FPaths::Combine(FPaths::ProjectDir(), TEXT("Config/DefaultEngine.ini"));
	FString EngineIniContent;
	if (!TestTrue(TEXT("Config/DefaultEngine.ini loads"), FFileHelper::LoadFileToString(EngineIniContent, *EngineIniPath)))
	{
		return false;
	}
	TestTrue(TEXT("Ray tracing disabled for iGPU budget"), EngineIniContent.Contains(TEXT("r.RayTracing=False")));
	TestTrue(TEXT("Lumen GI disabled for stylized matte arenas"), EngineIniContent.Contains(TEXT("r.DynamicGlobalIlluminationMethod=0")));
	TestTrue(TEXT("Lumen reflections disabled"), EngineIniContent.Contains(TEXT("r.ReflectionMethod=0")));
	TestTrue(TEXT("Virtual shadow maps disabled in favor of CSM"), EngineIniContent.Contains(TEXT("r.Shadow.Virtual.Enable=0")));
	TestTrue(TEXT("FXAA configured instead of heavy TSR"), EngineIniContent.Contains(TEXT("r.AntiAliasingMethod=1")));
	TestTrue(TEXT("Motion blur disabled for fixed top-down camera"), EngineIniContent.Contains(TEXT("r.DefaultFeature.MotionBlur=False")));

	// 2. Verify arena lighting optimizations and single-HUD mounting on 4-player arena.
	FRatRaceRotationTestSession Session;
	if (!Session.StartMenuWorld(*this) || !Session.JoinAndReadyPlayers(*this, 4))
	{
		return false;
	}
	TestTrue(TEXT("Confirm 4-player roster"), Session.GameInstance->ConfirmLobbyRoster());
	if (!Session.TransitionToWorldPreservingViewport(*this, ARatRaceGameMode::StaticClass()))
	{
		return false;
	}

	int32 DirectionalLightCount = 0;
	for (TActorIterator<ADirectionalLight> It(Session.CurrentWorld); It; ++It)
	{
		++DirectionalLightCount;
		const UDirectionalLightComponent* Comp = Cast<UDirectionalLightComponent>(It->GetLightComponent());
		if (TestNotNull(TEXT("DirectionalLight component valid"), Comp))
		{
			TestEqual(TEXT("DirectionalLight uses 2 shadow cascades"), Comp->DynamicShadowCascades, 2);
		}
	}
	TestEqual(TEXT("One DirectionalLight spawned"), DirectionalLightCount, 1);

	int32 SkyLightCount = 0;
	for (TActorIterator<ASkyLight> It(Session.CurrentWorld); It; ++It)
	{
		++SkyLightCount;
		const USkyLightComponent* Comp = It->GetLightComponent();
		if (TestNotNull(TEXT("SkyLight component valid"), Comp))
		{
			TestFalse(TEXT("SkyLight disables per-frame real-time capture"), Comp->bRealTimeCapture);
		}
	}
	TestEqual(TEXT("One SkyLight spawned"), SkyLightCount, 1);

	int32 MountedHudCount = 0;
	for (int32 Index = 0; Index < 4; ++Index)
	{
		ARatRacePlayerController* PC = Session.GetPlayer(Index);
		ARatRaceHUD* Hud = PC ? Cast<ARatRaceHUD>(PC->GetHUD()) : nullptr;
		if (TestNotNull(TEXT("Player HUD valid"), Hud))
		{
			if (Hud->IsHudWidgetMounted())
			{
				++MountedHudCount;
			}
		}
	}
	TestEqual(TEXT("Exactly one Slate HUD mounted across 4 local players"), MountedHudCount, 1);

	// 3. Repeated menu -> arena -> menu reset leaves clean state with 1 local player and no leaked rotation.
	Session.GameInstance->ResetLobbyForMainMenu();
	TestEqual(TEXT("Menu reset leaves 1 local player"), Session.GameInstance->GetJoinedPlayerCount(), 1);
	TestFalse(TEXT("Menu reset leaves Random Match inactive"), Session.GameInstance->IsRandomMatchActive());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FRatRaceTugOutwardOrientationAndRestoreTest,
	"RatRace.TugOfWar.OutwardOrientationAndRestore",
	RotationTestFlags)

bool FRatRaceTugOutwardOrientationAndRestoreTest::RunTest(const FString& Parameters)
{
	// 1. Check all roster sizes (2, 3, 4) and every position: rats must face AWAY from the center hole.
	for (const int32 Count : { 2, 3, 4 })
	{
		FRatRaceRotationTestSession Session;
		ARatRaceTugMode* Mode = Session.StartTugArena(*this, Count);
		if (!TestNotNull(TEXT("Tug mode starts"), Mode) || !Session.AdvanceToPhase(*this, Mode, ERatRaceMatchPhase::Playing))
		{
			return false;
		}

		for (int32 Index = 0; Index < Count; ++Index)
		{
			ARatRacePlayerController* PC = Session.GetPlayer(Index);
			ARatRaceCharacter* Rat = PC ? Cast<ARatRaceCharacter>(PC->GetPawn()) : nullptr;
			if (!TestNotNull(TEXT("Tug rat valid"), Rat))
			{
				return false;
			}

			const FVector Outward = ARatRaceTugArena::PlayerDirection(Index, Count).GetSafeNormal2D();
			const FVector Forward = Rat->GetActorForwardVector().GetSafeNormal2D();
			TestTrue(
				FString::Printf(TEXT("%dP slot %d faces outward from center hole"), Count, Index),
				FVector::DotProduct(Forward, Outward) > 0.999f);
			TestFalse(
				FString::Printf(TEXT("%dP slot %d suspends bOrientRotationToMovement during round"), Count, Index),
				Rat->GetCharacterMovement()->bOrientRotationToMovement);
		}

		// 2. Verify forward pull on QTE success AND backward pull on wrong key & miss preserve outward orientation.
		ARatRaceCharacter* Rat0 = Cast<ARatRaceCharacter>(Session.GetPlayer(0)->GetPawn());
		ARatRaceCharacter* Rat1 = Cast<ARatRaceCharacter>(Session.GetPlayer(1)->GetPawn());
		const FVector Outward0 = ARatRaceTugArena::PlayerDirection(0, Count).GetSafeNormal2D();
		const FVector Outward1 = ARatRaceTugArena::PlayerDirection(1, Count).GetSafeNormal2D();
		const float StartDist0 = Rat0->GetActorLocation().Size2D();
		const float StartDist1 = Rat1->GetActorLocation().Size2D();

		const FRatRaceMatchHudState Hud = Mode->BuildMatchHudState();
		const int32 Cue0 = FindActiveCue(Hud, 0);
		const int32 Cue1 = FindActiveCue(Hud, 1);
		if (!TestTrue(TEXT("Valid active cues for P0 and P1"), Cue0 >= 0 && Cue1 >= 0))
		{
			return false;
		}

		// P0 succeeds (moves outward), P1 submits wrong key (pulled backward toward hole).
		TestTrue(TEXT("P0 submits correct cue"), Mode->SubmitCue(Session.GetPlayer(0), INDEX_NONE, Cue0));
		TestTrue(TEXT("P1 submits wrong cue"), Mode->SubmitCue(Session.GetPlayer(1), INDEX_NONE, (Cue1 + 1) % ARatRaceTugMode::CueCount));

		bool bSawTug = false;
		bool bSawBalance = false;
		for (int32 Frame = 0; Frame < 12; ++Frame)
		{
			Session.TickWorld(0.05f);
			UAnimSingleNodeInstance* Anim0 = Rat0->GetMesh()->GetSingleNodeInstance();
			UAnimSingleNodeInstance* Anim1 = Rat1->GetMesh()->GetSingleNodeInstance();
			bSawTug |= Anim0 && GetFNameSafe(Anim0->GetCurrentAsset()) == TEXT("A_Rat_Tug");
			bSawBalance |= Anim1 && GetFNameSafe(Anim1->GetCurrentAsset()) == TEXT("A_Rat_Balance");
			TestTrue(TEXT("P0 maintains outward facing while moving forward"),
				FVector::DotProduct(Rat0->GetActorForwardVector().GetSafeNormal2D(), Outward0) > 0.999f);
			TestTrue(TEXT("P1 maintains outward facing while pulled backward toward hole"),
				FVector::DotProduct(Rat1->GetActorForwardVector().GetSafeNormal2D(), Outward1) > 0.999f);
		}
		TestTrue(TEXT("Outward movement uses Tug"), bSawTug);
		TestTrue(TEXT("Backward pull uses Balance"), bSawBalance);

		TestTrue(TEXT("P0 moved outward after successful QTE"), Rat0->GetActorLocation().Size2D() > StartDist0 + 10.f);
		TestTrue(TEXT("P1 was pulled inward toward center after wrong QTE"), Rat1->GetActorLocation().Size2D() < StartDist1 - 10.f);

		// Wait for next cue window and let P1 miss it (another backward pull) -> still faces outward.
		const float DistBeforeMiss = Rat1->GetActorLocation().Size2D();
		for (int32 Frame = 0; Frame < 35; ++Frame)
		{
			Session.TickWorld(0.1f);
		}
		TestTrue(TEXT("P1 pulled further inward after missed QTE"), Rat1->GetActorLocation().Size2D() < DistBeforeMiss - 5.f);
		TestTrue(TEXT("P1 still faces outward after missed QTE pull"),
			FVector::DotProduct(Rat1->GetActorForwardVector().GetSafeNormal2D(), Outward1) > 0.999f);

		// 3. Round end restores normal bOrientRotationToMovement on all rats.
		Mode->FinishCurrentRound();
		for (int32 Index = 0; Index < Count; ++Index)
		{
			ARatRaceCharacter* Rat = Cast<ARatRaceCharacter>(Session.GetPlayer(Index)->GetPawn());
			TestTrue(
				FString::Printf(TEXT("%dP slot %d restores bOrientRotationToMovement after round end"), Count, Index),
				Rat && Rat->GetCharacterMovement()->bOrientRotationToMovement);
		}
	}

	return true;
}

#endif
