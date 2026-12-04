
#include "CoopGameInstance.h"

#include "Engine/LocalPlayer.h"
#include "GameFramework/PlayerController.h"
#include "Engine/Engine.h"

bool UCoopGameInstance::TryJoinNextPlayer()
{
    const int32 EffectiveMax = GetEffectiveMaxPlayers();
    if (GetNumLocalPlayers() >= EffectiveMax)
    {
        UE_LOG(
            LogTemp,
            Warning,
            TEXT("Maximum number of local players reached: %d"),
            EffectiveMax
        );

        return false;
    }

    int32 NextControllerId = INDEX_NONE;
    for (int32 CandidateId = 0; CandidateId < EffectiveMax; ++CandidateId)
    {
        if (FindLocalPlayerFromControllerId(CandidateId) == nullptr)
        {
            NextControllerId = CandidateId;
            break;
        }
    }

    if (NextControllerId == INDEX_NONE)
    {
        UE_LOG(
            LogTemp,
            Warning,
            TEXT("No free local controller slot available (max %d)"),
            EffectiveMax
        );

        return false;
    }

    FString ErrorMessage;

    ULocalPlayer* NewPlayer = CreateLocalPlayer(
        NextControllerId,
        ErrorMessage,
        true
    );

    if (NewPlayer == nullptr)
    {
        UE_LOG(
            LogTemp,
            Error,
            TEXT("Failed to create local player: %s"),
            *ErrorMessage
        );

        return false;
    }

    SyncReadyStatesWithJoinedPlayers();
    if (!PlayerReadyStates.IsEmpty())
    {
        PlayerReadyStates.Last() = false;
    }
    ConfirmedPlayerCount = 0;

    UE_LOG(
        LogTemp,
        Log,
        TEXT("Local players count: %d"),
        GetNumLocalPlayers()
    );

    return true;
}

int32 UCoopGameInstance::GetJoinedPlayerCount() const
{
    return GetNumLocalPlayers();
}

int32 UCoopGameInstance::GetLocalPlayerIndex(
    APlayerController* PlayerController
) const
{
    if (PlayerController == nullptr)
    {
        return INDEX_NONE;
    }

    ULocalPlayer* LocalPlayer = PlayerController->GetLocalPlayer();

    if (LocalPlayer == nullptr)
    {
        return INDEX_NONE;
    }

    const auto& Players = GetLocalPlayers();

    return Players.IndexOfByPredicate(
        [LocalPlayer](const TObjectPtr<ULocalPlayer>& Player)
        {
            return Player.Get() == LocalPlayer;
        }
    );
}

bool UCoopGameInstance::SetPlayerReady(int32 PlayerIndex, bool bReady)
{
    const int32 JoinedCount = GetJoinedPlayerCount();
    const int32 EffectiveMax = GetEffectiveMaxPlayers();
    if (PlayerIndex < 0 || PlayerIndex >= JoinedCount || PlayerIndex >= EffectiveMax)
    {
        return false;
    }

    SyncReadyStatesWithJoinedPlayers();
    PlayerReadyStates[PlayerIndex] = bReady;
    if (!bReady)
    {
        ConfirmedPlayerCount = 0;
    }
    return true;
}

bool UCoopGameInstance::IsPlayerReady(int32 PlayerIndex) const
{
    const int32 JoinedCount = GetJoinedPlayerCount();
    const int32 EffectiveMax = GetEffectiveMaxPlayers();
    if (PlayerIndex < 0 || PlayerIndex >= JoinedCount || PlayerIndex >= EffectiveMax)
    {
        return false;
    }

    return PlayerReadyStates.IsValidIndex(PlayerIndex) && PlayerReadyStates[PlayerIndex];
}

bool UCoopGameInstance::CanStartMatch() const
{
    const int32 JoinedCount = GetJoinedPlayerCount();
    const int32 EffectiveMin = GetEffectiveMinPlayers();
    const int32 EffectiveMax = GetEffectiveMaxPlayers();
    if (JoinedCount < EffectiveMin || JoinedCount > EffectiveMax)
    {
        return false;
    }

    for (int32 PlayerIndex = 0; PlayerIndex < JoinedCount; ++PlayerIndex)
    {
        if (!IsPlayerReady(PlayerIndex))
        {
            return false;
        }
    }

    return true;
}

void UCoopGameInstance::ResetLobbyReadiness()
{
    PlayerReadyStates.Reset();
    ConfirmedPlayerCount = 0;
}

bool UCoopGameInstance::ConfirmLobbyRoster()
{
    if (!CanStartMatch())
    {
        ConfirmedPlayerCount = 0;
        return false;
    }

    ConfirmedPlayerCount = FMath::Clamp(
        GetJoinedPlayerCount(),
        GetEffectiveMinPlayers(),
        GetEffectiveMaxPlayers()
    );
    return true;
}

int32 UCoopGameInstance::ResolveArenaPlayerCount(int32 DefaultPlayerCount) const
{
    const int32 EffectiveMin = GetEffectiveMinPlayers();
    const int32 EffectiveMax = GetEffectiveMaxPlayers();

    if (ConfirmedPlayerCount >= EffectiveMin && ConfirmedPlayerCount <= EffectiveMax)
    {
        return ConfirmedPlayerCount;
    }

    const int32 JoinedCount = GetJoinedPlayerCount();
    if (JoinedCount >= EffectiveMin && JoinedCount <= EffectiveMax)
    {
        return JoinedCount;
    }

    return FMath::Clamp(DefaultPlayerCount, EffectiveMin, EffectiveMax);
}

int32 UCoopGameInstance::GetEffectiveMinPlayers() const
{
    return FMath::Max(2, MinPlayers);
}

int32 UCoopGameInstance::GetEffectiveMaxPlayers() const
{
    return FMath::Max(GetEffectiveMinPlayers(), MaxPlayers);
}

void UCoopGameInstance::SyncReadyStatesWithJoinedPlayers()
{
    const int32 JoinedCount = GetJoinedPlayerCount();
    if (PlayerReadyStates.Num() < JoinedCount)
    {
        PlayerReadyStates.SetNumZeroed(JoinedCount);
    }
    else if (PlayerReadyStates.Num() > JoinedCount)
    {
        PlayerReadyStates.SetNum(JoinedCount);
    }
}
