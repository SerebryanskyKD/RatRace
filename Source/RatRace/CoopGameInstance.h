
#pragma once

#include "CoreMinimal.h"
#include "Engine/GameInstance.h"
#include "Misc/CoreMiscDefines.h"
#include "RatRaceRotation.h"
#include "CoopGameInstance.generated.h"

class APlayerController;

UCLASS()
class RATRACE_API UCoopGameInstance : public UGameInstance
{
    GENERATED_BODY()

public:
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Coop", meta = (ClampMin = "2", ClampMax = "4"))
    int32 MinPlayers = 2;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Coop", meta = (ClampMin = "2", ClampMax = "4"))
    int32 MaxPlayers = 4;

    UFUNCTION(BlueprintPure, Category = "Coop")
    static FLinearColor GetDefaultPlayerColor(int32 PlayerIndex);

    UFUNCTION(BlueprintCallable, Category = "Coop")
    bool TryJoinNextPlayer();

    UFUNCTION(BlueprintCallable, Category = "Coop")
    bool TryLeavePlayer(int32 PlayerIndex);

    UFUNCTION(BlueprintCallable, Category = "Coop")
    bool TryLeaveLastPlayer();

    UFUNCTION(BlueprintPure, Category = "Coop")
    bool CanPlayerLeave(int32 PlayerIndex) const;

    /** Joins a local player if the given gamepad device does not already belong to a joined player. Returns player index or INDEX_NONE. */
    int32 TryJoinOrResolvePlayerForInputDevice(FInputDeviceId DeviceId);

    /** Resolves which joined local player index owns the given input device, or INDEX_NONE. */
    int32 FindJoinedPlayerIndexForInputDevice(FInputDeviceId DeviceId) const;

    UFUNCTION(BlueprintCallable, Category = "Coop")
    int32 GetJoinedPlayerCount() const;

    UFUNCTION(BlueprintPure, Category = "Coop")
    int32 GetReadyPlayerCount() const;

    UFUNCTION(BlueprintPure, Category = "Coop")
    int32 GetPlayerControllerId(int32 PlayerIndex) const;

    UFUNCTION(BlueprintCallable, Category = "Coop")
    int32 GetLocalPlayerIndex(APlayerController* PlayerController) const;

    UFUNCTION(BlueprintCallable, Category = "Coop")
    bool SetPlayerReady(int32 PlayerIndex, bool bReady);

    UFUNCTION(BlueprintCallable, Category = "Coop")
    bool TogglePlayerReady(int32 PlayerIndex);

    UFUNCTION(BlueprintPure, Category = "Coop")
    bool IsPlayerReady(int32 PlayerIndex) const;

    UFUNCTION(BlueprintPure, Category = "Coop")
    bool CanStartMatch() const;

    UFUNCTION(BlueprintCallable, Category = "Coop")
    void ResetLobbyReadiness();

    /** Resets lobby state for a fresh main menu session: removes extra local players (keeping player 0), clears readiness, confirmed roster, and selected mini-game. */
    UFUNCTION(BlueprintCallable, Category = "Coop")
    void ResetLobbyForMainMenu();

    UFUNCTION(BlueprintCallable, Category = "Coop")
    bool ConfirmLobbyRoster();

    UFUNCTION(BlueprintPure, Category = "Coop")
    bool HasConfirmedLobbyRoster() const;

    UFUNCTION(BlueprintPure, Category = "Coop")
    int32 GetConfirmedPlayerCount() const { return ConfirmedPlayerCount; }

    UFUNCTION(BlueprintPure, Category = "Coop")
    int32 ResolveArenaPlayerCount(int32 DefaultPlayerCount) const;

    UFUNCTION(BlueprintCallable, Category = "Coop")
    bool SetSelectedMiniGame(const FString& InLevelMapPath, const FText& InMiniGameTitle);

    UFUNCTION(BlueprintCallable, Category = "Coop")
    void ClearSelectedMiniGame();

    UFUNCTION(BlueprintPure, Category = "Coop")
    FString GetSelectedLevelMapPath() const { return SelectedLevelMapPath; }

    UFUNCTION(BlueprintPure, Category = "Coop")
    FText GetSelectedMiniGameTitle() const { return SelectedMiniGameTitle; }

    UFUNCTION(BlueprintPure, Category = "Coop")
    bool HasValidSelectedMiniGame() const;

    UFUNCTION(BlueprintPure, Category = "Coop")
    bool CanLaunchSelectedMiniGame() const;

    UFUNCTION(BlueprintPure, Category = "Coop")
    FText GetLobbyStartBlockedReason() const;

    UFUNCTION(BlueprintCallable, Category = "Coop", meta = (WorldContext = "WorldContextObject"))
    bool LaunchSelectedMiniGame(UObject* WorldContextObject);

    UFUNCTION(BlueprintCallable, Category = "Coop", meta = (WorldContext = "WorldContextObject"))
    bool ReturnToMainMenu(UObject* WorldContextObject, const FString& MainMenuMapPath = TEXT("/Game/UI/Maps/L_MainMenu"));

    /** Random Match (lobby mode): mini-games are picked automatically for each round of one shared match. */
    UFUNCTION(BlueprintCallable, Category = "Coop|RandomMatch")
    void SetRandomMatchMode(bool bEnabled);

    UFUNCTION(BlueprintPure, Category = "Coop|RandomMatch")
    bool IsRandomMatchModeSelected() const { return bRandomMatchModeSelected; }

    UFUNCTION(BlueprintPure, Category = "Coop|RandomMatch")
    bool IsRandomMatchActive() const { return RandomMatch.bActive; }

    /** Ready roster plus at least one available mini-game for it. */
    UFUNCTION(BlueprintPure, Category = "Coop|RandomMatch")
    bool CanLaunchRandomMatch() const;

    /** Mini-games Random Match could pick for PlayerCount players right now (enabled, supported, map present). */
    TArray<FName> GetRandomMatchPool(int32 PlayerCount) const;

    const FRatRaceRotationMatchState& GetRandomMatchState() const { return RandomMatch; }

    /** Confirms the roster and travels to the first mini-game. Seed 0 picks a random seed. */
    bool StartRandomMatch(UObject* WorldContextObject, int32 Seed = 0);

    /** Moves to the next round's mini-game. Succeeds once per finished round (FromRound guards double calls). */
    bool AdvanceRandomMatchRound(UObject* WorldContextObject, int32 FromRound);

    /** Rematch: same roster and colors, fresh scores and a new random sequence. */
    bool RestartRandomMatch(UObject* WorldContextObject);

    /** State-only transitions (no map travel); the travel wrappers above build on these. */
    bool BeginRandomMatchState(int32 Seed = 0);
    bool AdvanceRandomMatchState(int32 FromRound);
    bool CommitRandomMatchRoundScores(int32 Round, const TArray<int32>& TotalScores);
    void FinishRandomMatchState();
    void ClearRandomMatchState();

    /** Mini-games per Random Match (one round on one arena each). GDD leaves the match length open. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Coop|RandomMatch", meta = (ClampMin = "1", ClampMax = "20"))
    int32 RandomMatchRounds = 3;

    /** Optional override of the map travel (automation tests). Return false to reject the travel. */
    TFunction<bool(UObject*, const FString&)> MapTravelHandler;

    virtual void Init() override;

    static bool IsValidMapPackagePath(const FString& InLevelMapPath);
    static bool IsValidResolvedMapPackageFilename(const FString& InLongPackageName, const FString& InResolvedFilename);
    static FString NormalizeMovieFilePath(const FString& InFilePath);
    static bool NormalizeBundledMediaSources();

    UFUNCTION(BlueprintCallable, Category = "Coop")
    void AssignGamepadsToLocalPlayers(bool bShowDebugOnScreen = false);

    FSimpleMulticastDelegate OnLobbyStateChanged;

private:
    int32 GetEffectiveMinPlayers() const;
    int32 GetEffectiveMaxPlayers() const;
    void SyncReadyStatesWithJoinedPlayers();
    static bool IsValidMiniGameMapPath(const FString& InLevelMapPath);
    static UObject* NormalizeBundledMediaSourcesInternal();
    void NotifyLobbyStateChanged();
    bool TravelToCurrentRandomMatchGame(UObject* WorldContextObject);

    FRatRaceRotationMatchState RandomMatch;
    bool bRandomMatchModeSelected = false;

    UPROPERTY(Transient)
    TObjectPtr<UObject> KeptMenuBackgroundMediaSource;

    TArray<bool> PlayerReadyStates;
    int32 ConfirmedPlayerCount = 0;
    bool bHasConfirmedLobbyRoster = false;
    FString SelectedLevelMapPath;
    FText SelectedMiniGameTitle;
};
