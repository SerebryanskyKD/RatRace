#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "RatRaceGameMode.generated.h"

class ACameraActor;
class ARatRaceArenaBuilder;
class ARatRaceCatPawsHazard;
class ARatRacePlayerController;
class UCoopGameInstance;

UENUM(BlueprintType)
enum class ERatRaceMatchPhase : uint8
{
	Countdown,
	Playing,
	RoundResults,
	MatchResults
};

USTRUCT(BlueprintType)
struct RATRACE_API FRatRacePlayerHudInfo
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "RatRace|HUD")
	int32 PlayerIndex = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RatRace|HUD")
	FString Label;

	UPROPERTY(BlueprintReadOnly, Category = "RatRace|HUD")
	FLinearColor Color = FLinearColor::White;

	UPROPERTY(BlueprintReadOnly, Category = "RatRace|HUD")
	int32 Score = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RatRace|HUD")
	bool bIsEliminated = false;

	UPROPERTY(BlueprintReadOnly, Category = "RatRace|HUD")
	bool bIsMatchWinner = false;

	UPROPERTY(BlueprintReadOnly, Category = "RatRace|HUD")
	bool bIsPlague = false;

	UPROPERTY(BlueprintReadOnly, Category = "RatRace|HUD")
	bool bIsStunned = false;

	FString QtePrompt;
	FVector QteWorldLocation = FVector::ZeroVector;
	FLinearColor QtePromptColor = FLinearColor::White;
	float QteWindowFraction = 0.f;
	int32 TugPlatformSection = 0;
};

USTRUCT(BlueprintType)
struct RATRACE_API FRatRaceMatchHudState
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "RatRace|HUD")
	bool bVisible = true;

	UPROPERTY(BlueprintReadOnly, Category = "RatRace|HUD")
	ERatRaceMatchPhase Phase = ERatRaceMatchPhase::Countdown;

	UPROPERTY(BlueprintReadOnly, Category = "RatRace|HUD")
	FString PhaseLabel;

	UPROPERTY(BlueprintReadOnly, Category = "RatRace|HUD")
	int32 CurrentRound = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RatRace|HUD")
	int32 TotalRounds = 1;

	UPROPERTY(BlueprintReadOnly, Category = "RatRace|HUD")
	float TimeRemainingSeconds = 0.f;

	UPROPERTY(BlueprintReadOnly, Category = "RatRace|HUD")
	int32 DisplaySeconds = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RatRace|HUD")
	int32 ActivePlayerCount = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RatRace|HUD")
	int32 AlivePlayerCount = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RatRace|HUD")
	FText RoundTitle;

	UPROPERTY(BlueprintReadOnly, Category = "RatRace|HUD")
	FText RoundRules;

	UPROPERTY(BlueprintReadOnly, Category = "RatRace|HUD")
	FText ControlsHint;

	UPROPERTY(BlueprintReadOnly, Category = "RatRace|HUD")
	FString OutcomeSummary;

	UPROPERTY(BlueprintReadOnly, Category = "RatRace|HUD")
	FString ModeStatusText;

	/** Non-empty while a Random Match is running (e.g. "Random Match"). */
	UPROPERTY(BlueprintReadOnly, Category = "RatRace|HUD")
	FString MatchModeLabel;

	UPROPERTY(BlueprintReadOnly, Category = "RatRace|HUD")
	FText RematchHint;

	UPROPERTY(BlueprintReadOnly, Category = "RatRace|HUD")
	FText ReturnToMenuHint;

	UPROPERTY(BlueprintReadOnly, Category = "RatRace|HUD")
	bool bShowRulesOverlay = false;

	UPROPERTY(BlueprintReadOnly, Category = "RatRace|HUD")
	bool bShowRoundResultsOverlay = false;

	UPROPERTY(BlueprintReadOnly, Category = "RatRace|HUD")
	bool bShowMatchResultsOverlay = false;

	UPROPERTY(BlueprintReadOnly, Category = "RatRace|HUD")
	bool bShowCenterOverlay = false;

	UPROPERTY(BlueprintReadOnly, Category = "RatRace|HUD")
	TArray<FRatRacePlayerHudInfo> Players;
};

/** Local multiplayer on one shared screen: creates local players, spawns and respawns them. */
UCLASS()
class RATRACE_API ARatRaceGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	ARatRaceGameMode();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void RestartPlayer(AController* NewPlayer) override;

	/** Shared fixed camera every player controller views through. Builds the arena on demand. */
	ACameraActor* GetArenaCamera();

	UFUNCTION(BlueprintCallable, Category = "RatRace|Match")
	void FinishCurrentRound();

	void EliminatePlayerForRound(AController* Controller);
	bool IsPlayerEliminated(const AController* Controller) const;

	/** Mode-specific primary interact action (E / RT). Return true to consume the press and skip tail grab. */
	virtual bool HandleInteractActionStarted(ARatRacePlayerController* Controller) { return false; }

	/** Whether this controller may currently initiate a tail grab. */
	virtual bool CanPlayerUseTailGrab(const AController* Controller) const { return !IsPlayerEliminated(Controller); }

	/** Whether this controller may currently move or jump (false when eliminated or stunned). */
	virtual bool CanPlayerMoveOrJump(const AController* Controller) const { return !IsPlayerEliminated(Controller); }

	UFUNCTION(BlueprintCallable, Category = "RatRace|Match")
	bool StartNextMatch();

	UFUNCTION(BlueprintCallable, Category = "RatRace|Match")
	bool ReturnToMainMenu();

	UFUNCTION(BlueprintCallable, Category = "RatRace|Pause")
	bool OpenPauseMenu();

	UFUNCTION(BlueprintCallable, Category = "RatRace|Pause")
	bool ResumeMatch();

	UFUNCTION(BlueprintCallable, Category = "RatRace|Pause")
	bool TogglePauseMenu();

	UFUNCTION(BlueprintCallable, Category = "RatRace|Pause")
	void RequestExitToMainMenuConfirmation();

	UFUNCTION(BlueprintCallable, Category = "RatRace|Pause")
	void CancelExitToMainMenuConfirmation();

	UFUNCTION(BlueprintCallable, Category = "RatRace|Pause")
	bool ConfirmExitMatchToMainMenu();

	UFUNCTION(BlueprintPure, Category = "RatRace|Pause")
	bool IsMatchPaused() const { return bMatchPaused; }

	UFUNCTION(BlueprintPure, Category = "RatRace|Pause")
	bool IsPauseExitConfirmationOpen() const { return bMatchPaused && bPauseConfirmExit; }

	/** Immediately stops hazards/timers, unregisters gamepad routing, and cleans up arena HUD and controllers. */
	UFUNCTION(BlueprintCallable, Category = "RatRace|Match")
	void PrepareForMainMenuReturn();

	UFUNCTION(BlueprintPure, Category = "RatRace|Input")
	bool HasActiveGamepadRouter() const { return GamepadRouter.IsValid(); }

	UFUNCTION(BlueprintPure, Category = "RatRace|Match")
	const FString& GetMainMenuMapPath() const { return MainMenuMapPath; }

	UFUNCTION(BlueprintCallable, Category = "RatRace|Match")
	void SetMainMenuMapPath(const FString& InMainMenuMapPath) { MainMenuMapPath = InMainMenuMapPath; }

	UFUNCTION(BlueprintPure, Category = "RatRace|Match")
	bool IsReturningToMainMenu() const { return bReturningToMainMenu; }

	UFUNCTION(BlueprintPure, Category = "RatRace|Match")
	ERatRaceMatchPhase GetMatchPhase() const { return MatchPhase; }

	UFUNCTION(BlueprintPure, Category = "RatRace|Match")
	int32 GetCurrentRound() const { return CurrentRound; }

	UFUNCTION(BlueprintPure, Category = "RatRace|Match")
	int32 GetTotalRounds() const;

	/** Stable catalog id of the mini-game this mode implements (see RatRaceMiniGames). */
	virtual FName GetMiniGameId() const;

	/** True while this arena is one round of an active Random Match (shared scores, one round per arena). */
	UFUNCTION(BlueprintPure, Category = "RatRace|Match")
	bool IsRandomMatchRound() const { return GetActiveRotationGameInstance() != nullptr; }

	UFUNCTION(BlueprintPure, Category = "RatRace|Match")
	float GetPhaseTimeRemaining() const;

	UFUNCTION(BlueprintPure, Category = "RatRace|Match")
	float GetRoundDuration() const { return RoundDuration; }

	UFUNCTION(BlueprintPure, Category = "RatRace|Match")
	int32 GetPlayerScore(int32 PlayerIndex) const;

	UFUNCTION(BlueprintPure, Category = "RatRace|Match")
	FLinearColor GetPlayerColor(int32 PlayerIndex) const;

	UFUNCTION(BlueprintPure, Category = "RatRace|Match")
	bool IsPlayerIndexEliminated(int32 PlayerIndex) const;

	UFUNCTION(BlueprintPure, Category = "RatRace|Match")
	TArray<int32> GetMatchWinnerPlayerIndices() const;

	UFUNCTION(BlueprintPure, Category = "RatRace|Match")
	int32 GetAlivePlayerCount() const;

	UFUNCTION(BlueprintPure, Category = "RatRace|Match")
	int32 GetActivePlayerCount() const { return ActivePlayerCount; }

	UFUNCTION(BlueprintPure, Category = "RatRace|HUD")
	FText GetRoundTitle() const { return RoundTitle; }

	UFUNCTION(BlueprintPure, Category = "RatRace|HUD")
	FText GetRoundRulesText() const { return RoundRulesText; }

	UFUNCTION(BlueprintPure, Category = "RatRace|HUD")
	FText GetControlsHintText() const { return ControlsHintText; }

	UFUNCTION(BlueprintPure, Category = "RatRace|HUD")
	bool ShouldShowMatchStatus() const { return bShowMatchStatus; }

	UFUNCTION(BlueprintCallable, Category = "RatRace|HUD")
	void SetShowMatchStatus(bool bShow) { bShowMatchStatus = bShow; }

	UFUNCTION(BlueprintPure, Category = "RatRace|HUD")
	FRatRaceMatchHudState BuildMatchHudState() const;

	ARatRaceCatPawsHazard* GetActiveCatPawsHazard() const { return CatPawsHazard; }

protected:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "RatRace", meta = (ClampMin = "2", ClampMax = "4"))
	int32 NumLocalPlayers = 4;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "RatRace|Match", meta = (ClampMin = "1"))
	int32 NumRounds = 3;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "RatRace|Match", meta = (ClampMin = "0"))
	float CountdownDuration = 3.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "RatRace|Match", meta = (ClampMin = "1"))
	float RoundDuration = 60.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "RatRace|Match", meta = (ClampMin = "0"))
	float ResultsDuration = 3.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "RatRace|Match")
	bool bShowMatchStatus = true;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "RatRace|Match")
	FString MainMenuMapPath = TEXT("/Game/UI/Maps/L_MainMenu");

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "RatRace|HUD")
	FText RoundTitle;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "RatRace|HUD")
	FText RoundRulesText;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "RatRace|HUD")
	FText ControlsHintText;

	/** Spawn point per player index (feet on the floor, capsule offset is added automatically). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "RatRace")
	TArray<FVector> SpawnPoints;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "RatRace")
	TArray<FLinearColor> PlayerColors;

	/** Players below this height are teleported back to their spawn point. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "RatRace")
	float RespawnZ = -500.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "RatRace")
	TSubclassOf<ARatRaceArenaBuilder> ArenaBuilderClass;

	/** Print the gamepad -> player assignment and live pad input on screen. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "RatRace|Debug")
	bool bShowGamepadAssignment = false;

	/** Minimal specialization hooks for derived mini-game modes. */
	virtual void ConfigureArenaBuilder(ARatRaceArenaBuilder* Builder) const {}
	virtual bool BeginRoundGameplay();
	virtual void EndRoundGameplay();
	virtual void OnBeforeAwardRoundPoints() {}
	virtual void OnMatchReset() {}
	virtual void ResetPlayersForRound();
	virtual FTransform GetSpawnTransform(int32 PlayerIndex) const;
	virtual FString BuildRoundResultsSummary() const;
	virtual void PopulateModeHudState(FRatRaceMatchHudState& State) const {}

	ARatRaceArenaBuilder* EnsureArena();
	int32 ResolveTargetPlayerCount() const;
	int32 GetPlayerIndex(const AController* Controller) const;
	void MarkPlayerEliminatedWithoutEndingRound(AController* Controller);

private:
	/** Maps the N-th connected gamepad to the N-th local player's platform user. */
	void AssignGamepadsToPlayers();
	void HandleInputDeviceConnectionChange(EInputDeviceConnectionState NewState, FPlatformUserId UserId, FInputDeviceId DeviceId);

	void StartMatch();
	void StartRoundCountdown();
	void StartRound();
	void ContinueAfterRoundResults();
	void SetPlayersCanMove(bool bCanMove);
	bool StartCatPawsHazards();
	void StopCatPawsHazards();
	void CleanupArenaInputAndSession();
	void CleanupArenaControllersAndHud();
	void ClearPauseState();
	void SyncPrimaryHudAndPauseFocus();
	bool ExecuteReturnToMainMenu(const FString& TrimmedMapPath);
	void AwardRoundPoints();

	/** The game instance when a Random Match is active and the current round belongs to this mini-game. */
	UCoopGameInstance* GetActiveRotationGameInstance() const;

	/** Leaves this arena for the next Random Match arena (next round, or a rematch with bRestart). */
	bool TravelToRotationMap(UCoopGameInstance& GameInstance, bool bRestart);
	FString BuildScoreTotalsLine() const;

	UPROPERTY(Transient)
	TObjectPtr<ARatRaceArenaBuilder> Arena;

	UPROPERTY(Transient)
	TObjectPtr<ARatRaceCatPawsHazard> CatPawsHazard;

	TSet<TWeakObjectPtr<AController>> EliminatedPlayers;

	TArray<int32> PlayerScores;

	ERatRaceMatchPhase MatchPhase = ERatRaceMatchPhase::Countdown;

	int32 CurrentRound = 0;
	int32 ActivePlayerCount = 4;

	FTimerHandle PhaseTimerHandle;
	FTimerHandle RoundTimerHandle;

	bool bMatchMovementLockApplied = false;
	bool bReturningToMainMenu = false;
	bool bMatchPaused = false;
	bool bPauseConfirmExit = false;

	FDelegateHandle DeviceConnectionHandle;
	TSharedPtr<class FRatRaceGamepadRouter> GamepadRouter;
	bool bGamepadAssignmentDirty = false;
};
