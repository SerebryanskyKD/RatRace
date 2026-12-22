#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "../CoopGameInstance.h"
#include "../RatRaceArenaBuilder.h"
#include "../RatRaceCatPawsHazard.h"
#include "../RatRaceCharacter.h"
#include "../RatRaceGameMode.h"
#include "../RatRaceHUD.h"
#include "../RatRaceLobbySubsystem.h"
#include "../RatRacePlagueMode.h"
#include "../RatRacePlayerController.h"
#include "../RatRaceTailComponent.h"
#include "../RatRaceTugMode.h"
#include "../SRatRaceMatchHUD.h"
#include "Animation/AnimSingleNodeInstance.h"
#include "Blueprint/UserWidget.h"
#include "Blueprint/WidgetBlueprintGeneratedClass.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Button.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextBlock.h"
#include "Components/WidgetSwitcher.h"
#include "CoreGlobals.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/WorldSettings.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/AutomationTest.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "Slate/SGameLayerManager.h"
#include "TimerManager.h"
#include "UObject/StrongObjectPtr.h"
#include "UObject/UnrealType.h"
#include "Widgets/SOverlay.h"

namespace
{
	constexpr EAutomationTestFlags PlagueTestFlags =
		EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter;

	struct FRatRacePlagueTestSession
	{
		~FRatRacePlagueTestSession()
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

		bool ConfigureLobbyAndLaunchMode(
			FAutomationTestBase& Test,
			int32 TargetRosterSize,
			int32 CardIndex,
			TSubclassOf<ARatRaceGameMode> ExpectedGameModeClass)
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

			if (!Test.TestTrue(TEXT("Select target mini-game card"), Lobby->SelectMiniGameCard(CardIndex)))
			{
				return false;
			}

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
			return TransitionToWorldPreservingViewport(Test, ExpectedGameModeClass);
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
		}

		void DetachViewportOverlay()
		{
			GameLayerManager.Reset();
			ViewportOverlay.Reset();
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
	FRatRacePlagueInitialSelectionAndVisualsTest,
	"RatRace.Plague.InitialSelectionAndVisuals",
	PlagueTestFlags)

bool FRatRacePlagueInitialSelectionAndVisualsTest::RunTest(const FString& Parameters)
{
	// 1. Verify authored menu cards and saved L_PlagueRat map asset wiring.
	const UWidgetBlueprintGeneratedClass* MenuClass = LoadObject<UWidgetBlueprintGeneratedClass>(
		nullptr, TEXT("/Game/UI/Blueprints/WBP_MainMenu.WBP_MainMenu_C"));
	if (!TestNotNull(TEXT("WBP_MainMenu class loads"), MenuClass))
	{
		return false;
	}

	const UWidgetTree* MenuTree = MenuClass->GetWidgetTreeArchetype();
	const UWidget* PlagueCard = MenuTree ? MenuTree->FindWidget(TEXT("Card_MiniGame02")) : nullptr;
	if (!TestNotNull(TEXT("Plague Rat card Card_MiniGame02 exists"), PlagueCard))
	{
		return false;
	}

	const FStrProperty* LevelMapProp = FindFProperty<FStrProperty>(PlagueCard->GetClass(), TEXT("LevelMapPath"));
	if (!TestNotNull(TEXT("Card LevelMapPath property exists"), LevelMapProp))
	{
		return false;
	}

	const FString Card2Path = LevelMapProp->GetPropertyValue_InContainer(PlagueCard);
	TestEqual(TEXT("Card_MiniGame02 points to /Game/coop/maps/L_PlagueRat"), Card2Path, FString(TEXT("/Game/coop/maps/L_PlagueRat")));
	TestTrue(TEXT("L_PlagueRat resolves to a valid map package"), UCoopGameInstance::IsValidMapPackagePath(Card2Path));

	// Card 3 points to Tug of War. Cards 4-5 placeholders keep their authored paths empty.
	const UWidget* TugCard = MenuTree->FindWidget(TEXT("Card_MiniGame03"));
	if (TestNotNull(TEXT("Tug of War card Card_MiniGame03 exists"), TugCard))
	{
		TestEqual(TEXT("Card_MiniGame03 points to /Game/coop/maps/L_TugOfWar"),
			LevelMapProp->GetPropertyValue_InContainer(TugCard), FString(TEXT("/Game/coop/maps/L_TugOfWar")));
	}
	for (int32 Idx = 4; Idx <= 5; ++Idx)
	{
		const UWidget* UnusedCard = MenuTree->FindWidget(*FString::Printf(TEXT("Card_MiniGame%02d"), Idx));
		if (TestNotNull(TEXT("Unused card exists"), UnusedCard))
		{
			TestTrue(TEXT("Unused card LevelMapPath stays empty"),
				LevelMapProp->GetPropertyValue_InContainer(UnusedCard).TrimStartAndEnd().IsEmpty());
		}
	}

	// Verify saved L_PlagueRat world specifies ARatRacePlagueMode.
	UPackage* MapPkg = LoadPackage(nullptr, TEXT("/Game/coop/maps/L_PlagueRat"), LOAD_None);
	UWorld* LoadedPlagueMap = MapPkg ? UWorld::FindWorldInPackage(MapPkg) : nullptr;
	if (TestNotNull(TEXT("L_PlagueRat UWorld loads from disk"), LoadedPlagueMap))
	{
		TestEqual(TEXT("L_PlagueRat DefaultGameMode is ARatRacePlagueMode"),
			LoadedPlagueMap->GetWorldSettings()->DefaultGameMode.Get(),
			static_cast<UClass*>(ARatRacePlagueMode::StaticClass()));
	}

	// 2. Launch a 3-player Plague Rat match via the lobby and verify initial role selection & visuals.
	FRatRacePlagueTestSession Session;
	if (!Session.StartMenuWorld(*this) ||
		!Session.ConfigureLobbyAndLaunchMode(*this, 3, 1, ARatRacePlagueMode::StaticClass()))
	{
		return false;
	}

	ARatRacePlagueMode* Mode = Cast<ARatRacePlagueMode>(Session.CurrentWorld->GetAuthGameMode());
	if (!TestNotNull(TEXT("Plague Mode active"), Mode))
	{
		return false;
	}

	// Verify Countdown phase rules & no plague assigned yet.
	TestEqual(TEXT("Starts in Countdown"), Mode->GetMatchPhase(), ERatRaceMatchPhase::Countdown);
	TestEqual(TEXT("Round title is Plague Rat"), Mode->GetRoundTitle().ToString(), FString(TEXT("Plague Rat")));
	TestNull(TEXT("No plague rat assigned during Countdown"), Mode->GetPlagueController());
	TestNull(TEXT("No Cat Paws hazard during Countdown"), Mode->GetActiveCatPawsHazard());

	// Verify Plague arena has distinct visual floor color compared to default Cat Paws arena.
	ARatRaceArenaBuilder* Arena = nullptr;
	for (TActorIterator<ARatRaceArenaBuilder> It(Session.CurrentWorld); It; ++It)
	{
		Arena = *It;
		break;
	}
	if (TestNotNull(TEXT("Arena builder exists in Plague Rat"), Arena))
	{
		const ARatRaceArenaBuilder* DefaultArenaCDO = GetDefault<ARatRaceArenaBuilder>();
		TestFalse(TEXT("Plague Rat arena floor color differs visually from Cat Paws default"),
			Arena->GetFloorColor().Equals(DefaultArenaCDO->GetFloorColor()));
	}

	// Advance into Playing: exactly one plague rat chosen, zero Cat Paws hazards.
	if (!Session.AdvanceToPhase(*this, Mode, ERatRaceMatchPhase::Playing))
	{
		return false;
	}

	TestNull(TEXT("Cat Paws hazard is never spawned in Plague Rat"), Mode->GetActiveCatPawsHazard());
	int32 CatPawsActorCount = 0;
	for (TActorIterator<ARatRaceCatPawsHazard> It(Session.CurrentWorld); It; ++It)
	{
		++CatPawsActorCount;
	}
	TestEqual(TEXT("Zero ARatRaceCatPawsHazard actors exist in Plague Rat world"), CatPawsActorCount, 0);

	int32 PlagueCount = 0;
	int32 PlagueIdx = INDEX_NONE;
	for (int32 Index = 0; Index < 3; ++Index)
	{
		ARatRacePlayerController* PC = Session.GetArenaPC(Index);
		ARatRaceCharacter* Rat = Session.GetRat(Index);
		if (!TestNotNull(TEXT("Player rat exists"), Rat))
		{
			return false;
		}

		// Individual player color must ALWAYS remain intact.
		TestTrue(TEXT("Player rat keeps individual color"),
			Rat->GetPlayerColor().Equals(UCoopGameInstance::GetDefaultPlayerColor(Index)));

		if (Mode->IsPlaguePlayer(PC))
		{
			++PlagueCount;
			PlagueIdx = Index;
			TestTrue(TEXT("Plague rat reports IsPlagueInfected"), Rat->IsPlagueInfected());
			TestTrue(TEXT("Plague rat aura mesh visible"), Rat->GetPlagueAuraMesh()->IsVisible());
			TestTrue(TEXT("Plague rat overhead marker visible"), Rat->GetPlagueMarkerMesh()->IsVisible());
			TestFalse(TEXT("Initial plague rat is not stunned"), Rat->IsPlagueStunned());
			TestFalse(TEXT("Initial plague rat stun marker hidden"), Rat->GetStunMarkerMesh()->IsVisible());
			TestTrue(TEXT("Plague rat receives configured speed multiplier"),
				FMath::IsNearlyEqual(Rat->GetSpeedMultiplier(), Mode->GetPlagueSpeedMultiplier(), 0.001f));
		}
		else
		{
			TestFalse(TEXT("Healthy rat is not infected"), Rat->IsPlagueInfected());
			TestFalse(TEXT("Healthy rat aura mesh hidden"), Rat->GetPlagueAuraMesh()->IsVisible());
			TestFalse(TEXT("Healthy rat overhead marker hidden"), Rat->GetPlagueMarkerMesh()->IsVisible());
			TestTrue(TEXT("Healthy rat keeps 1.0 speed multiplier"),
				FMath::IsNearlyEqual(Rat->GetSpeedMultiplier(), 1.f, 0.001f));
		}
	}

	TestEqual(TEXT("Exactly one rat is plagued at round start"), PlagueCount, 1);

	const FRatRaceMatchHudState HudState = Mode->BuildMatchHudState();
	TestTrue(TEXT("HUD ModeStatusText indicates active plague player"),
		HudState.ModeStatusText.Contains(FString::Printf(TEXT("P%d"), PlagueIdx + 1)));
	for (int32 Index = 0; Index < 3; ++Index)
	{
		TestEqual(TEXT("HUD card bIsPlague matches game mode"), HudState.Players[Index].bIsPlague, Index == PlagueIdx);
		TestFalse(TEXT("HUD card bIsStunned false at round start"), HudState.Players[Index].bIsStunned);
		TestTrue(TEXT("HUD card swatch keeps player individual color"),
			HudState.Players[Index].Color.Equals(UCoopGameInstance::GetDefaultPlayerColor(Index)));
	}

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FRatRacePlagueBiteDistanceTransferStunCooldownTest,
	"RatRace.Plague.BiteDistanceTransferStunAndCooldown",
	PlagueTestFlags)

bool FRatRacePlagueBiteDistanceTransferStunCooldownTest::RunTest(const FString& Parameters)
{
	FRatRacePlagueTestSession Session;
	if (!Session.StartMenuWorld(*this) ||
		!Session.ConfigureLobbyAndLaunchMode(*this, 3, 1, ARatRacePlagueMode::StaticClass()))
	{
		return false;
	}

	ARatRacePlagueMode* Mode = Cast<ARatRacePlagueMode>(Session.CurrentWorld->GetAuthGameMode());
	if (!TestNotNull(TEXT("Plague Mode valid"), Mode))
	{
		return false;
	}

	Mode->SetNextRoundForcedPlaguePlayerIndex(0);
	if (!Session.AdvanceToPhase(*this, Mode, ERatRaceMatchPhase::Playing))
	{
		return false;
	}

	ARatRacePlayerController* PC0 = Session.GetArenaPC(0);
	ARatRacePlayerController* PC1 = Session.GetArenaPC(1);
	ARatRacePlayerController* PC2 = Session.GetArenaPC(2);
	ARatRaceCharacter* Rat0 = Session.GetRat(0);
	ARatRaceCharacter* Rat1 = Session.GetRat(1);
	ARatRaceCharacter* Rat2 = Session.GetRat(2);
	if (!TestNotNull(TEXT("PC0 valid"), PC0) || !TestNotNull(TEXT("PC1 valid"), PC1) || !TestNotNull(TEXT("PC2 valid"), PC2) ||
		!TestNotNull(TEXT("Rat0 valid"), Rat0) || !TestNotNull(TEXT("Rat1 valid"), Rat1) || !TestNotNull(TEXT("Rat2 valid"), Rat2))
	{
		return false;
	}

	TestEqual(TEXT("P0 starts as plague rat"), Mode->GetPlaguePlayerIndex(), 0);
	TestFalse(TEXT("Plague rat cannot use tail grab"), Mode->CanPlayerUseTailGrab(PC0));
	TestFalse(TEXT("Plague rat Tail->TryGrab is rejected"), Rat0->GetTail()->TryGrab());
	TestTrue(TEXT("Healthy rat can use tail grab"), Mode->CanPlayerUseTailGrab(PC1));

	// Position Rat0 and Rat1 on open floor just beyond BiteRadius (BiteRadius + 20 uu) and Rat2 far away.
	const float Radius = Mode->GetBiteRadius();
	Rat0->SetActorLocation(FVector(-600.f, -900.f, 95.f), false, nullptr, ETeleportType::TeleportPhysics);
	Rat1->SetActorLocation(FVector(-600.f + Radius + 20.f, -900.f, 95.f), false, nullptr, ETeleportType::TeleportPhysics);
	Rat2->SetActorLocation(FVector(600.f, 900.f, 95.f), false, nullptr, ETeleportType::TeleportPhysics);

	TestFalse(TEXT("Bite beyond BiteRadius fails"), Mode->TryPlagueBite(PC0));
	TestEqual(TEXT("Plague remains on P0 after out-of-range bite"), Mode->GetPlaguePlayerIndex(), 0);
	TestFalse(TEXT("Healthy rat cannot bite"), Mode->TryPlagueBite(PC1));

	// Place Rat1 right inside BiteRadius on open floor (clear of all arena platforms).
	Rat0->SetActorRotation(FRotator::ZeroRotator);
	Rat1->SetActorRotation(FRotator::ZeroRotator);
	Rat1->SetActorLocation(FVector(-600.f + Radius - 30.f, -900.f, 95.f), false, nullptr, ETeleportType::TeleportPhysics);

	// Trigger bite through PlayerController's shared E / RT interact path.
	TestTrue(TEXT("Interact action succeeds for plague rat"), PC0->RequestInteractAction());
	TestEqual(TEXT("Plague transfers to P1"), Mode->GetPlaguePlayerIndex(), 1);
	TestEqual(TEXT("TransferCount increments to 1"), Mode->GetTransferCount(), 1);
	TestFalse(TEXT("Former plague rat P0 is now healthy"), Rat0->IsPlagueInfected());
	TestFalse(TEXT("Former plague rat P0 aura hidden"), Rat0->GetPlagueAuraMesh()->IsVisible());
	TestTrue(TEXT("Former plague rat P0 speed restored to 1.0x"), FMath::IsNearlyEqual(Rat0->GetSpeedMultiplier(), 1.f, 0.001f));
	TestFalse(TEXT("Former plague rat P0 is NOT holding a tail after bite"), Rat0->GetTail()->IsHoldingTail());

	TestTrue(TEXT("New plague rat P1 is infected"), Rat1->IsPlagueInfected());
	TestTrue(TEXT("New plague rat P1 aura visible"), Rat1->GetPlagueAuraMesh()->IsVisible());
	TestTrue(TEXT("New plague rat P1 is stunned"), Mode->IsPlayerStunned(PC1) && Rat1->IsPlagueStunned());
	TestTrue(TEXT("New plague rat P1 stun marker visible"), Rat1->GetStunMarkerMesh()->IsVisible());
	TestFalse(TEXT("Stunned P1 cannot move or jump"), Mode->CanPlayerMoveOrJump(PC1));
	TestFalse(TEXT("Stunned P1 cannot grab tails"), Mode->CanPlayerUseTailGrab(PC1));
	TestTrue(TEXT("Bite cooldown is active right after transfer"), Mode->IsBiteOnCooldown());
	TestEqual(TEXT("Stunned P1 MaxWalkSpeed is zero"), Rat1->GetCharacterMovement()->MaxWalkSpeed, 0.f);

	// Stunned P1 cannot move or instantly bite back (anti-ping-pong).
	const FVector StunnedStartPos = Rat1->GetActorLocation();
	TestFalse(TEXT("Instant re-bite blocked while stunned & on cooldown"), Mode->TryPlagueBite(PC1));
	for (int32 Frame = 0; Frame < 4; ++Frame)
	{
		Rat1->AddMovementInput(FVector::ForwardVector, 1.f);
		Session.TickWorld(0.05f);
	}
	TestTrue(TEXT("Stunned P1 did not move horizontally"),
		FVector::Dist2D(StunnedStartPos, Rat1->GetActorLocation()) < 1.f);
	TestEqual(TEXT("Plague stays on P1 while stunned"), Mode->GetPlaguePlayerIndex(), 1);

	// Advance just past stun duration (total 1.05s > 1.0s) while still inside cooldown (1.25s).
	for (int32 Frame = 0; Frame < 17; ++Frame)
	{
		Session.TickWorld(0.05f);
	}
	TestFalse(TEXT("P1 stun ends after BiteStunDuration"), Mode->IsPlayerStunned(PC1) || Rat1->IsPlagueStunned());
	TestFalse(TEXT("P1 stun marker hidden after recovery"), Rat1->GetStunMarkerMesh()->IsVisible());
	TestTrue(TEXT("P1 CanPlayerMoveOrJump restored"), Mode->CanPlayerMoveOrJump(PC1));
	TestTrue(TEXT("P1 MaxWalkSpeed restored with PlagueSpeedMultiplier"),
		FMath::IsNearlyEqual(
			Rat1->GetCharacterMovement()->MaxWalkSpeed,
			Rat1->GetBaseWalkSpeed() * Mode->GetPlagueSpeedMultiplier(),
			0.5f));
	TestTrue(TEXT("Bite cooldown STILL blocks instant ping-pong right after stun"), Mode->IsBiteOnCooldown());
	TestFalse(TEXT("Bite still rejected while cooldown remains"), Mode->TryPlagueBite(PC1));

	// Verify P1 can move again after stun clears.
	const FVector PostStunPos = Rat1->GetActorLocation();
	for (int32 Frame = 0; Frame < 8; ++Frame)
	{
		Rat1->AddMovementInput(FVector::ForwardVector, 1.f);
		Session.TickWorld(0.05f);
	}
	TestTrue(TEXT("Recovered P1 moves freely under input"),
		Rat1->GetActorLocation().X > PostStunPos.X + 1.f);

	// Cooldown (1.25s) has now expired (total > 1.45s): P1 can bite P0 cleanly!
	TestFalse(TEXT("Bite cooldown expired"), Mode->IsBiteOnCooldown());
	Rat1->SetActorLocation(Rat0->GetActorLocation() + FVector(Radius - 30.f, 0.f, 0.f), false, nullptr, ETeleportType::TeleportPhysics);
	TestTrue(TEXT("P1 can transfer plague back to P0 after cooldown expires"), Mode->TryPlagueBite(PC1));
	TestEqual(TEXT("Plague transferred to P0"), Mode->GetPlaguePlayerIndex(), 0);
	TestEqual(TEXT("TransferCount incremented to 2"), Mode->GetTransferCount(), 2);
	TestTrue(TEXT("P0 is now stunned"), Mode->IsPlayerStunned(PC0));

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FRatRacePlagueTimerScoringAndRoundResetTest,
	"RatRace.Plague.RoundTimerScoringAndResetBetweenRounds",
	PlagueTestFlags)

bool FRatRacePlagueTimerScoringAndRoundResetTest::RunTest(const FString& Parameters)
{
	FRatRacePlagueTestSession Session;
	if (!Session.StartMenuWorld(*this) ||
		!Session.ConfigureLobbyAndLaunchMode(*this, 3, 1, ARatRacePlagueMode::StaticClass()))
	{
		return false;
	}

	ARatRacePlagueMode* Mode = Cast<ARatRacePlagueMode>(Session.CurrentWorld->GetAuthGameMode());
	if (!TestNotNull(TEXT("Plague Mode valid"), Mode))
	{
		return false;
	}

	// Round 1: P0 starts plagued and stays plagued until round timer expires.
	Mode->SetNextRoundForcedPlaguePlayerIndex(0);
	if (!Session.AdvanceToPhase(*this, Mode, ERatRaceMatchPhase::Playing))
	{
		return false;
	}

	const float Remaining = Mode->GetPhaseTimeRemaining();
	TestTrue(TEXT("Round timer is active in Plague Rat"), Remaining > 10.f);
	{
		UWorld* PreviousGWorld = GWorld;
		GWorld = Session.CurrentWorld;
		++GFrameCounter;
		Session.CurrentWorld->GetTimerManager().Tick(Remaining + 0.1f);
		GWorld = PreviousGWorld;
	}
	Session.TickWorld(0.016f);

	TestEqual(TEXT("Timer expiration ends Round 1 into RoundResults"), Mode->GetMatchPhase(), ERatRaceMatchPhase::RoundResults);
	TestEqual(TEXT("P0 recorded as round loser"), Mode->GetLastRoundLoserPlayerIndex(), 0);
	TestTrue(TEXT("Plague rat P0 is eliminated on timer end"), Mode->IsPlayerIndexEliminated(0));
	TestEqual(TEXT("Plague rat P0 scores 0"), Mode->GetPlayerScore(0), 0);
	TestEqual(TEXT("Healthy rat P1 scores 1"), Mode->GetPlayerScore(1), 1);
	TestEqual(TEXT("Healthy rat P2 scores 1"), Mode->GetPlayerScore(2), 1);
	TestNull(TEXT("Plague controller cleared after round finish"), Mode->GetPlagueController());
	TestFalse(TEXT("All rats cleared of plague visuals in RoundResults"), Session.GetRat(0)->IsPlagueInfected());

	// Advance to Round 2 Countdown: verify complete reset of elimination, stun, speed, and visuals.
	Mode->SetNextRoundForcedPlaguePlayerIndex(1);
	if (!Session.AdvanceToPhase(*this, Mode, ERatRaceMatchPhase::Countdown))
	{
		return false;
	}
	TestEqual(TEXT("Advanced to Round 2"), Mode->GetCurrentRound(), 2);
	for (int32 Index = 0; Index < 3; ++Index)
	{
		ARatRaceCharacter* Rat = Session.GetRat(Index);
		TestFalse(TEXT("Elimination cleared in Round 2 Countdown"), Mode->IsPlayerIndexEliminated(Index));
		TestFalse(TEXT("No lingering plague flag in Round 2 Countdown"), Rat->IsPlagueInfected());
		TestFalse(TEXT("No lingering stun flag in Round 2 Countdown"), Rat->IsPlagueStunned());
		TestTrue(TEXT("Walk speed multiplier reset to 1.0 in Countdown"),
			FMath::IsNearlyEqual(Rat->GetSpeedMultiplier(), 1.f, 0.001f));
	}

	// Round 2: P1 starts plagued, bites P2 (leaving P2 stunned), and round ends while P2 is plagued & stunned.
	if (!Session.AdvanceToPhase(*this, Mode, ERatRaceMatchPhase::Playing))
	{
		return false;
	}
	Session.GetRat(2)->SetActorLocation(
		Session.GetRat(1)->GetActorLocation() + FVector(100.f, 0.f, 0.f),
		false, nullptr, ETeleportType::TeleportPhysics);
	TestTrue(TEXT("P1 bites P2 in Round 2"), Mode->TryPlagueBite(Session.GetArenaPC(1)));
	TestTrue(TEXT("P2 is stunned before Round 2 ends"), Mode->IsPlayerStunned(Session.GetArenaPC(2)));

	Mode->FinishCurrentRound();
	Session.TickWorld(0.016f);
	TestEqual(TEXT("Round 2 loser is P2"), Mode->GetLastRoundLoserPlayerIndex(), 2);
	TestFalse(TEXT("P2 stun cleared immediately on round end"), Mode->IsPlayerStunned(Session.GetArenaPC(2)) || Session.GetRat(2)->IsPlagueStunned());
	TestEqual(TEXT("P0 score is now 1"), Mode->GetPlayerScore(0), 1);
	TestEqual(TEXT("P1 score is now 2"), Mode->GetPlayerScore(1), 2);
	TestEqual(TEXT("P2 score stays 1"), Mode->GetPlayerScore(2), 1);

	// Round 3: P2 loses again -> P1 wins outright with 3 pts (P0=2, P1=3, P2=1).
	Mode->SetNextRoundForcedPlaguePlayerIndex(2);
	if (!Session.AdvanceToPhase(*this, Mode, ERatRaceMatchPhase::Countdown) ||
		!Session.AdvanceToPhase(*this, Mode, ERatRaceMatchPhase::Playing))
	{
		return false;
	}
	Mode->FinishCurrentRound();
	if (!Session.AdvanceToPhase(*this, Mode, ERatRaceMatchPhase::MatchResults))
	{
		return false;
	}

	TestEqual(TEXT("Final scores: P0=2"), Mode->GetPlayerScore(0), 2);
	TestEqual(TEXT("Final scores: P1=3"), Mode->GetPlayerScore(1), 3);
	TestEqual(TEXT("Final scores: P2=1"), Mode->GetPlayerScore(2), 1);
	TestTrue(TEXT("P1 is sole match winner"), Mode->GetMatchWinnerPlayerIndices() == TArray<int32>{ 1 });

	// Rematch resets scores and plague state cleanly.
	TestTrue(TEXT("Rematch succeeds from Plague Rat MatchResults"), Mode->StartNextMatch());
	TestEqual(TEXT("Rematch restarts Round 1"), Mode->GetCurrentRound(), 1);
	TestEqual(TEXT("Rematch preserves 3 players"), Mode->GetActivePlayerCount(), 3);
	TestEqual(TEXT("Rematch resets TransferCount"), Mode->GetTransferCount(), 0);
	for (int32 Index = 0; Index < 3; ++Index)
	{
		TestEqual(TEXT("Rematch clears player score"), Mode->GetPlayerScore(Index), 0);
	}

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FRatRacePlagueRosterSizesAndMenuSelectionTest,
	"RatRace.Plague.RosterSizesTwoThreeFourAndMenuSelection",
	PlagueTestFlags)

bool FRatRacePlagueRosterSizesAndMenuSelectionTest::RunTest(const FString& Parameters)
{
	// Verify lobby card titles, rules display, and switching between Cat Paws and Plague Rat.
	{
		FRatRacePlagueTestSession MenuSession;
		if (!MenuSession.StartMenuWorld(*this))
		{
			return false;
		}

		UWidgetBlueprintGeneratedClass* MenuClass = LoadObject<UWidgetBlueprintGeneratedClass>(
			nullptr, TEXT("/Game/UI/Blueprints/WBP_MainMenu.WBP_MainMenu_C"));
		APlayerController* MenuPC = MenuSession.CurrentWorld->GetFirstPlayerController();
		UUserWidget* MenuWidget = (MenuPC && MenuClass) ? CreateWidget<UUserWidget>(MenuPC, MenuClass) : nullptr;
		TStrongObjectPtr<UUserWidget> MenuWidgetGuard(MenuWidget);
		URatRaceLobbySubsystem* Lobby = MenuSession.CurrentWorld->GetSubsystem<URatRaceLobbySubsystem>();
		if (!TestNotNull(TEXT("MenuWidget created"), MenuWidget) ||
			!TestNotNull(TEXT("Lobby valid"), Lobby) ||
			!TestTrue(TEXT("Lobby attached"), Lobby->AttachToMainMenu(MenuWidget)))
		{
			return false;
		}

		TestEqual(TEXT("Card 0 title is Cat Paws"), Lobby->GetMiniGameCardTitle(0).ToString(), FString(TEXT("Cat Paws")));
		TestEqual(TEXT("Card 1 title is Plague Rat"), Lobby->GetMiniGameCardTitle(1).ToString(), FString(TEXT("Plague Rat")));
		TestEqual(TEXT("Card 1 map path is L_PlagueRat"), Lobby->GetMiniGameCardMapPath(1), FString(TEXT("/Game/coop/maps/L_PlagueRat")));
		TestTrue(TEXT("Switching to Plague Rat succeeds"), Lobby->SelectMiniGameCard(1));
		TestTrue(TEXT("Selected title text shows Plague Rat"),
			Lobby->GetSelectedMiniGameTextBlock()->GetText().ToString().Contains(TEXT("Plague Rat")));
		TestNotNull(TEXT("Selected rules text block exists"), Lobby->GetSelectedMiniGameRulesTextBlock());
		TestTrue(TEXT("Selected rules text describes Plague Rat"),
			Lobby->GetSelectedMiniGameRulesTextBlock()->GetText().ToString().Contains(TEXT("Bite")));

		TestTrue(TEXT("Switching back to Cat Paws succeeds"), Lobby->SelectMiniGameCard(0));
		TestTrue(TEXT("Selected rules text switches back to Cat Paws"),
			Lobby->GetSelectedMiniGameRulesTextBlock()->GetText().ToString().Contains(TEXT("cat paws")));
	}

	// Verify 2, 3, and 4 player rosters in Plague Rat.
	for (int32 RosterSize = 2; RosterSize <= 4; ++RosterSize)
	{
		FRatRacePlagueTestSession Session;
		if (!Session.StartMenuWorld(*this) ||
			!Session.ConfigureLobbyAndLaunchMode(*this, RosterSize, 1, ARatRacePlagueMode::StaticClass()))
		{
			return false;
		}

		ARatRacePlagueMode* Mode = Cast<ARatRacePlagueMode>(Session.CurrentWorld->GetAuthGameMode());
		if (!TestNotNull(TEXT("Plague Mode active for roster size"), Mode))
		{
			return false;
		}

		TestEqual(TEXT("Plague active player count matches lobby roster"), Mode->GetActivePlayerCount(), RosterSize);
		TestEqual(TEXT("No extra local players created"), Session.GameInstance->GetJoinedPlayerCount(), RosterSize);

		if (!Session.AdvanceToPhase(*this, Mode, ERatRaceMatchPhase::Playing))
		{
			return false;
		}

		const int32 PlagueIdx = Mode->GetPlaguePlayerIndex();
		TestTrue(TEXT("Valid plague player selected for roster"), PlagueIdx >= 0 && PlagueIdx < RosterSize);

		Mode->FinishCurrentRound();
		Session.TickWorld(0.016f);

		int32 ScoringCount = 0;
		for (int32 Index = 0; Index < RosterSize; ++Index)
		{
			if (Index == PlagueIdx)
			{
				TestEqual(TEXT("Plague rat scores 0"), Mode->GetPlayerScore(Index), 0);
			}
			else
			{
				TestEqual(TEXT("Healthy rat scores 1"), Mode->GetPlayerScore(Index), 1);
				++ScoringCount;
			}
		}
		TestEqual(TEXT("Exactly RosterSize-1 healthy players scored"), ScoringCount, RosterSize - 1);
	}

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FRatRacePlaguePauseAndCrossModeIsolationTest,
	"RatRace.Plague.PauseMenuAndCrossModeIsolation",
	PlagueTestFlags)

bool FRatRacePlaguePauseAndCrossModeIsolationTest::RunTest(const FString& Parameters)
{
	FRatRacePlagueTestSession Session;
	if (!Session.StartMenuWorld(*this))
	{
		return false;
	}

	// 1. Launch Cat Paws with 2 players: verify Cat Paws active and ZERO plague effects.
	if (!Session.ConfigureLobbyAndLaunchMode(*this, 2, 0, ARatRaceGameMode::StaticClass()))
	{
		return false;
	}
	{
		ARatRaceGameMode* CatMode = Cast<ARatRaceGameMode>(Session.CurrentWorld->GetAuthGameMode());
		if (!TestNotNull(TEXT("Cat Paws GameMode active"), CatMode) ||
			!Session.AdvanceToPhase(*this, CatMode, ERatRaceMatchPhase::Playing))
		{
			return false;
		}
		TestFalse(TEXT("Cat Paws is not ARatRacePlagueMode"), CatMode->IsA<ARatRacePlagueMode>());
		TestNotNull(TEXT("Cat Paws hazard spawned"), CatMode->GetActiveCatPawsHazard());
		for (int32 i = 0; i < 2; ++i)
		{
			TestFalse(TEXT("No plague effect in Cat Paws"), Session.GetRat(i)->IsPlagueInfected());
			TestFalse(TEXT("No stun effect in Cat Paws"), Session.GetRat(i)->IsPlagueStunned());
		}

		// Return to Main Menu via pause menu.
		TestTrue(TEXT("Pause opens in Cat Paws"), CatMode->OpenPauseMenu());
		CatMode->RequestExitToMainMenuConfirmation();
		TestTrue(TEXT("Confirm exit returns to menu"), CatMode->ConfirmExitMatchToMainMenu());
		TestEqual(TEXT("Roster reset to 1 player after Cat Paws"), Session.GameInstance->GetJoinedPlayerCount(), 1);
	}

	// 2. Return to menu -> change roster to 3 players -> launch Plague Rat.
	if (!Session.TransitionToWorldPreservingViewport(*this, AGameModeBase::StaticClass()) ||
		!Session.ConfigureLobbyAndLaunchMode(*this, 3, 1, ARatRacePlagueMode::StaticClass()))
	{
		return false;
	}
	{
		ARatRacePlagueMode* PlagueMode = Cast<ARatRacePlagueMode>(Session.CurrentWorld->GetAuthGameMode());
		ARatRacePlayerController* PC0 = Session.GetArenaPC(0);
		ARatRacePlayerController* PC1 = Session.GetArenaPC(1);
		if (!TestNotNull(TEXT("Plague Mode active"), PlagueMode) ||
			!TestNotNull(TEXT("PC0 valid"), PC0) ||
			!TestNotNull(TEXT("PC1 valid"), PC1))
		{
			return false;
		}

		PlagueMode->SetNextRoundForcedPlaguePlayerIndex(0);
		if (!Session.AdvanceToPhase(*this, PlagueMode, ERatRaceMatchPhase::Playing))
		{
			return false;
		}
		TestNull(TEXT("No Cat Paws hazard in Plague Rat"), PlagueMode->GetActiveCatPawsHazard());

		// Trigger bite so P1 is mid-stun and bite is on cooldown, then PAUSE!
		Session.GetRat(1)->SetActorLocation(
			Session.GetRat(0)->GetActorLocation() + FVector(100.f, 0.f, 0.f),
			false, nullptr, ETeleportType::TeleportPhysics);
		TestTrue(TEXT("P0 bites P1 before pause"), PlagueMode->TryPlagueBite(PC0));

		const float RoundTimeBefore = PlagueMode->GetPhaseTimeRemaining();
		const float StunTimeBefore = PlagueMode->GetStunTimeRemaining();
		const float CooldownBefore = PlagueMode->GetBiteCooldownRemaining();
		TestTrue(TEXT("Stun timer positive before pause"), StunTimeBefore > 0.2f);
		TestTrue(TEXT("Cooldown timer positive before pause"), CooldownBefore > 0.2f);

		TestTrue(TEXT("Pause opens in Plague Rat"), PC0->RequestTogglePause());
		TestTrue(TEXT("World is paused"), UGameplayStatics::IsGamePaused(Session.CurrentWorld));
		TestTrue(TEXT("Viewport switches to UIOnly on pause"), Session.PersistentViewport->IgnoreInput());

		// Tick 2.5 seconds while paused: round, stun, and cooldown timers MUST ALL freeze!
		for (int32 Frame = 0; Frame < 25; ++Frame)
		{
			Session.TickWorld(0.1f);
		}
		TestEqual(TEXT("Plague round timer frozen during pause"), PlagueMode->GetPhaseTimeRemaining(), RoundTimeBefore);
		TestEqual(TEXT("Plague stun timer frozen during pause"), PlagueMode->GetStunTimeRemaining(), StunTimeBefore);
		TestEqual(TEXT("Plague bite cooldown frozen during pause"), PlagueMode->GetBiteCooldownRemaining(), CooldownBefore);
		TestTrue(TEXT("P1 remains stunned while paused"), PlagueMode->IsPlayerStunned(PC1));
		TestFalse(TEXT("Bite action blocked while paused"), PlagueMode->TryPlagueBite(PC1));

		// Resume: input recovers and stun timer finishes normally.
		TestTrue(TEXT("Resume closes pause in Plague Rat"), PlagueMode->ResumeMatch());
		TestFalse(TEXT("World unpaused"), UGameplayStatics::IsGamePaused(Session.CurrentWorld));
		TestFalse(TEXT("Viewport IgnoreInput cleared on resume"), Session.PersistentViewport->IgnoreInput());

		for (int32 Frame = 0; Frame < 15; ++Frame)
		{
			Session.TickWorld(0.1f);
		}
		TestFalse(TEXT("P1 stun finishes after resume"), PlagueMode->IsPlayerStunned(PC1));

		// Exit via pause menu -> confirm clean reset back to 1 player.
		TestTrue(TEXT("Open pause menu for exit"), PlagueMode->OpenPauseMenu());
		PlagueMode->RequestExitToMainMenuConfirmation();
		TestTrue(TEXT("Confirm exit from Plague Rat"), PlagueMode->ConfirmExitMatchToMainMenu());
		TestFalse(TEXT("World unpaused after exit"), UGameplayStatics::IsGamePaused(Session.CurrentWorld));
		TestNull(TEXT("Plague controller cleared on exit"), PlagueMode->GetPlagueController());
		TestEqual(TEXT("Roster reset to 1 player after Plague Rat exit"), Session.GameInstance->GetJoinedPlayerCount(), 1);
	}

	// 3. Return to menu -> launch Cat Paws with 4 players -> verify ZERO leaked plague state!
	if (!Session.TransitionToWorldPreservingViewport(*this, AGameModeBase::StaticClass()) ||
		!Session.ConfigureLobbyAndLaunchMode(*this, 4, 0, ARatRaceGameMode::StaticClass()))
	{
		return false;
	}
	{
		ARatRaceGameMode* CatMode4 = Cast<ARatRaceGameMode>(Session.CurrentWorld->GetAuthGameMode());
		if (!TestNotNull(TEXT("4P Cat Paws GameMode active"), CatMode4) ||
			!Session.AdvanceToPhase(*this, CatMode4, ERatRaceMatchPhase::Playing))
		{
			return false;
		}
		TestEqual(TEXT("4P Cat Paws has 4 active players"), CatMode4->GetActivePlayerCount(), 4);
		TestNotNull(TEXT("4P Cat Paws hazard active"), CatMode4->GetActiveCatPawsHazard());
		for (int32 i = 0; i < 4; ++i)
		{
			ARatRaceCharacter* Rat = Session.GetRat(i);
			TestFalse(TEXT("4P Cat Paws rat has no leaked plague state"), Rat->IsPlagueInfected());
			TestFalse(TEXT("4P Cat Paws rat has no leaked stun state"), Rat->IsPlagueStunned());
			TestFalse(TEXT("4P Cat Paws rat plague aura hidden"), Rat->GetPlagueAuraMesh()->IsVisible());
			TestTrue(TEXT("4P Cat Paws rat has clean 1.0x walk speed"),
				FMath::IsNearlyEqual(Rat->GetSpeedMultiplier(), 1.f, 0.001f));
		}
	}

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FRatRacePlaguePackagingConfigTest,
	"RatRace.Plague.PackagingAndIoStoreConfig",
	PlagueTestFlags)

bool FRatRacePlaguePackagingConfigTest::RunTest(const FString& Parameters)
{
	TArray<FString> MapsToCookRaw;
	GConfig->GetArray(TEXT("/Script/UnrealEd.ProjectPackagingSettings"), TEXT("MapsToCook"), MapsToCookRaw, GGameIni);

	bool bHasPlagueMap = false;
	for (const FString& Entry : MapsToCookRaw)
	{
		if (Entry.Contains(TEXT("/Game/coop/maps/L_PlagueRat"), ESearchCase::IgnoreCase))
		{
			bHasPlagueMap = true;
			break;
		}
	}

	TestTrue(TEXT("DefaultGame.ini MapsToCook includes /Game/coop/maps/L_PlagueRat"), bHasPlagueMap);
	TestTrue(TEXT("IsValidMapPackagePath accepts /Game/coop/maps/L_PlagueRat"),
		UCoopGameInstance::IsValidMapPackagePath(TEXT("/Game/coop/maps/L_PlagueRat")));
	TestTrue(TEXT("IoStore extensionless map validation accepts L_PlagueRat"),
		UCoopGameInstance::IsValidResolvedMapPackageFilename(
			TEXT("/Game/coop/maps/L_PlagueRat"),
			TEXT("../../../RatRace/Content/coop/maps/L_PlagueRat")));

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FRatRacePlagueBalanceDurationAndSpeedTest,
	"RatRace.Plague.BalanceRoundDurationAndSpeedBonus",
	PlagueTestFlags)

bool FRatRacePlagueBalanceDurationAndSpeedTest::RunTest(const FString& Parameters)
{
	FRatRacePlagueTestSession Session;
	if (!Session.StartMenuWorld(*this) ||
		!Session.ConfigureLobbyAndLaunchMode(*this, 3, 1, ARatRacePlagueMode::StaticClass()))
	{
		return false;
	}

	ARatRacePlagueMode* Mode = Cast<ARatRacePlagueMode>(Session.CurrentWorld->GetAuthGameMode());
	if (!TestNotNull(TEXT("Plague Mode active"), Mode))
	{
		return false;
	}

	// 1. Verify agreed balance parameters: 30s round duration and +20% speed multiplier.
	TestEqual(TEXT("Plague Rat active round duration is 30 seconds"), Mode->GetRoundDuration(), 30.f, 0.001f);
	TestEqual(TEXT("Plague Rat speed multiplier is 1.20 (+20%)"), Mode->GetPlagueSpeedMultiplier(), 1.20f, 0.001f);
	TestTrue(TEXT("Plague Rat rules text reflects 30s round and 20% speed bonus"),
		Mode->GetRoundRulesText().ToString().Contains(TEXT("30s"))
		&& Mode->GetRoundRulesText().ToString().Contains(TEXT("20%")));

	Mode->SetNextRoundForcedPlaguePlayerIndex(0);
	if (!Session.AdvanceToPhase(*this, Mode, ERatRaceMatchPhase::Playing))
	{
		return false;
	}

	const FRatRaceMatchHudState StartHud = Mode->BuildMatchHudState();
	TestTrue(TEXT("HUD timer starts at 30 seconds (within 29..30s after entering Playing)"),
		StartHud.DisplaySeconds >= 29 && StartHud.DisplaySeconds <= 30);

	ARatRacePlayerController* PC[3] = { Session.GetArenaPC(0), Session.GetArenaPC(1), Session.GetArenaPC(2) };
	ARatRaceCharacter* Rat[3] = { Session.GetRat(0), Session.GetRat(1), Session.GetRat(2) };
	if (!TestNotNull(TEXT("Rat0 valid"), Rat[0]) || !TestNotNull(TEXT("Rat1 valid"), Rat[1]) || !TestNotNull(TEXT("Rat2 valid"), Rat[2]))
	{
		return false;
	}

	const float BaseSpeed = Rat[0]->GetBaseWalkSpeed();
	const float ExpectedPlagueSpeed = BaseSpeed * 1.20f;
	TestEqual(TEXT("Initial plague rat P0 has exact +20% walk speed"),
		Rat[0]->GetCharacterMovement()->MaxWalkSpeed, ExpectedPlagueSpeed, 0.5f);
	TestEqual(TEXT("Healthy rat P1 has base 1.0x walk speed"),
		Rat[1]->GetCharacterMovement()->MaxWalkSpeed, BaseSpeed, 0.5f);
	TestEqual(TEXT("Healthy rat P2 has base 1.0x walk speed"),
		Rat[2]->GetCharacterMovement()->MaxWalkSpeed, BaseSpeed, 0.5f);

	// 2. Repeated role transfers (P0 -> P1 -> P0 -> P2) must NEVER accumulate speed bonuses,
	// must immediately restore 1.0x on former plague rat, and must restore exact 1.20x after stun clears.
	const int32 TransferSequence[][2] = { { 0, 1 }, { 1, 0 }, { 0, 2 } };
	for (const auto& Pair : TransferSequence)
	{
		const int32 Attacker = Pair[0];
		const int32 Victim = Pair[1];
		Rat[Attacker]->SetActorLocation(FVector(-600.f, -900.f, 95.f), false, nullptr, ETeleportType::TeleportPhysics);
		Rat[Victim]->SetActorLocation(FVector(-500.f, -900.f, 95.f), false, nullptr, ETeleportType::TeleportPhysics);
		for (int32 Other = 0; Other < 3; ++Other)
		{
			if (Other != Attacker && Other != Victim)
			{
				Rat[Other]->SetActorLocation(FVector(600.f, 900.f, 95.f), false, nullptr, ETeleportType::TeleportPhysics);
			}
		}

		if (!TestTrue(TEXT("Plague bite transfers role"), Mode->TryPlagueBite(PC[Attacker])))
		{
			return false;
		}

		// Former plague rat returns immediately to 1.0x; new plague rat is stunned (0 speed) with 1.20x stored.
		TestEqual(TEXT("Former plague rat speed multiplier reset to 1.0x"), Rat[Attacker]->GetSpeedMultiplier(), 1.f, 0.001f);
		TestEqual(TEXT("Former plague rat MaxWalkSpeed reset to base"), Rat[Attacker]->GetCharacterMovement()->MaxWalkSpeed, BaseSpeed, 0.5f);
		TestEqual(TEXT("New plague rat speed multiplier is exact 1.20x (no stacking)"), Rat[Victim]->GetSpeedMultiplier(), 1.20f, 0.001f);
		TestEqual(TEXT("Stunned new plague rat MaxWalkSpeed is 0 during stun"), Rat[Victim]->GetCharacterMovement()->MaxWalkSpeed, 0.f, 0.01f);

		// Wait out stun + cooldown (1.4s).
		for (int32 Frame = 0; Frame < 28; ++Frame)
		{
			Session.TickWorld(0.05f);
		}
		TestFalse(TEXT("Stun cleared after BiteStunDuration"), Mode->IsPlayerStunned(PC[Victim]));
		TestEqual(TEXT("Recovered plague rat MaxWalkSpeed is exact 1.20x"),
			Rat[Victim]->GetCharacterMovement()->MaxWalkSpeed, ExpectedPlagueSpeed, 0.5f);

		for (int32 Idx = 0; Idx < 3; ++Idx)
		{
			if (Idx != Victim)
			{
				TestEqual(TEXT("Every healthy rat stays at exact 1.0x speed"),
					Rat[Idx]->GetCharacterMovement()->MaxWalkSpeed, BaseSpeed, 0.5f);
			}
		}
	}

	// 3. Round end clears speed bonus from all rats so it never persists after the round.
	Mode->FinishCurrentRound();
	Session.TickWorld(0.016f);
	for (int32 Idx = 0; Idx < 3; ++Idx)
	{
		TestEqual(TEXT("Speed multiplier reset to 1.0x after round end"), Rat[Idx]->GetSpeedMultiplier(), 1.f, 0.001f);
		TestEqual(TEXT("MaxWalkSpeed reset to base after round end"), Rat[Idx]->GetCharacterMovement()->MaxWalkSpeed, BaseSpeed, 0.5f);
	}

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FRatRacePlagueInterRoundMeshSyncTest,
	"RatRace.Plague.InterRoundMeshSyncAndModeIsolation",
	PlagueTestFlags)

bool FRatRacePlagueInterRoundMeshSyncTest::RunTest(const FString& Parameters)
{
	auto VerifyRatVisualAndGameplayState = [this](
		FRatRacePlagueTestSession& Session,
		int32 PlayerCount,
		int32 ExpectedPlagueIndex,
		const TCHAR* Context) -> bool
	{
		int32 PlagueMeshCount = 0;
		for (int32 Index = 0; Index < PlayerCount; ++Index)
		{
			ARatRaceCharacter* Rat = Session.GetRat(Index);
			if (!TestNotNull(FString::Printf(TEXT("%s: Rat %d valid"), Context, Index), Rat))
			{
				return false;
			}

			const bool bShouldBePlague = (Index == ExpectedPlagueIndex);
			const FName ExpectedMeshName = bShouldBePlague ? FName(TEXT("SK_Rat_Plague")) : FName(TEXT("SK_Rat"));
			const FName ActualMeshName = GetFNameSafe(Rat->GetMesh()->GetSkeletalMeshAsset());
			if (ActualMeshName == FName(TEXT("SK_Rat_Plague")))
			{
				++PlagueMeshCount;
			}

			TestEqual(FString::Printf(TEXT("%s: Rat %d skeletal mesh matches plague state"), Context, Index),
				ActualMeshName, ExpectedMeshName);
			TestEqual(FString::Printf(TEXT("%s: Rat %d IsPlagueInfected"), Context, Index),
				Rat->IsPlagueInfected(), bShouldBePlague);
			TestEqual(FString::Printf(TEXT("%s: Rat %d aura visibility"), Context, Index),
				Rat->GetPlagueAuraMesh()->IsVisible(), bShouldBePlague);
			TestEqual(FString::Printf(TEXT("%s: Rat %d marker visibility"), Context, Index),
				Rat->GetPlagueMarkerMesh()->IsVisible(), bShouldBePlague);
			TestTrue(FString::Printf(TEXT("%s: Rat %d speed multiplier"), Context, Index),
				FMath::IsNearlyEqual(Rat->GetSpeedMultiplier(), bShouldBePlague ? 1.20f : 1.f, 0.001f));

			const USkeletalMeshComponent* Scarf = Cast<USkeletalMeshComponent>(Rat->GetMesh()->GetChildComponent(0));
			if (TestNotNull(FString::Printf(TEXT("%s: Rat %d scarf valid"), Context, Index), Scarf))
			{
				TestTrue(FString::Printf(TEXT("%s: Rat %d scarf leader pose"), Context, Index),
					Scarf->LeaderPoseComponent.Get() == Rat->GetMesh());
				if (UMaterialInstanceDynamic* ClothMat = Cast<UMaterialInstanceDynamic>(Scarf->GetMaterialByName(TEXT("Scarf | Cloth"))))
				{
					TestEqual(FString::Printf(TEXT("%s: Rat %d scarf color preserved"), Context, Index),
						ClothMat->K2_GetVectorParameterValue(TEXT("Color")),
						UCoopGameInstance::GetDefaultPlayerColor(Index));
				}
			}
			TestNotNull(FString::Printf(TEXT("%s: Rat %d animation instance active"), Context, Index),
				Rat->GetMesh()->GetSingleNodeInstance());
		}

		const int32 ExpectedPlagueCount = (ExpectedPlagueIndex == INDEX_NONE) ? 0 : 1;
		TestEqual(FString::Printf(TEXT("%s: exact number of SK_Rat_Plague meshes"), Context),
			PlagueMeshCount, ExpectedPlagueCount);
		return true;
	};

	// 1. Verify inter-round plague transfer, same-player repeat, bite transfer, and Space rematch across 2, 3, and 4 players.
	for (const int32 PlayerCount : { 2, 3, 4 })
	{
		FRatRacePlagueTestSession Session;
		if (!Session.StartMenuWorld(*this) ||
			!Session.ConfigureLobbyAndLaunchMode(*this, PlayerCount, 1, ARatRacePlagueMode::StaticClass()))
		{
			return false;
		}

		ARatRacePlagueMode* Mode = Cast<ARatRacePlagueMode>(Session.CurrentWorld->GetAuthGameMode());
		if (!TestNotNull(TEXT("Plague Mode valid"), Mode))
		{
			return false;
		}

		// Round 1: P0 infected.
		Mode->SetNextRoundForcedPlaguePlayerIndex(0);
		if (!Session.AdvanceToPhase(*this, Mode, ERatRaceMatchPhase::Playing) ||
			!VerifyRatVisualAndGameplayState(Session, PlayerCount, 0, TEXT("Round1 P0")))
		{
			return false;
		}
		Mode->FinishCurrentRound();
		Session.TickWorld(0.016f);
		if (!VerifyRatVisualAndGameplayState(Session, PlayerCount, INDEX_NONE, TEXT("Round1 End")))
		{
			return false;
		}

		// Round 2: different player (P1) infected — P0 MUST return to SK_Rat!
		Mode->SetNextRoundForcedPlaguePlayerIndex(1);
		if (!Session.AdvanceToPhase(*this, Mode, ERatRaceMatchPhase::Playing) ||
			!VerifyRatVisualAndGameplayState(Session, PlayerCount, 1, TEXT("Round2 P1")))
		{
			return false;
		}

		// Bite transfer during Round 2: P1 bites P0.
		ARatRaceCharacter* Rat0 = Session.GetRat(0);
		ARatRaceCharacter* Rat1 = Session.GetRat(1);
		Rat1->SetActorLocation(FVector(-600.f, -900.f, 95.f), false, nullptr, ETeleportType::TeleportPhysics);
		Rat0->SetActorLocation(FVector(-500.f, -900.f, 95.f), false, nullptr, ETeleportType::TeleportPhysics);
		for (int32 Other = 2; Other < PlayerCount; ++Other)
		{
			Session.GetRat(Other)->SetActorLocation(FVector(600.f, 900.f, 95.f), false, nullptr, ETeleportType::TeleportPhysics);
		}
		if (!TestTrue(TEXT("Round2 bite transfers plague from P1 to P0"), Mode->TryPlagueBite(Session.GetArenaPC(1))) ||
			!VerifyRatVisualAndGameplayState(Session, PlayerCount, 0, TEXT("Round2 AfterBite P0")))
		{
			return false;
		}
		Mode->FinishCurrentRound();
		Session.TickWorld(0.016f);

		// Round 3: same player (P0) selected again.
		Mode->SetNextRoundForcedPlaguePlayerIndex(0);
		if (!Session.AdvanceToPhase(*this, Mode, ERatRaceMatchPhase::Playing) ||
			!VerifyRatVisualAndGameplayState(Session, PlayerCount, 0, TEXT("Round3 Repeat P0")))
		{
			return false;
		}
		Mode->FinishCurrentRound();
		if (!Session.AdvanceToPhase(*this, Mode, ERatRaceMatchPhase::MatchResults) ||
			!VerifyRatVisualAndGameplayState(Session, PlayerCount, INDEX_NONE, TEXT("MatchResults")))
		{
			return false;
		}

		// Rematch (Space): select P1 and confirm P0 is SK_Rat.
		Mode->SetNextRoundForcedPlaguePlayerIndex(1);
		if (!TestTrue(TEXT("Rematch starts cleanly"), Mode->StartNextMatch()) ||
			!Session.AdvanceToPhase(*this, Mode, ERatRaceMatchPhase::Playing) ||
			!VerifyRatVisualAndGameplayState(Session, PlayerCount, 1, TEXT("Rematch P1")))
		{
			return false;
		}
	}

	// 2. Verify zero SK_Rat_Plague meshes in Cat Paws and Tug of War after Plague Rat.
	{
		FRatRacePlagueTestSession Session;
		if (!Session.StartMenuWorld(*this) ||
			!Session.ConfigureLobbyAndLaunchMode(*this, 4, 0, ARatRaceGameMode::StaticClass()))
		{
			return false;
		}
		ARatRaceGameMode* CatPawsMode = Cast<ARatRaceGameMode>(Session.CurrentWorld->GetAuthGameMode());
		if (!TestNotNull(TEXT("Cat Paws mode valid"), CatPawsMode) ||
			!Session.AdvanceToPhase(*this, CatPawsMode, ERatRaceMatchPhase::Playing) ||
			!VerifyRatVisualAndGameplayState(Session, 4, INDEX_NONE, TEXT("CatPaws Isolation")))
		{
			return false;
		}
	}
	{
		FRatRacePlagueTestSession Session;
		if (!Session.StartMenuWorld(*this) ||
			!Session.ConfigureLobbyAndLaunchMode(*this, 4, 2, ARatRaceTugMode::StaticClass()))
		{
			return false;
		}
		ARatRaceGameMode* TugMode = Cast<ARatRaceGameMode>(Session.CurrentWorld->GetAuthGameMode());
		if (!TestNotNull(TEXT("Tug of War mode valid"), TugMode) ||
			!Session.AdvanceToPhase(*this, TugMode, ERatRaceMatchPhase::Playing) ||
			!VerifyRatVisualAndGameplayState(Session, 4, INDEX_NONE, TEXT("TugOfWar Isolation")))
		{
			return false;
		}
	}

	return true;
}

#endif
