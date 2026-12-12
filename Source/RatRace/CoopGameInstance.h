
#pragma once

#include "CoreMinimal.h"
#include "Engine/GameInstance.h"
#include "Misc/CoreMiscDefines.h"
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

    UPROPERTY(Transient)
    TObjectPtr<UObject> KeptMenuBackgroundMediaSource;

    TArray<bool> PlayerReadyStates;
    int32 ConfirmedPlayerCount = 0;
    bool bHasConfirmedLobbyRoster = false;
    FString SelectedLevelMapPath;
    FText SelectedMiniGameTitle;
};
