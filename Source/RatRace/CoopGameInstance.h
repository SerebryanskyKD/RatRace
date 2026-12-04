
#pragma once

#include "CoreMinimal.h"
#include "Engine/GameInstance.h"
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

    UFUNCTION(BlueprintCallable, Category = "Coop")
    bool TryJoinNextPlayer();

    UFUNCTION(BlueprintCallable, Category = "Coop")
    int32 GetJoinedPlayerCount() const;

    UFUNCTION(BlueprintCallable, Category = "Coop")
    int32 GetLocalPlayerIndex(APlayerController* PlayerController) const;

    UFUNCTION(BlueprintCallable, Category = "Coop")
    bool SetPlayerReady(int32 PlayerIndex, bool bReady);

    UFUNCTION(BlueprintPure, Category = "Coop")
    bool IsPlayerReady(int32 PlayerIndex) const;

    UFUNCTION(BlueprintPure, Category = "Coop")
    bool CanStartMatch() const;

    UFUNCTION(BlueprintCallable, Category = "Coop")
    void ResetLobbyReadiness();

    UFUNCTION(BlueprintCallable, Category = "Coop")
    bool ConfirmLobbyRoster();

    UFUNCTION(BlueprintPure, Category = "Coop")
    int32 GetConfirmedPlayerCount() const { return ConfirmedPlayerCount; }

    UFUNCTION(BlueprintPure, Category = "Coop")
    int32 ResolveArenaPlayerCount(int32 DefaultPlayerCount) const;

private:
    int32 GetEffectiveMinPlayers() const;
    int32 GetEffectiveMaxPlayers() const;
    void SyncReadyStatesWithJoinedPlayers();

    TArray<bool> PlayerReadyStates;
    int32 ConfirmedPlayerCount = 0;
};
