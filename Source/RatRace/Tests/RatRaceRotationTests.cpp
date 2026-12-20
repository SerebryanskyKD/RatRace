#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "../CoopGameInstance.h"
#include "../RatRaceGameMode.h"
#include "../RatRaceLobbySubsystem.h"
#include "../RatRacePlagueMode.h"
#include "../RatRacePlayerController.h"
#include "../RatRaceRotation.h"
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

		// Finish round cleanly via timer (ticking 0.5s steps covers both 45s Plague Rat and 60s Cat Paws).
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

	// Verify both mini-games appeared and no two consecutive rounds repeated.
	TestEqual(TEXT("Played 3 rounds"), PlayedIds.Num(), 3);
	TestNotEqual(TEXT("Round 2 differs from round 1"), PlayedIds[1], PlayedIds[0]);
	TestNotEqual(TEXT("Round 3 differs from round 2"), PlayedIds[2], PlayedIds[1]);
	TestTrue(TEXT("Cat Paws appeared in rotation"), PlayedIds.Contains(RatRaceMiniGames::CatPawsId()));
	TestTrue(TEXT("Plague Rat appeared in rotation"), PlayedIds.Contains(RatRaceMiniGames::PlagueRatId()));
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
	return true;
}

#endif
