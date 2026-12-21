#include "RatRaceGameMode.h"

#include "Components/CapsuleComponent.h"
#include "CoopGameInstance.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GenericPlatform/GenericPlatformInputDeviceMapper.h"
#include "Kismet/GameplayStatics.h"
#include "RatRaceArenaBuilder.h"
#include "RatRaceCatPawsHazard.h"
#include "RatRaceCharacter.h"
#include "RatRaceGamepadRouter.h"
#include "RatRaceHUD.h"
#include "RatRaceMatchScoring.h"
#include "RatRacePlayerController.h"
#include "RatRaceTailComponent.h"
#include "SRatRacePauseMenu.h"

namespace
{
	constexpr float CapsuleFallbackHalfHeight = 90.f;

	const TCHAR* GetPhaseLabel(ERatRaceMatchPhase Phase)
	{
		switch (Phase)
		{
		case ERatRaceMatchPhase::Countdown:
			return TEXT("Starting in");
		case ERatRaceMatchPhase::Playing:
			return TEXT("Time");
		case ERatRaceMatchPhase::RoundResults:
			return TEXT("Round complete");
		case ERatRaceMatchPhase::MatchResults:
			return TEXT("Match complete");
		default:
			return TEXT("");
		}
	}

	FString GetMatchWinnerSummary(const ARatRaceGameMode& GameMode)
	{
		const TArray<int32> Winners = GameMode.GetMatchWinnerPlayerIndices();
		if (Winners.IsEmpty())
		{
			return TEXT("No winner");
		}

		TArray<FString> WinnerNames;
		WinnerNames.Reserve(Winners.Num());
		for (const int32 PlayerIndex : Winners)
		{
			WinnerNames.Add(FString::Printf(TEXT("Player %d"), PlayerIndex + 1));
		}

		return Winners.Num() == 1
			? FString::Printf(TEXT("%s wins"), *WinnerNames[0])
			: FString::Printf(TEXT("%s tie"), *FString::Join(WinnerNames, TEXT(" and ")));
	}
}

ARatRaceGameMode::ARatRaceGameMode()
{
	PrimaryActorTick.bCanEverTick = true;

	DefaultPawnClass = ARatRaceCharacter::StaticClass();
	PlayerControllerClass = ARatRacePlayerController::StaticClass();
	HUDClass = ARatRaceHUD::StaticClass();
	ArenaBuilderClass = ARatRaceArenaBuilder::StaticClass();

	RoundTitle = FText::FromString(TEXT("Cat Paws"));
	RoundRulesText = FText::FromString(TEXT("Dodge the cat paws and survive until the timer ends. Surviving rats earn 1 point."));
	ControlsHintText = FText::FromString(TEXT("Move: Left Stick / WASD  |  Jump: A / Space  |  Grab Tail: RT / E  |  Pause: Start / Esc"));

	SpawnPoints = {
		FVector(-450.f, -650.f, 0.f),
		FVector(-450.f, 650.f, 0.f),
		FVector(450.f, -650.f, 0.f),
		FVector(450.f, 650.f, 0.f),
	};

	PlayerColors = {
		UCoopGameInstance::GetDefaultPlayerColor(0),
		UCoopGameInstance::GetDefaultPlayerColor(1),
		UCoopGameInstance::GetDefaultPlayerColor(2),
		UCoopGameInstance::GetDefaultPlayerColor(3),
	};
}

void ARatRaceGameMode::BeginPlay()
{
	Super::BeginPlay();

	EnsureArena();

	UWorld* World = GetWorld();
	if (UGameViewportClient* Viewport = World->GetGameViewport())
	{
		// One shared view: only player 0's view target is rendered, full screen.
		Viewport->SetForceDisableSplitscreen(true);
		// Ensure input is not left suppressed if traveling from a UIOnly main menu map.
		Viewport->SetIgnoreInput(false);
	}

	UGameInstance* GameInstance = GetGameInstance();
	const UCoopGameInstance* CoopGameInstance = Cast<UCoopGameInstance>(GameInstance);
	const bool bFromConfirmedLobby = CoopGameInstance && CoopGameInstance->HasConfirmedLobbyRoster();
	ActivePlayerCount = ResolveTargetPlayerCount();

	// When launching L_RatRace directly in the editor without a lobby, auto-fill up to NumLocalPlayers
	// so solo testing still has a full debug match. When arriving from a confirmed lobby, preserve the
	// exact agreed roster and never auto-create extra players beyond it.
	const int32 ExistingLocalPlayers = GameInstance ? GameInstance->GetNumLocalPlayers() : 0;
	if (!bFromConfirmedLobby && ExistingLocalPlayers < ActivePlayerCount)
	{
		for (int32 ControllerId = 1; ControllerId < ActivePlayerCount; ++ControllerId)
		{
			const bool bHasLocalPlayer = GameInstance && GameInstance->FindLocalPlayerFromControllerId(ControllerId) != nullptr;
			if (!bHasLocalPlayer && !UGameplayStatics::GetPlayerControllerFromID(World, ControllerId))
			{
				if (!UGameplayStatics::CreatePlayer(World, ControllerId, true))
				{
					UE_LOG(LogTemp, Warning, TEXT("RatRace: failed to create local player %d"), ControllerId);
				}
			}
		}
	}

	AssignGamepadsToPlayers();
	DeviceConnectionHandle = IPlatformInputDeviceMapper::Get().GetOnInputDeviceConnectionChange().AddUObject(
		this, &ARatRaceGameMode::HandleInputDeviceConnectionChange);

	// Deliver pads of players 1..N to the game regardless of Slate's per-user focus.
	if (FSlateApplication::IsInitialized())
	{
		GamepadRouter = MakeShared<FRatRaceGamepadRouter>(World->GetGameViewport(), bShowGamepadAssignment);
		FSlateApplication::Get().RegisterInputPreProcessor(GamepadRouter);
	}

	World->GetTimerManager().SetTimerForNextTick(
		FTimerDelegate::CreateUObject(this, &ARatRaceGameMode::StartMatch));
}

void ARatRaceGameMode::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	CleanupArenaInputAndSession();
	Super::EndPlay(EndPlayReason);
}

void ARatRaceGameMode::HandleInputDeviceConnectionChange(EInputDeviceConnectionState NewState, FPlatformUserId UserId, FInputDeviceId DeviceId)
{
	// Fired from inside the input device's own update; remap on the next tick instead.
	bGamepadAssignmentDirty = true;
}

void ARatRaceGameMode::AssignGamepadsToPlayers()
{
	bGamepadAssignmentDirty = false;

	if (UCoopGameInstance* CoopGameInstance = Cast<UCoopGameInstance>(GetGameInstance()))
	{
		CoopGameInstance->AssignGamepadsToLocalPlayers(bShowGamepadAssignment);
		return;
	}

	// Fallback when running under a plain UGameInstance (e.g. unit test worlds).
	IPlatformInputDeviceMapper& DeviceMapper = IPlatformInputDeviceMapper::Get();
	const TArray<ULocalPlayer*>& LocalPlayers = GetGameInstance()->GetLocalPlayers();

	TArray<FInputDeviceId> Gamepads;
	DeviceMapper.GetAllConnectedInputDevices(Gamepads);
	Gamepads.Remove(DeviceMapper.GetDefaultInputDevice()); // keyboard & mouse
	Gamepads.Sort([](const FInputDeviceId& A, const FInputDeviceId& B) { return A.GetId() < B.GetId(); });

	FString Summary = FString::Printf(TEXT("RatRace: %d gamepad(s), %d player(s)"), Gamepads.Num(), LocalPlayers.Num());
	for (int32 i = 0; i < Gamepads.Num(); ++i)
	{
		if (!LocalPlayers.IsValidIndex(i))
		{
			Summary += FString::Printf(TEXT("\n  device %d -> no free player"), Gamepads[i].GetId());
			continue;
		}

		const FPlatformUserId TargetUser = LocalPlayers[i]->GetPlatformUserId();
		const FPlatformUserId CurrentUser = DeviceMapper.GetUserForInputDevice(Gamepads[i]);
		if (CurrentUser != TargetUser)
		{
			DeviceMapper.Internal_ChangeInputDeviceUserMapping(Gamepads[i], TargetUser, CurrentUser);
		}
		Summary += FString::Printf(TEXT("\n  device %d -> player %d (user %d, was %d)"),
			Gamepads[i].GetId(), i, TargetUser.GetInternalId(), CurrentUser.GetInternalId());
	}

	UE_LOG(LogTemp, Log, TEXT("%s"), *Summary);
	if (bShowGamepadAssignment && GEngine)
	{
		GEngine->AddOnScreenDebugMessage(-1, 8.f, FColor::Cyan, Summary);
	}
}

void ARatRaceGameMode::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	if (bReturningToMainMenu)
	{
		return;
	}

	if (bGamepadAssignmentDirty)
	{
		AssignGamepadsToPlayers();
	}

	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		APlayerController* PC = It->Get();
		APawn* Pawn = PC ? PC->GetPawn() : nullptr;
		if (!Pawn || IsPlayerEliminated(PC) || Pawn->GetActorLocation().Z >= RespawnZ)
		{
			continue;
		}

		const FTransform Spawn = GetSpawnTransform(GetPlayerIndex(PC));
		Pawn->TeleportTo(Spawn.GetLocation(), Spawn.Rotator(), false, true);
		if (ACharacter* Character = Cast<ACharacter>(Pawn))
		{
			Character->GetCharacterMovement()->StopMovementImmediately();
		}
	}
}

void ARatRaceGameMode::RestartPlayer(AController* NewPlayer)
{
	if (!NewPlayer || NewPlayer->IsPendingKillPending())
	{
		return;
	}

	// The first player is spawned before BeginPlay, so the arena may not exist yet.
	EnsureArena();

	// No PlayerStarts on an empty level: place players at fixed corner spots instead.
	const int32 PlayerIndex = GetPlayerIndex(NewPlayer);
	RestartPlayerAtTransform(NewPlayer, GetSpawnTransform(PlayerIndex));

	if (ARatRaceCharacter* Character = Cast<ARatRaceCharacter>(NewPlayer->GetPawn()))
	{
		if (PlayerColors.Num() > 0)
		{
			Character->SetPlayerColor(PlayerColors[PlayerIndex % PlayerColors.Num()]);
		}
	}
}

ACameraActor* ARatRaceGameMode::GetArenaCamera()
{
	ARatRaceArenaBuilder* Builder = EnsureArena();
	return Builder ? Builder->GetArenaCamera() : nullptr;
}

void ARatRaceGameMode::StartMatch()
{
	if (bReturningToMainMenu)
	{
		return;
	}

	ClearPauseState();
	OnMatchReset();
	EndRoundGameplay();
	GetWorldTimerManager().ClearTimer(PhaseTimerHandle);
	GetWorldTimerManager().ClearTimer(RoundTimerHandle);

	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		if (ARatRacePlayerController* RatPC = Cast<ARatRacePlayerController>(It->Get()))
		{
			RatPC->RestoreGameplayInputMode();
		}
	}

	ActivePlayerCount = ResolveTargetPlayerCount();
	PlayerScores.Init(0, ActivePlayerCount);
	CurrentRound = 1;

	// Random Match: this arena is one round of a longer match, so continue from the shared state.
	if (const UCoopGameInstance* RotationGameInstance = GetActiveRotationGameInstance())
	{
		const FRatRaceRotationMatchState& Rotation = RotationGameInstance->GetRandomMatchState();
		for (int32 PlayerIndex = 0; PlayerIndex < FMath::Min(ActivePlayerCount, Rotation.Scores.Num()); ++PlayerIndex)
		{
			PlayerScores[PlayerIndex] = Rotation.Scores[PlayerIndex];
		}
		CurrentRound = Rotation.CurrentRound;
	}

	StartRoundCountdown();
}

void ARatRaceGameMode::StartRoundCountdown()
{
	MatchPhase = ERatRaceMatchPhase::Countdown;
	SetPlayersCanMove(false);
	ResetPlayersForRound();

	if (CountdownDuration <= 0.f)
	{
		StartRound();
		return;
	}

	GetWorldTimerManager().SetTimer(
		PhaseTimerHandle,
		this,
		&ARatRaceGameMode::StartRound,
		CountdownDuration,
		false);
}

void ARatRaceGameMode::StartRound()
{
	if (MatchPhase != ERatRaceMatchPhase::Countdown)
	{
		return;
	}

	MatchPhase = ERatRaceMatchPhase::Playing;
	SetPlayersCanMove(true);
	if (!BeginRoundGameplay())
	{
		FinishCurrentRound();
		return;
	}

	GetWorldTimerManager().SetTimer(
		RoundTimerHandle,
		this,
		&ARatRaceGameMode::FinishCurrentRound,
		RoundDuration,
		false);
}

void ARatRaceGameMode::FinishCurrentRound()
{
	if (MatchPhase != ERatRaceMatchPhase::Playing)
	{
		return;
	}

	GetWorldTimerManager().ClearTimer(RoundTimerHandle);
	EndRoundGameplay();
	OnBeforeAwardRoundPoints();
	AwardRoundPoints();
	if (UCoopGameInstance* RotationGameInstance = GetActiveRotationGameInstance())
	{
		// Guarded by the Playing phase above and by the commit itself, so points are recorded once per round.
		RotationGameInstance->CommitRandomMatchRoundScores(CurrentRound, PlayerScores);
	}
	MatchPhase = ERatRaceMatchPhase::RoundResults;
	SetPlayersCanMove(false);

	if (ResultsDuration <= 0.f)
	{
		ContinueAfterRoundResults();
		return;
	}

	GetWorldTimerManager().SetTimer(
		PhaseTimerHandle,
		this,
		&ARatRaceGameMode::ContinueAfterRoundResults,
		ResultsDuration,
		false);
}

void ARatRaceGameMode::ContinueAfterRoundResults()
{
	if (MatchPhase != ERatRaceMatchPhase::RoundResults)
	{
		return;
	}

	if (UCoopGameInstance* RotationGameInstance = GetActiveRotationGameInstance())
	{
		if (CurrentRound < RotationGameInstance->GetRandomMatchState().TotalRounds)
		{
			if (TravelToRotationMap(*RotationGameInstance, /*bRestart=*/false))
			{
				return;
			}
			UE_LOG(LogTemp, Warning, TEXT("RatRace: could not travel to the next Random Match arena; showing match results."));
		}
		else
		{
			RotationGameInstance->FinishRandomMatchState();
		}

		MatchPhase = ERatRaceMatchPhase::MatchResults;
		SetPlayersCanMove(false);
		return;
	}

	if (CurrentRound < FMath::Max(1, NumRounds))
	{
		++CurrentRound;
		StartRoundCountdown();
		return;
	}

	MatchPhase = ERatRaceMatchPhase::MatchResults;
	SetPlayersCanMove(false);
}

bool ARatRaceGameMode::StartNextMatch()
{
	if (MatchPhase != ERatRaceMatchPhase::MatchResults || bReturningToMainMenu || bMatchPaused)
	{
		return false;
	}

	if (UCoopGameInstance* RotationGameInstance = GetActiveRotationGameInstance())
	{
		return TravelToRotationMap(*RotationGameInstance, /*bRestart=*/true);
	}

	StartMatch();
	return true;
}

bool ARatRaceGameMode::ReturnToMainMenu()
{
	if (MatchPhase != ERatRaceMatchPhase::MatchResults || bReturningToMainMenu || bMatchPaused)
	{
		return false;
	}

	const FString TrimmedMapPath = MainMenuMapPath.TrimStartAndEnd();
	return ExecuteReturnToMainMenu(TrimmedMapPath);
}

bool ARatRaceGameMode::OpenPauseMenu()
{
	if (bReturningToMainMenu || MatchPhase == ERatRaceMatchPhase::MatchResults)
	{
		return false;
	}

	if (bMatchPaused)
	{
		return true;
	}

	UWorld* World = GetWorld();
	if (!World)
	{
		return false;
	}

	bMatchPaused = true;
	bPauseConfirmExit = false;

	for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
	{
		if (APlayerController* PC = It->Get())
		{
			if (ARatRaceCharacter* Rat = Cast<ARatRaceCharacter>(PC->GetPawn()))
			{
				Rat->StopJumping();
				if (URatRaceTailComponent* Tail = Rat->GetTail())
				{
					Tail->Release();
				}
			}
		}
	}

	UGameplayStatics::SetGamePaused(World, true);
	SyncPrimaryHudAndPauseFocus();
	return true;
}

bool ARatRaceGameMode::ResumeMatch()
{
	if (!bMatchPaused || bReturningToMainMenu)
	{
		return false;
	}

	ClearPauseState();

	if (UWorld* World = GetWorld())
	{
		for (TActorIterator<ARatRaceHUD> It(World); It; ++It)
		{
			if (ARatRaceHUD* RatHud = *It)
			{
				RatHud->RefreshHudState();
			}
		}

		for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
		{
			if (ARatRacePlayerController* RatPC = Cast<ARatRacePlayerController>(It->Get()))
			{
				RatPC->RestoreGameplayInputMode();
			}
		}
	}

	return true;
}

bool ARatRaceGameMode::TogglePauseMenu()
{
	if (bReturningToMainMenu || MatchPhase == ERatRaceMatchPhase::MatchResults)
	{
		return false;
	}

	if (bMatchPaused)
	{
		if (bPauseConfirmExit)
		{
			CancelExitToMainMenuConfirmation();
			return true;
		}
		return ResumeMatch();
	}

	return OpenPauseMenu();
}

void ARatRaceGameMode::RequestExitToMainMenuConfirmation()
{
	if (!bMatchPaused || bReturningToMainMenu)
	{
		return;
	}

	bPauseConfirmExit = true;
	SyncPrimaryHudAndPauseFocus();
}

void ARatRaceGameMode::CancelExitToMainMenuConfirmation()
{
	if (!bMatchPaused || bReturningToMainMenu)
	{
		return;
	}

	bPauseConfirmExit = false;
	SyncPrimaryHudAndPauseFocus();
}

bool ARatRaceGameMode::ConfirmExitMatchToMainMenu()
{
	if (!bMatchPaused || bReturningToMainMenu)
	{
		return false;
	}

	const FString TrimmedMapPath = MainMenuMapPath.TrimStartAndEnd();
	return ExecuteReturnToMainMenu(TrimmedMapPath);
}

bool ARatRaceGameMode::ExecuteReturnToMainMenu(const FString& TrimmedMapPath)
{
	UWorld* World = GetWorld();
	if (!World || !GEngine || !UCoopGameInstance::IsValidMapPackagePath(TrimmedMapPath))
	{
		UE_LOG(
			LogTemp,
			Warning,
			TEXT("RatRace: ReturnToMainMenu rejected invalid or unavailable map path '%s'"),
			*TrimmedMapPath);
		return false;
	}

	UE_LOG(LogTemp, Log, TEXT("RatRace: Returning to main menu '%s'"), *TrimmedMapPath);
	PrepareForMainMenuReturn();

	if (UCoopGameInstance* CoopGameInstance = Cast<UCoopGameInstance>(GetGameInstance()))
	{
		if (!CoopGameInstance->ReturnToMainMenu(this, TrimmedMapPath))
		{
			bReturningToMainMenu = false;
			return false;
		}
		return true;
	}

	if (UGameInstance* GameInstance = GetGameInstance())
	{
		for (int32 Index = GameInstance->GetNumLocalPlayers() - 1; Index >= 1; --Index)
		{
			const TArray<ULocalPlayer*>& Players = GameInstance->GetLocalPlayers();
			if (Players.IsValidIndex(Index) && Players[Index])
			{
				GameInstance->RemoveLocalPlayer(Players[Index]);
			}
		}
	}

	if (APlayerController* PrimaryPC = World->GetFirstPlayerController())
	{
		PrimaryPC->ResetIgnoreMoveInput();
		PrimaryPC->SetShowMouseCursor(true);
		FInputModeUIOnly UIOnlyMode;
		UIOnlyMode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
		PrimaryPC->SetInputMode(UIOnlyMode);
	}

	if (UGameViewportClient* Viewport = World->GetGameViewport())
	{
		Viewport->SetIgnoreInput(true);
		Viewport->SetMouseLockMode(EMouseLockMode::DoNotLock);
		Viewport->SetMouseCaptureMode(EMouseCaptureMode::NoCapture);
	}

	UGameplayStatics::OpenLevel(this, FName(*TrimmedMapPath), true);
	return true;
}

void ARatRaceGameMode::PrepareForMainMenuReturn()
{
	ClearPauseState();
	bReturningToMainMenu = true;
	CleanupArenaInputAndSession();
	CleanupArenaControllersAndHud();
}

void ARatRaceGameMode::MarkPlayerEliminatedWithoutEndingRound(AController* Controller)
{
	if (!Controller || IsPlayerEliminated(Controller))
	{
		return;
	}

	APawn* Pawn = Controller->GetPawn();
	if (!Pawn)
	{
		return;
	}

	EliminatedPlayers.Add(TWeakObjectPtr<AController>(Controller));
	if (ARatRaceCharacter* Rat = Cast<ARatRaceCharacter>(Pawn))
	{
		if (URatRaceTailComponent* Tail = Rat->GetTail())
		{
			Tail->Release();
		}
	}
	Pawn->SetActorEnableCollision(false);
	Pawn->SetActorHiddenInGame(true);

	if (ACharacter* Character = Cast<ACharacter>(Pawn))
	{
		Character->StopJumping();
		if (UCharacterMovementComponent* Movement = Character->GetCharacterMovement())
		{
			Movement->StopMovementImmediately();
			Movement->DisableMovement();
		}
	}
}

void ARatRaceGameMode::EliminatePlayerForRound(AController* Controller)
{
	if (MatchPhase != ERatRaceMatchPhase::Playing || !Controller || IsPlayerEliminated(Controller))
	{
		return;
	}

	if (!Controller->GetPawn())
	{
		return;
	}

	MarkPlayerEliminatedWithoutEndingRound(Controller);

	if (GetAlivePlayerCount() <= 1)
	{
		FinishCurrentRound();
	}
}

bool ARatRaceGameMode::IsPlayerEliminated(const AController* Controller) const
{
	return Controller && EliminatedPlayers.Contains(TWeakObjectPtr<AController>(const_cast<AController*>(Controller)));
}

int32 ARatRaceGameMode::GetAlivePlayerCount() const
{
	int32 AliveCount = 0;
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		APlayerController* PC = It->Get();
		if (PC && PC->GetPawn() && !IsPlayerEliminated(PC))
		{
			++AliveCount;
		}
	}
	return AliveCount;
}

int32 ARatRaceGameMode::GetPlayerScore(int32 PlayerIndex) const
{
	return PlayerScores.IsValidIndex(PlayerIndex) ? PlayerScores[PlayerIndex] : 0;
}

FLinearColor ARatRaceGameMode::GetPlayerColor(int32 PlayerIndex) const
{
	if (PlayerColors.Num() == 0)
	{
		return FLinearColor::White;
	}
	const int32 SafeIndex = FMath::Max(0, PlayerIndex);
	return PlayerColors[SafeIndex % PlayerColors.Num()];
}

bool ARatRaceGameMode::IsPlayerIndexEliminated(int32 PlayerIndex) const
{
	const UWorld* World = GetWorld();
	if (!World || PlayerIndex < 0)
	{
		return false;
	}

	for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
	{
		APlayerController* PC = It->Get();
		if (PC && GetPlayerIndex(PC) == PlayerIndex)
		{
			return IsPlayerEliminated(PC);
		}
	}

	return false;
}

TArray<int32> ARatRaceGameMode::GetMatchWinnerPlayerIndices() const
{
	return RatRaceMatchScoring::FindWinners(PlayerScores);
}

FRatRaceMatchHudState ARatRaceGameMode::BuildMatchHudState() const
{
	FRatRaceMatchHudState State;
	State.bVisible = bShowMatchStatus;
	State.Phase = MatchPhase;
	State.PhaseLabel = GetPhaseLabel(MatchPhase);
	State.CurrentRound = CurrentRound;
	State.TotalRounds = GetTotalRounds();
	State.TimeRemainingSeconds = GetPhaseTimeRemaining();
	State.DisplaySeconds = FMath::Max(0, FMath::CeilToInt(State.TimeRemainingSeconds));
	State.ActivePlayerCount = FMath::Max(0, ActivePlayerCount);
	State.AlivePlayerCount = GetAlivePlayerCount();
	State.RoundTitle = RoundTitle;
	State.RoundRules = RoundRulesText;
	State.ControlsHint = ControlsHintText;
	if (GetActiveRotationGameInstance())
	{
		State.MatchModeLabel = TEXT("Random Match");
	}
	State.bShowRulesOverlay = MatchPhase == ERatRaceMatchPhase::Countdown;
	State.bShowRoundResultsOverlay = MatchPhase == ERatRaceMatchPhase::RoundResults;
	State.bShowMatchResultsOverlay = MatchPhase == ERatRaceMatchPhase::MatchResults;
	State.bShowCenterOverlay = State.bShowRulesOverlay || State.bShowRoundResultsOverlay || State.bShowMatchResultsOverlay;

	TArray<int32> MatchWinners;
	if (MatchPhase == ERatRaceMatchPhase::RoundResults)
	{
		State.OutcomeSummary = BuildRoundResultsSummary();
		if (!State.MatchModeLabel.IsEmpty())
		{
			State.OutcomeSummary += TEXT("\n") + BuildScoreTotalsLine();
		}
	}
	else if (MatchPhase == ERatRaceMatchPhase::MatchResults)
	{
		MatchWinners = GetMatchWinnerPlayerIndices();
		State.OutcomeSummary = GetMatchWinnerSummary(*this);
		State.RematchHint = FText::FromString(TEXT("Press A or Space to play again"));
		State.ReturnToMenuHint = FText::FromString(TEXT("Press B, M, or Esc for Main Menu"));
	}

	State.Players.Reserve(State.ActivePlayerCount);
	for (int32 PlayerIndex = 0; PlayerIndex < State.ActivePlayerCount; ++PlayerIndex)
	{
		FRatRacePlayerHudInfo PlayerInfo;
		PlayerInfo.PlayerIndex = PlayerIndex;
		PlayerInfo.Label = FString::Printf(TEXT("P%d"), PlayerIndex + 1);
		PlayerInfo.Color = GetPlayerColor(PlayerIndex);
		PlayerInfo.Score = GetPlayerScore(PlayerIndex);
		PlayerInfo.bIsEliminated = IsPlayerIndexEliminated(PlayerIndex);
		PlayerInfo.bIsMatchWinner = (MatchPhase == ERatRaceMatchPhase::MatchResults) && MatchWinners.Contains(PlayerIndex);
		State.Players.Add(MoveTemp(PlayerInfo));
	}

	PopulateModeHudState(State);
	return State;
}

FString ARatRaceGameMode::BuildRoundResultsSummary() const
{
	const int32 AliveCount = GetAlivePlayerCount();
	return AliveCount > 0
		? FString::Printf(TEXT("%d %s survived (+1 pt)"), AliveCount, AliveCount == 1 ? TEXT("rat") : TEXT("rats"))
		: TEXT("No survivors");
}

bool ARatRaceGameMode::BeginRoundGameplay()
{
	return StartCatPawsHazards();
}

void ARatRaceGameMode::EndRoundGameplay()
{
	StopCatPawsHazards();
}

void ARatRaceGameMode::AwardRoundPoints()
{
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		APlayerController* PC = It->Get();
		if (!PC || !PC->GetPawn() || IsPlayerEliminated(PC))
		{
			continue;
		}

		const int32 PlayerIndex = GetPlayerIndex(PC);
		if (PlayerIndex >= PlayerScores.Num())
		{
			PlayerScores.SetNum(PlayerIndex + 1);
		}
		++PlayerScores[PlayerIndex];
	}
}

float ARatRaceGameMode::GetPhaseTimeRemaining() const
{
	const FTimerHandle& ActiveTimer = MatchPhase == ERatRaceMatchPhase::Playing
		? RoundTimerHandle
		: PhaseTimerHandle;
	return FMath::Max(0.f, GetWorldTimerManager().GetTimerRemaining(ActiveTimer));
}

void ARatRaceGameMode::SetPlayersCanMove(bool bCanMove)
{
	const bool bShouldLockMovement = !bCanMove;
	if (bMatchMovementLockApplied == bShouldLockMovement)
	{
		return;
	}

	bMatchMovementLockApplied = bShouldLockMovement;
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		if (APlayerController* PC = It->Get())
		{
			PC->SetIgnoreMoveInput(bShouldLockMovement);
			if (bShouldLockMovement)
			{
				if (ARatRaceCharacter* Rat = Cast<ARatRaceCharacter>(PC->GetPawn()))
				{
					if (URatRaceTailComponent* Tail = Rat->GetTail())
					{
						Tail->Release();
					}
				}
			}
		}
	}
}

void ARatRaceGameMode::ResetPlayersForRound()
{
	EliminatedPlayers.Reset();

	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		APlayerController* PC = It->Get();
		APawn* Pawn = PC ? PC->GetPawn() : nullptr;
		if (!Pawn)
		{
			continue;
		}

		Pawn->SetActorHiddenInGame(false);
		Pawn->SetActorEnableCollision(true);
		if (ARatRaceCharacter* Rat = Cast<ARatRaceCharacter>(Pawn))
		{
			if (URatRaceTailComponent* Tail = Rat->GetTail())
			{
				Tail->Release();
			}
		}
		if (ACharacter* Character = Cast<ACharacter>(Pawn))
		{
			Character->StopJumping();
			if (UCharacterMovementComponent* Movement = Character->GetCharacterMovement())
			{
				Movement->SetMovementMode(MOVE_Walking);
				Movement->StopMovementImmediately();
			}
		}

		const FTransform Spawn = GetSpawnTransform(GetPlayerIndex(PC));
		Pawn->TeleportTo(Spawn.GetLocation(), Spawn.Rotator(), false, true);
	}
}

bool ARatRaceGameMode::StartCatPawsHazards()
{
	StopCatPawsHazards();

	ARatRaceArenaBuilder* ArenaBuilder = EnsureArena();
	if (!ArenaBuilder)
	{
		UE_LOG(LogTemp, Error, TEXT("Cat Paws: arena builder is unavailable."));
		return false;
	}

	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	CatPawsHazard = GetWorld()->SpawnActor<ARatRaceCatPawsHazard>(
		ARatRaceCatPawsHazard::StaticClass(),
		FTransform::Identity,
		Params);

	if (!CatPawsHazard || !CatPawsHazard->StartHazards(
		ArenaBuilder->GetActorLocation(),
		ArenaBuilder->GetFloorSize(),
		ArenaBuilder->GetMaxSurfaceHeight(),
		RoundDuration))
	{
		UE_LOG(LogTemp, Error, TEXT("Cat Paws: failed to start hazard actor."));
		StopCatPawsHazards();
		return false;
	}

	return true;
}

void ARatRaceGameMode::StopCatPawsHazards()
{
	if (CatPawsHazard)
	{
		CatPawsHazard->StopHazards();
		CatPawsHazard->Destroy();
		CatPawsHazard = nullptr;
	}
}

void ARatRaceGameMode::CleanupArenaInputAndSession()
{
	ClearPauseState();
	OnMatchReset();
	EndRoundGameplay();
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(PhaseTimerHandle);
		World->GetTimerManager().ClearTimer(RoundTimerHandle);
	}

	if (DeviceConnectionHandle.IsValid())
	{
		IPlatformInputDeviceMapper::Get().GetOnInputDeviceConnectionChange().Remove(DeviceConnectionHandle);
		DeviceConnectionHandle.Reset();
	}
	bGamepadAssignmentDirty = false;

	if (GamepadRouter.IsValid())
	{
		if (FSlateApplication::IsInitialized())
		{
			FSlateApplication::Get().UnregisterInputPreProcessor(GamepadRouter);
		}
		GamepadRouter.Reset();
	}

	bMatchMovementLockApplied = false;
}

void ARatRaceGameMode::CleanupArenaControllersAndHud()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	for (TActorIterator<ARatRaceHUD> It(World); It; ++It)
	{
		if (ARatRaceHUD* RatHud = *It)
		{
			RatHud->PrepareForMainMenuReturn();
		}
	}

	for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
	{
		if (ARatRacePlayerController* RatPC = Cast<ARatRacePlayerController>(It->Get()))
		{
			RatPC->PrepareForMainMenuReturn();
		}
		else if (APlayerController* PC = It->Get())
		{
			PC->ResetIgnoreMoveInput();
		}
	}
}

void ARatRaceGameMode::ClearPauseState()
{
	bMatchPaused = false;
	bPauseConfirmExit = false;
	if (UWorld* World = GetWorld())
	{
		if (UGameplayStatics::IsGamePaused(World))
		{
			UGameplayStatics::SetGamePaused(World, false);
		}
	}
}

void ARatRaceGameMode::SyncPrimaryHudAndPauseFocus()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	TSharedPtr<SWidget> PauseWidget;
	for (TActorIterator<ARatRaceHUD> It(World); It; ++It)
	{
		if (ARatRaceHUD* RatHud = *It)
		{
			RatHud->RefreshHudState();
			if (!PauseWidget.IsValid() && RatHud->GetPauseMenuWidget().IsValid())
			{
				PauseWidget = RatHud->GetPauseMenuWidget();
			}
		}
	}

	if (ARatRacePlayerController* PrimaryPC = Cast<ARatRacePlayerController>(World->GetFirstPlayerController()))
	{
		PrimaryPC->SetPauseMenuInputMode(PauseWidget);
	}
}

ARatRaceArenaBuilder* ARatRaceGameMode::EnsureArena()
{
	if (Arena)
	{
		return Arena;
	}

	UWorld* World = GetWorld();

	// Reuse a builder placed in the level by hand, otherwise spawn one.
	for (TActorIterator<ARatRaceArenaBuilder> It(World); It; ++It)
	{
		Arena = *It;
		break;
	}

	if (!Arena && ArenaBuilderClass)
	{
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		Arena = World->SpawnActor<ARatRaceArenaBuilder>(ArenaBuilderClass, FTransform::Identity, Params);
	}

	if (Arena)
	{
		ConfigureArenaBuilder(Arena);
		Arena->BuildArena();
	}
	return Arena;
}

int32 ARatRaceGameMode::ResolveTargetPlayerCount() const
{
	const int32 DefaultCount = FMath::Clamp(NumLocalPlayers, 2, 4);
	if (const UCoopGameInstance* CoopGameInstance = Cast<UCoopGameInstance>(GetGameInstance()))
	{
		return CoopGameInstance->ResolveArenaPlayerCount(DefaultCount);
	}

	if (const UGameInstance* GameInstance = GetGameInstance())
	{
		const int32 ExistingPlayers = GameInstance->GetNumLocalPlayers();
		if (ExistingPlayers >= 2)
		{
			return FMath::Clamp(ExistingPlayers, 2, 4);
		}
	}

	return DefaultCount;
}

int32 ARatRaceGameMode::GetPlayerIndex(const AController* Controller) const
{
	const APlayerController* PC = Cast<APlayerController>(Controller);
	const ULocalPlayer* LocalPlayer = PC ? PC->GetLocalPlayer() : nullptr;
	return LocalPlayer ? FMath::Max(LocalPlayer->GetLocalPlayerIndex(), 0) : 0;
}

FTransform ARatRaceGameMode::GetSpawnTransform(int32 PlayerIndex) const
{
	FVector Location = SpawnPoints.Num() > 0 ? SpawnPoints[PlayerIndex % SpawnPoints.Num()] : FVector::ZeroVector;

	// Spawn points are at foot level; lift by the capsule so the pawn doesn't start inside the floor.
	float HalfHeight = CapsuleFallbackHalfHeight;
	if (const ACharacter* PawnCDO = Cast<ACharacter>(DefaultPawnClass.GetDefaultObject()))
	{
		HalfHeight = PawnCDO->GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight();
	}
	Location.Z += HalfHeight + 5.f;

	// Face the arena center.
	const FVector ToCenter = FVector(-Location.X, -Location.Y, 0.f);
	const FRotator Rotation = ToCenter.IsNearlyZero() ? FRotator::ZeroRotator : ToCenter.Rotation();
	return FTransform(Rotation, Location);
}

int32 ARatRaceGameMode::GetTotalRounds() const
{
	if (const UCoopGameInstance* RotationGameInstance = GetActiveRotationGameInstance())
	{
		return FMath::Max(1, RotationGameInstance->GetRandomMatchState().TotalRounds);
	}

	return FMath::Max(1, NumRounds);
}

FName ARatRaceGameMode::GetMiniGameId() const
{
	return RatRaceMiniGames::CatPawsId();
}

UCoopGameInstance* ARatRaceGameMode::GetActiveRotationGameInstance() const
{
	UCoopGameInstance* CoopGameInstance = Cast<UCoopGameInstance>(GetGameInstance());
	if (!CoopGameInstance || !CoopGameInstance->IsRandomMatchActive())
	{
		return nullptr;
	}

	const FRatRaceRotationMatchState& Rotation = CoopGameInstance->GetRandomMatchState();
	return Rotation.CurrentGameId == GetMiniGameId() ? CoopGameInstance : nullptr;
}

bool ARatRaceGameMode::TravelToRotationMap(UCoopGameInstance& GameInstance, bool bRestart)
{
	if (bReturningToMainMenu)
	{
		return false;
	}

	const bool bTraveled = bRestart
		? GameInstance.RestartRandomMatch(this)
		: GameInstance.AdvanceRandomMatchRound(this, CurrentRound);
	if (!bTraveled)
	{
		return false;
	}

	bReturningToMainMenu = true;
	CleanupArenaInputAndSession();
	CleanupArenaControllersAndHud();
	return true;
}

FString ARatRaceGameMode::BuildScoreTotalsLine() const
{
	TArray<FString> Parts;
	Parts.Reserve(ActivePlayerCount);
	for (int32 PlayerIndex = 0; PlayerIndex < ActivePlayerCount; ++PlayerIndex)
	{
		Parts.Add(FString::Printf(TEXT("P%d: %d"), PlayerIndex + 1, GetPlayerScore(PlayerIndex)));
	}
	return TEXT("Scores: ") + FString::Join(Parts, TEXT("  |  "));
}
