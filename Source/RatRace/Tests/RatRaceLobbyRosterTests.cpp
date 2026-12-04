#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "../CoopGameInstance.h"
#include "../RatRaceCharacter.h"
#include "../RatRaceGameMode.h"
#include "../RatRacePlayerController.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/WorldSettings.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/AutomationTest.h"
#include "CoreGlobals.h"

namespace
{
	constexpr EAutomationTestFlags LobbyTestFlags =
		EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter;

	struct FCoopLobbyTestSession
	{
		~FCoopLobbyTestSession()
		{
			Cleanup();
		}

		bool StartWorld(FAutomationTestBase& Test, TSubclassOf<AGameModeBase> GameModeClass, bool bBeginPlay = true)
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
			if (!Test.TestNotNull(TEXT("WorldContext initialized for CoopGameInstance"), Context))
			{
				Cleanup();
				return false;
			}

			CurrentWorld = Context->World();
			if (!Test.TestNotNull(TEXT("Standalone test world created"), CurrentWorld))
			{
				Cleanup();
				return false;
			}

			Context->GameViewport = NewObject<UGameViewportClient>(GEngine);
			Context->GameViewport->Init(*Context, GameInstance, false);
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
			if (!Test.TestNotNull(TEXT("GameInstance valid before arena transition"), GameInstance) ||
				!Test.TestNotNull(TEXT("Current world valid before arena transition"), CurrentWorld))
			{
				return false;
			}

			FWorldContext* Context = GameInstance->GetWorldContext();
			if (!Test.TestNotNull(TEXT("WorldContext valid before arena transition"), Context))
			{
				return false;
			}

			if (Context->GameViewport)
			{
				Context->GameViewport->DetachViewportClient();
				Context->GameViewport = nullptr;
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

		void TickWorld(float DeltaSeconds = 0.016f)
		{
			if (!CurrentWorld)
			{
				return;
			}

			UWorld* PreviousGWorld = GWorld;
			GWorld = CurrentWorld;
			// FTimerManager skips ticks within the same engine frame, so advance the frame counter manually.
			++GFrameCounter;
			CurrentWorld->Tick(LEVELTICK_All, DeltaSeconds);
			GWorld = PreviousGWorld;
		}

		bool AdvanceToPhase(FAutomationTestBase& Test, ARatRaceGameMode* Mode, ERatRaceMatchPhase Phase)
		{
			for (int32 Frame = 0; Frame < 100 && Mode && Mode->GetMatchPhase() != Phase; ++Frame)
			{
				TickWorld(0.1f);
			}
			return Test.TestEqual(TEXT("Expected match phase reached"), Mode ? Mode->GetMatchPhase() : ERatRaceMatchPhase::MatchResults, Phase);
		}

		void Cleanup()
		{
			if (!GameInstance)
			{
				return;
			}

			FWorldContext* Context = GameInstance->GetWorldContext();
			UWorld* WorldToDestroy = CurrentWorld ? CurrentWorld : (Context ? Context->World() : nullptr);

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

			if (WorldToDestroy)
			{
				UWorld* PreviousGWorld = GWorld;
				GWorld = WorldToDestroy;
				EndPlayActors(WorldToDestroy, EEndPlayReason::Destroyed);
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

	private:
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
	FRatRaceTaskMenuJoinAndControllerRegistrationTest,
	"RatRace.Task.Tc06358956060568d.MenuJoinAndControllerRegistration",
	LobbyTestFlags)

bool FRatRaceTaskMenuJoinAndControllerRegistrationTest::RunTest(const FString& Parameters)
{
	FCoopLobbyTestSession Session;
	if (!Session.StartWorld(*this, AGameModeBase::StaticClass()))
	{
		return false;
	}

	UCoopGameInstance* GameInstance = Session.GameInstance;
	UWorld* MenuWorld = Session.CurrentWorld;

	TestEqual(TEXT("Null controller returns INDEX_NONE"), GameInstance->GetLocalPlayerIndex(nullptr), INDEX_NONE);
	TestEqual(TEXT("No players joined initially"), GameInstance->GetJoinedPlayerCount(), 0);

	TSet<APlayerController*> UniqueControllers;
	TSet<ULocalPlayer*> UniqueLocalPlayers;

	for (int32 ExpectedIndex = 0; ExpectedIndex < 4; ++ExpectedIndex)
	{
		if (!TestTrue(TEXT("TryJoinNextPlayer succeeds up to 4 players"), GameInstance->TryJoinNextPlayer()))
		{
			return false;
		}

		TestEqual(TEXT("Joined player count increments"), GameInstance->GetJoinedPlayerCount(), ExpectedIndex + 1);

		const TArray<ULocalPlayer*>& LocalPlayers = GameInstance->GetLocalPlayers();
		if (!TestTrue(TEXT("LocalPlayers array contains joined player"), LocalPlayers.IsValidIndex(ExpectedIndex)))
		{
			return false;
		}

		ULocalPlayer* LocalPlayer = LocalPlayers[ExpectedIndex];
		if (!TestNotNull(TEXT("Joined local player is valid"), LocalPlayer))
		{
			return false;
		}

		APlayerController* Controller = LocalPlayer->GetPlayerController(MenuWorld);
		if (!TestNotNull(TEXT("Joined local player has a controller"), Controller))
		{
			return false;
		}

		UniqueLocalPlayers.Add(LocalPlayer);
		UniqueControllers.Add(Controller);

		TestEqual(TEXT("Each local player is unique"), UniqueLocalPlayers.Num(), ExpectedIndex + 1);
		TestEqual(TEXT("Each player controller is unique"), UniqueControllers.Num(), ExpectedIndex + 1);
		TestEqual(TEXT("GameInstance returns expected local player index"),
			GameInstance->GetLocalPlayerIndex(Controller), ExpectedIndex);
		TestEqual(TEXT("ULocalPlayer reports expected local player index"),
			LocalPlayer->GetLocalPlayerIndex(), ExpectedIndex);
		TestEqual(TEXT("Controller resolves via GetPlayerControllerFromID"),
			UGameplayStatics::GetPlayerControllerFromID(MenuWorld, LocalPlayer->GetControllerId()), Controller);
	}

	TestFalse(TEXT("Joining a 5th player is rejected"), GameInstance->TryJoinNextPlayer());
	TestEqual(TEXT("Player count remains 4 after rejected 5th join"), GameInstance->GetJoinedPlayerCount(), 4);
	TestEqual(TEXT("Null controller still returns INDEX_NONE"), GameInstance->GetLocalPlayerIndex(nullptr), INDEX_NONE);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FRatRaceTaskLobbyReadinessRulesTest,
	"RatRace.Task.Tc06358956060568d.LobbyReadinessRules",
	LobbyTestFlags)

bool FRatRaceTaskLobbyReadinessRulesTest::RunTest(const FString& Parameters)
{
	FCoopLobbyTestSession Session;
	if (!Session.StartWorld(*this, AGameModeBase::StaticClass()))
	{
		return false;
	}

	UCoopGameInstance* GameInstance = Session.GameInstance;

	// Invalid indices with 0 players.
	TestFalse(TEXT("Cannot start match with 0 players"), GameInstance->CanStartMatch());
	TestFalse(TEXT("Negative index rejected on SetPlayerReady"), GameInstance->SetPlayerReady(-1, true));
	TestFalse(TEXT("Unjoined index 0 rejected on SetPlayerReady"), GameInstance->SetPlayerReady(0, true));
	TestFalse(TEXT("Index >= MaxPlayers rejected on SetPlayerReady"), GameInstance->SetPlayerReady(GameInstance->MaxPlayers, true));
	TestFalse(TEXT("Negative index reports not ready"), GameInstance->IsPlayerReady(-1));
	TestFalse(TEXT("Unjoined index 0 reports not ready"), GameInstance->IsPlayerReady(0));
	TestFalse(TEXT("Index >= MaxPlayers reports not ready"), GameInstance->IsPlayerReady(GameInstance->MaxPlayers));

	// 1 player: cannot start even when ready.
	if (!TestTrue(TEXT("Join player 1"), GameInstance->TryJoinNextPlayer()))
	{
		return false;
	}
	TestFalse(TEXT("Player 1 starts not ready"), GameInstance->IsPlayerReady(0));
	TestTrue(TEXT("Player 1 can be marked ready"), GameInstance->SetPlayerReady(0, true));
	TestTrue(TEXT("Player 1 reports ready"), GameInstance->IsPlayerReady(0));
	TestFalse(TEXT("Cannot start match with only 1 ready player"), GameInstance->CanStartMatch());
	TestFalse(TEXT("Unjoined slot 1 rejected"), GameInstance->SetPlayerReady(1, true));
	TestFalse(TEXT("Unjoined slot 1 reports not ready"), GameInstance->IsPlayerReady(1));

	// 2, 3, and 4 players: new join resets overall readiness, all ready -> true, unready -> false.
	for (int32 TargetCount = 2; TargetCount <= 4; ++TargetCount)
	{
		if (!TestTrue(FString::Printf(TEXT("Join player %d"), TargetCount), GameInstance->TryJoinNextPlayer()))
		{
			return false;
		}

		const int32 NewSlotIndex = TargetCount - 1;
		TestFalse(TEXT("Newly joined slot is not ready"), GameInstance->IsPlayerReady(NewSlotIndex));
		TestFalse(TEXT("Joining a new player resets overall readiness"), GameInstance->CanStartMatch());

		if (TargetCount < GameInstance->MaxPlayers)
		{
			TestFalse(TEXT("Unjoined slot beyond roster is rejected"), GameInstance->SetPlayerReady(TargetCount, true));
			TestFalse(TEXT("Unjoined slot beyond roster reports not ready"), GameInstance->IsPlayerReady(TargetCount));
		}

		TestTrue(TEXT("Newly joined player can mark ready"), GameInstance->SetPlayerReady(NewSlotIndex, true));
		TestTrue(TEXT("Newly joined player reports ready"), GameInstance->IsPlayerReady(NewSlotIndex));
		TestTrue(TEXT("CanStartMatch is true when all joined players are ready"), GameInstance->CanStartMatch());

		TestTrue(TEXT("Existing player can unready"), GameInstance->SetPlayerReady(0, false));
		TestFalse(TEXT("Unready player reports not ready"), GameInstance->IsPlayerReady(0));
		TestFalse(TEXT("CanStartMatch becomes false after unready"), GameInstance->CanStartMatch());

		TestTrue(TEXT("Existing player can ready up again"), GameInstance->SetPlayerReady(0, true));
		TestTrue(TEXT("CanStartMatch returns true when everyone is ready again"), GameInstance->CanStartMatch());
	}

	// Out-of-bounds indices at full roster.
	TestFalse(TEXT("Negative index rejected at full roster"), GameInstance->SetPlayerReady(-2, true));
	TestFalse(TEXT("MaxPlayers index rejected at full roster"), GameInstance->SetPlayerReady(GameInstance->MaxPlayers, true));
	TestFalse(TEXT("Beyond MaxPlayers index rejected at full roster"), GameInstance->SetPlayerReady(GameInstance->MaxPlayers + 3, true));
	TestFalse(TEXT("MaxPlayers index reports not ready"), GameInstance->IsPlayerReady(GameInstance->MaxPlayers));
	TestTrue(TEXT("Full ready roster remains startable after invalid calls"), GameInstance->CanStartMatch());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FRatRaceTaskArenaLoadPreservesRosterTest,
	"RatRace.Task.Tc06358956060568d.ArenaLoadPreservesRoster",
	LobbyTestFlags)

bool FRatRaceTaskArenaLoadPreservesRosterTest::RunTest(const FString& Parameters)
{
	// Verify lobby rosters of 2, 3, and 4 ready players preserve exact count on arena load.
	for (int32 RosterSize = 2; RosterSize <= 4; ++RosterSize)
	{
		FCoopLobbyTestSession Session;
		if (!Session.StartWorld(*this, AGameModeBase::StaticClass()))
		{
			return false;
		}

		UCoopGameInstance* GameInstance = Session.GameInstance;
		for (int32 Index = 0; Index < RosterSize; ++Index)
		{
			if (!TestTrue(TEXT("Join lobby player"), GameInstance->TryJoinNextPlayer()) ||
				!TestTrue(TEXT("Mark lobby player ready"), GameInstance->SetPlayerReady(Index, true)))
			{
				return false;
			}
		}

		if (!TestTrue(TEXT("Lobby roster is ready to start"), GameInstance->CanStartMatch()) ||
			!TestTrue(TEXT("Lobby roster confirmed before arena load"), GameInstance->ConfirmLobbyRoster()))
		{
			return false;
		}

		if (!Session.TransitionToArena(*this))
		{
			return false;
		}

		ARatRaceGameMode* Mode = Cast<ARatRaceGameMode>(Session.CurrentWorld->GetAuthGameMode());
		if (!TestNotNull(TEXT("Arena uses ARatRaceGameMode"), Mode))
		{
			return false;
		}

		TestEqual(TEXT("Arena preserves exact local player count"), GameInstance->GetJoinedPlayerCount(), RosterSize);
		TestEqual(TEXT("GameMode tracks exact active player count"), Mode->GetActivePlayerCount(), RosterSize);
		TestEqual(TEXT("Arena starts in Countdown"), Mode->GetMatchPhase(), ERatRaceMatchPhase::Countdown);
		TestEqual(TEXT("Alive player count matches roster"), Mode->GetAlivePlayerCount(), RosterSize);

		TArray<ARatRacePlayerController*> ArenaControllers;
		TSet<ARatRacePlayerController*> UniqueControllers;
		TSet<ARatRaceCharacter*> UniqueCharacters;

		for (int32 Index = 0; Index < RosterSize; ++Index)
		{
			ULocalPlayer* LocalPlayer = GameInstance->GetLocalPlayers()[Index];
			ARatRacePlayerController* PC = LocalPlayer
				? Cast<ARatRacePlayerController>(LocalPlayer->GetPlayerController(Session.CurrentWorld))
				: nullptr;
			ARatRaceCharacter* Rat = PC ? Cast<ARatRaceCharacter>(PC->GetPawn()) : nullptr;

			if (!TestNotNull(TEXT("Arena player has ARatRacePlayerController"), PC) ||
				!TestNotNull(TEXT("Arena player possesses ARatRaceCharacter"), Rat))
			{
				return false;
			}

			TestEqual(TEXT("Arena controller maps to expected local player index"),
				GameInstance->GetLocalPlayerIndex(PC), Index);
			ArenaControllers.Add(PC);
			UniqueControllers.Add(PC);
			UniqueCharacters.Add(Rat);
		}

		TestEqual(TEXT("All arena controllers are unique"), UniqueControllers.Num(), RosterSize);
		TestEqual(TEXT("All arena pawns are unique"), UniqueCharacters.Num(), RosterSize);

		if (!Session.AdvanceToPhase(*this, Mode, ERatRaceMatchPhase::Playing))
		{
			return false;
		}

		for (int32 EliminatedIndex = 0; EliminatedIndex < RosterSize - 1; ++EliminatedIndex)
		{
			Mode->EliminatePlayerForRound(ArenaControllers[EliminatedIndex]);
			const int32 ExpectedAlive = RosterSize - 1 - EliminatedIndex;
			TestEqual(TEXT("Alive count decrements after elimination"), Mode->GetAlivePlayerCount(), ExpectedAlive);

			if (ExpectedAlive > 1)
			{
				TestEqual(TEXT("Round stays in Playing while multiple players remain"),
					Mode->GetMatchPhase(), ERatRaceMatchPhase::Playing);
			}
			else
			{
				TestEqual(TEXT("Round finishes when N-1 players are eliminated"),
					Mode->GetMatchPhase(), ERatRaceMatchPhase::RoundResults);
			}
		}

		TestEqual(TEXT("Sole survivor receives round point"), Mode->GetPlayerScore(RosterSize - 1), 1);
		for (int32 EliminatedIndex = 0; EliminatedIndex < RosterSize - 1; ++EliminatedIndex)
		{
			TestEqual(TEXT("Eliminated player receives 0 points"), Mode->GetPlayerScore(EliminatedIndex), 0);
		}
	}

	// Verify direct arena launch without a lobby (1 starting player) still defaults to 4 players.
	{
		FCoopLobbyTestSession DirectSession;
		if (!DirectSession.StartWorld(*this, ARatRaceGameMode::StaticClass(), false))
		{
			return false;
		}

		FString Error;
		ULocalPlayer* FirstPlayer = DirectSession.GameInstance->CreateLocalPlayer(0, Error, false);
		if (!TestNotNull(FString::Printf(TEXT("Direct arena first local player: %s"), *Error), FirstPlayer))
		{
			return false;
		}

		if (!DirectSession.BeginPlayCurrentWorld(*this))
		{
			return false;
		}

		UWorld* PreviousGWorld = GWorld;
		GWorld = DirectSession.CurrentWorld;
		const bool bFirstSpawned = FirstPlayer->SpawnPlayActor(TEXT(""), Error, DirectSession.CurrentWorld);
		GWorld = PreviousGWorld;

		if (!TestTrue(FString::Printf(TEXT("Direct arena spawns first player: %s"), *Error), bFirstSpawned))
		{
			return false;
		}

		DirectSession.TickWorld(0.016f);

		ARatRaceGameMode* Mode = Cast<ARatRaceGameMode>(DirectSession.CurrentWorld->GetAuthGameMode());
		if (!TestNotNull(TEXT("Direct arena has ARatRaceGameMode"), Mode))
		{
			return false;
		}

		TestEqual(TEXT("Direct arena launch defaults to 4 local players"),
			DirectSession.GameInstance->GetJoinedPlayerCount(), 4);
		TestEqual(TEXT("Direct arena launch sets active player count to 4"),
			Mode->GetActivePlayerCount(), 4);
		TestEqual(TEXT("Direct arena launch starts with 4 alive players"),
			Mode->GetAlivePlayerCount(), 4);
		TestEqual(TEXT("Direct arena launch enters Countdown"),
			Mode->GetMatchPhase(), ERatRaceMatchPhase::Countdown);
	}

	return true;
}

#endif
