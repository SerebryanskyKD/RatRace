
#include "CoopGameInstance.h"

#include "AssetRegistry/AssetData.h"
#include "AssetRegistry/IAssetRegistry.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "FileMediaSource.h"
#include "GameFramework/PlayerController.h"
#include "GenericPlatform/GenericPlatformInputDeviceMapper.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "RatRaceGameMode.h"
#include "RatRaceHUD.h"
#include "RatRacePlayerController.h"

FLinearColor UCoopGameInstance::GetDefaultPlayerColor(int32 PlayerIndex)
{
    static const FLinearColor Colors[] = {
        FLinearColor(0.9f, 0.05f, 0.05f), // P1: red
        FLinearColor(0.05f, 0.2f, 0.9f),  // P2: blue
        FLinearColor(0.05f, 0.75f, 0.1f), // P3: green
        FLinearColor(0.95f, 0.8f, 0.05f), // P4: yellow
    };

    const int32 SafeIndex = FMath::Max(0, PlayerIndex);
    return Colors[SafeIndex % UE_ARRAY_COUNT(Colors)];
}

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
    bHasConfirmedLobbyRoster = false;
    AssignGamepadsToLocalPlayers(false);
    NotifyLobbyStateChanged();

    UE_LOG(
        LogTemp,
        Log,
        TEXT("Local players count: %d"),
        GetNumLocalPlayers()
    );

    return true;
}

bool UCoopGameInstance::TryLeavePlayer(int32 PlayerIndex)
{
    if (!CanPlayerLeave(PlayerIndex))
    {
        return false;
    }

    const TArray<ULocalPlayer*>& Players = GetLocalPlayers();
    ULocalPlayer* TargetPlayer = Players.IsValidIndex(PlayerIndex) ? Players[PlayerIndex] : nullptr;
    if (!TargetPlayer)
    {
        return false;
    }

    if (!RemoveLocalPlayer(TargetPlayer))
    {
        return false;
    }

    if (PlayerReadyStates.IsValidIndex(PlayerIndex))
    {
        PlayerReadyStates.RemoveAt(PlayerIndex);
    }
    SyncReadyStatesWithJoinedPlayers();
    ConfirmedPlayerCount = 0;
    bHasConfirmedLobbyRoster = false;
    AssignGamepadsToLocalPlayers(false);
    NotifyLobbyStateChanged();

    UE_LOG(
        LogTemp,
        Log,
        TEXT("Local player %d left lobby. Local players count: %d"),
        PlayerIndex,
        GetNumLocalPlayers()
    );

    return true;
}

bool UCoopGameInstance::TryLeaveLastPlayer()
{
    return TryLeavePlayer(GetJoinedPlayerCount() - 1);
}

bool UCoopGameInstance::CanPlayerLeave(int32 PlayerIndex) const
{
    // Player 0 is the primary local player owning the menu/viewport and cannot be removed.
    return PlayerIndex >= 1 && PlayerIndex < GetJoinedPlayerCount();
}

int32 UCoopGameInstance::FindJoinedPlayerIndexForInputDevice(FInputDeviceId DeviceId) const
{
    if (!DeviceId.IsValid())
    {
        return INDEX_NONE;
    }

    IPlatformInputDeviceMapper& DeviceMapper = IPlatformInputDeviceMapper::Get();
    if (DeviceId == DeviceMapper.GetDefaultInputDevice())
    {
        return GetJoinedPlayerCount() > 0 ? 0 : INDEX_NONE;
    }

    const FPlatformUserId OwnerUser = DeviceMapper.GetUserForInputDevice(DeviceId);
    const TArray<ULocalPlayer*>& Players = GetLocalPlayers();
    for (int32 Index = 0; Index < Players.Num(); ++Index)
    {
        if (Players[Index] && Players[Index]->GetPlatformUserId() == OwnerUser)
        {
            return Index;
        }
    }

    return INDEX_NONE;
}

int32 UCoopGameInstance::TryJoinOrResolvePlayerForInputDevice(FInputDeviceId DeviceId)
{
    const int32 ExistingIndex = FindJoinedPlayerIndexForInputDevice(DeviceId);
    if (ExistingIndex != INDEX_NONE)
    {
        return ExistingIndex;
    }

    if (!TryJoinNextPlayer())
    {
        return INDEX_NONE;
    }

    const int32 NewIndex = GetJoinedPlayerCount() - 1;
    const TArray<ULocalPlayer*>& Players = GetLocalPlayers();
    if (DeviceId.IsValid() && Players.IsValidIndex(NewIndex) && Players[NewIndex])
    {
        IPlatformInputDeviceMapper& DeviceMapper = IPlatformInputDeviceMapper::Get();
        if (DeviceId != DeviceMapper.GetDefaultInputDevice())
        {
            const FPlatformUserId TargetUser = Players[NewIndex]->GetPlatformUserId();
            const FPlatformUserId CurrentUser = DeviceMapper.GetUserForInputDevice(DeviceId);
            if (CurrentUser != TargetUser)
            {
                DeviceMapper.Internal_ChangeInputDeviceUserMapping(DeviceId, TargetUser, CurrentUser);
            }
        }
    }

    return NewIndex;
}

int32 UCoopGameInstance::GetJoinedPlayerCount() const
{
    return GetNumLocalPlayers();
}

int32 UCoopGameInstance::GetReadyPlayerCount() const
{
    const int32 JoinedCount = GetJoinedPlayerCount();
    int32 ReadyCount = 0;
    for (int32 Index = 0; Index < JoinedCount; ++Index)
    {
        if (IsPlayerReady(Index))
        {
            ++ReadyCount;
        }
    }
    return ReadyCount;
}

int32 UCoopGameInstance::GetPlayerControllerId(int32 PlayerIndex) const
{
    const TArray<ULocalPlayer*>& Players = GetLocalPlayers();
    return Players.IsValidIndex(PlayerIndex) && Players[PlayerIndex]
        ? Players[PlayerIndex]->GetControllerId()
        : INDEX_NONE;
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
        bHasConfirmedLobbyRoster = false;
    }
    NotifyLobbyStateChanged();
    return true;
}

bool UCoopGameInstance::TogglePlayerReady(int32 PlayerIndex)
{
    return SetPlayerReady(PlayerIndex, !IsPlayerReady(PlayerIndex));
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
    SyncReadyStatesWithJoinedPlayers();
    ConfirmedPlayerCount = 0;
    bHasConfirmedLobbyRoster = false;
    NotifyLobbyStateChanged();
}

void UCoopGameInstance::ResetLobbyForMainMenu()
{
    for (int32 Index = GetNumLocalPlayers() - 1; Index >= 1; --Index)
    {
        ULocalPlayer* ExtraPlayer = LocalPlayers.IsValidIndex(Index) ? LocalPlayers[Index] : nullptr;
        if (!ExtraPlayer)
        {
            continue;
        }

        if (APlayerController* ExtraPC = ExtraPlayer->PlayerController)
        {
            if (APawn* ExtraPawn = ExtraPC->GetPawn())
            {
                ExtraPC->UnPossess();
                ExtraPawn->Destroy();
            }
        }

        RemoveLocalPlayer(ExtraPlayer);
    }

    PlayerReadyStates.Reset();
    SyncReadyStatesWithJoinedPlayers();
    ConfirmedPlayerCount = 0;
    bHasConfirmedLobbyRoster = false;
    SelectedLevelMapPath.Reset();
    SelectedMiniGameTitle = FText::GetEmpty();
    bRandomMatchModeSelected = false;
    ClearRandomMatchState();
    AssignGamepadsToLocalPlayers(false);
    NotifyLobbyStateChanged();
}

bool UCoopGameInstance::ConfirmLobbyRoster()
{
    if (!CanStartMatch())
    {
        ConfirmedPlayerCount = 0;
        bHasConfirmedLobbyRoster = false;
        return false;
    }

    ConfirmedPlayerCount = FMath::Clamp(
        GetJoinedPlayerCount(),
        GetEffectiveMinPlayers(),
        GetEffectiveMaxPlayers()
    );
    bHasConfirmedLobbyRoster = true;
    return true;
}

bool UCoopGameInstance::HasConfirmedLobbyRoster() const
{
    const int32 EffectiveMin = GetEffectiveMinPlayers();
    const int32 EffectiveMax = GetEffectiveMaxPlayers();
    return bHasConfirmedLobbyRoster && ConfirmedPlayerCount >= EffectiveMin && ConfirmedPlayerCount <= EffectiveMax;
}

int32 UCoopGameInstance::ResolveArenaPlayerCount(int32 DefaultPlayerCount) const
{
    const int32 EffectiveMin = GetEffectiveMinPlayers();
    const int32 EffectiveMax = GetEffectiveMaxPlayers();

    if (HasConfirmedLobbyRoster())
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

bool UCoopGameInstance::SetSelectedMiniGame(const FString& InLevelMapPath, const FText& InMiniGameTitle)
{
    const FString TrimmedPath = InLevelMapPath.TrimStartAndEnd();
    if (!IsValidMiniGameMapPath(TrimmedPath))
    {
        return false;
    }

    SelectedLevelMapPath = TrimmedPath;
    SelectedMiniGameTitle = InMiniGameTitle.IsEmpty()
        ? FText::FromString(FPackageName::GetShortName(TrimmedPath))
        : InMiniGameTitle;
    bRandomMatchModeSelected = false;
    NotifyLobbyStateChanged();
    return true;
}

void UCoopGameInstance::ClearSelectedMiniGame()
{
    SelectedLevelMapPath.Reset();
    SelectedMiniGameTitle = FText::GetEmpty();
    NotifyLobbyStateChanged();
}

bool UCoopGameInstance::HasValidSelectedMiniGame() const
{
    return IsValidMiniGameMapPath(SelectedLevelMapPath);
}

bool UCoopGameInstance::CanLaunchSelectedMiniGame() const
{
    if (bRandomMatchModeSelected)
    {
        return CanLaunchRandomMatch();
    }

    return CanStartMatch() && HasValidSelectedMiniGame();
}

FText UCoopGameInstance::GetLobbyStartBlockedReason() const
{
    if (!bRandomMatchModeSelected && !HasValidSelectedMiniGame())
    {
        return FText::FromString(TEXT("Select an available mini-game (Cat Paws, Plague Rat, or Tug of War)"));
    }

    if (bRandomMatchModeSelected && GetRandomMatchPool(GetJoinedPlayerCount()).IsEmpty())
    {
        return FText::FromString(TEXT("No mini-game is available for this many players"));
    }

    const int32 JoinedCount = GetJoinedPlayerCount();
    const int32 EffectiveMin = GetEffectiveMinPlayers();
    if (JoinedCount < EffectiveMin)
    {
        return FText::FromString(FString::Printf(
            TEXT("Need at least %d players to start (%d / %d joined)"),
            EffectiveMin,
            JoinedCount,
            EffectiveMin));
    }

    const int32 ReadyCount = GetReadyPlayerCount();
    if (!CanStartMatch())
    {
        return FText::FromString(FString::Printf(
            TEXT("Waiting for all players to ready up (%d / %d ready)"),
            ReadyCount,
            JoinedCount));
    }

    return FText::FromString(TEXT("All players ready — press Start Match"));
}

bool UCoopGameInstance::LaunchSelectedMiniGame(UObject* WorldContextObject)
{
    if (!WorldContextObject || !CanLaunchSelectedMiniGame())
    {
        return false;
    }

    if (bRandomMatchModeSelected)
    {
        return StartRandomMatch(WorldContextObject);
    }

    if (!ConfirmLobbyRoster())
    {
        return false;
    }

    ClearRandomMatchState();
    AssignGamepadsToLocalPlayers(false);
    UGameplayStatics::OpenLevel(WorldContextObject, FName(*SelectedLevelMapPath), true);
    return true;
}

void UCoopGameInstance::SetRandomMatchMode(bool bEnabled)
{
    if (bRandomMatchModeSelected == bEnabled)
    {
        return;
    }

    bRandomMatchModeSelected = bEnabled;
    NotifyLobbyStateChanged();
}

TArray<FName> UCoopGameInstance::GetRandomMatchPool(int32 PlayerCount) const
{
    return RatRaceMiniGames::BuildRotationPool(
        RatRaceMiniGames::GetCatalog(),
        PlayerCount,
        [](const FString& MapPath) { return IsValidMiniGameMapPath(MapPath); });
}

bool UCoopGameInstance::CanLaunchRandomMatch() const
{
    return CanStartMatch() && !GetRandomMatchPool(GetJoinedPlayerCount()).IsEmpty();
}

bool UCoopGameInstance::BeginRandomMatchState(int32 Seed)
{
    if (!HasConfirmedLobbyRoster())
    {
        return false;
    }

    const int32 PlayerCount = ConfirmedPlayerCount;
    const TArray<FName> Pool = GetRandomMatchPool(PlayerCount);
    if (Pool.IsEmpty())
    {
        return false;
    }

    if (Seed == 0)
    {
        Seed = static_cast<int32>((FDateTime::UtcNow().GetTicks() ^ FPlatformTime::Cycles64()) & 0x7fffffff);
        if (Seed == 0)
        {
            Seed = 1;
        }
    }

    RandomMatch = FRatRaceRotationMatchState();
    RandomMatch.bActive = true;
    RandomMatch.Seed = Seed;
    RandomMatch.PlayerCount = PlayerCount;
    RandomMatch.TotalRounds = FMath::Max(1, RandomMatchRounds);
    RandomMatch.CurrentRound = 1;
    RandomMatch.Scores.Init(0, PlayerCount);
    RandomMatch.Bag.Seed(Seed);
    RandomMatch.CurrentGameId = RandomMatch.Bag.Next(Pool);
    RandomMatch.PlayedGameIds.Add(RandomMatch.CurrentGameId);
    return true;
}

bool UCoopGameInstance::AdvanceRandomMatchState(int32 FromRound)
{
    if (!RandomMatch.bActive || RandomMatch.bFinished || !RandomMatch.bRoundScoresCommitted
        || FromRound != RandomMatch.CurrentRound || RandomMatch.CurrentRound >= RandomMatch.TotalRounds)
    {
        return false;
    }

    const TArray<FName> Pool = GetRandomMatchPool(RandomMatch.PlayerCount);
    const FName NextGame = RandomMatch.Bag.Next(Pool);
    if (NextGame.IsNone())
    {
        return false;
    }

    ++RandomMatch.CurrentRound;
    RandomMatch.bRoundScoresCommitted = false;
    RandomMatch.PreviousGameId = RandomMatch.CurrentGameId;
    RandomMatch.CurrentGameId = NextGame;
    RandomMatch.PlayedGameIds.Add(NextGame);
    return true;
}

bool UCoopGameInstance::CommitRandomMatchRoundScores(int32 Round, const TArray<int32>& TotalScores)
{
    if (!RandomMatch.bActive || RandomMatch.bFinished || RandomMatch.bRoundScoresCommitted || Round != RandomMatch.CurrentRound)
    {
        return false;
    }

    RandomMatch.Scores = TotalScores;
    RandomMatch.Scores.SetNumZeroed(RandomMatch.PlayerCount);
    RandomMatch.bRoundScoresCommitted = true;
    return true;
}

void UCoopGameInstance::FinishRandomMatchState()
{
    if (RandomMatch.bActive && RandomMatch.bRoundScoresCommitted && RandomMatch.CurrentRound >= RandomMatch.TotalRounds)
    {
        RandomMatch.bFinished = true;
    }
}

void UCoopGameInstance::ClearRandomMatchState()
{
    RandomMatch = FRatRaceRotationMatchState();
}

bool UCoopGameInstance::TravelToCurrentRandomMatchGame(UObject* WorldContextObject)
{
    const FRatRaceMiniGameDef* Def = RatRaceMiniGames::FindById(RatRaceMiniGames::GetCatalog(), RandomMatch.CurrentGameId);
    if (!WorldContextObject || !Def)
    {
        return false;
    }

    AssignGamepadsToLocalPlayers(false);
    if (MapTravelHandler)
    {
        return MapTravelHandler(WorldContextObject, Def->MapPath);
    }

    UGameplayStatics::OpenLevel(WorldContextObject, FName(*Def->MapPath), true);
    return true;
}

bool UCoopGameInstance::StartRandomMatch(UObject* WorldContextObject, int32 Seed)
{
    if (!WorldContextObject || !CanLaunchRandomMatch() || !ConfirmLobbyRoster())
    {
        return false;
    }

    if (!BeginRandomMatchState(Seed) || !TravelToCurrentRandomMatchGame(WorldContextObject))
    {
        ClearRandomMatchState();
        return false;
    }

    return true;
}

bool UCoopGameInstance::AdvanceRandomMatchRound(UObject* WorldContextObject, int32 FromRound)
{
    const FRatRaceRotationMatchState Backup = RandomMatch;
    if (!WorldContextObject || !AdvanceRandomMatchState(FromRound))
    {
        return false;
    }

    if (!TravelToCurrentRandomMatchGame(WorldContextObject))
    {
        RandomMatch = Backup;
        return false;
    }

    return true;
}

bool UCoopGameInstance::RestartRandomMatch(UObject* WorldContextObject)
{
    const FRatRaceRotationMatchState Backup = RandomMatch;
    if (!WorldContextObject || !RandomMatch.bActive || !BeginRandomMatchState(0))
    {
        return false;
    }

    if (!TravelToCurrentRandomMatchGame(WorldContextObject))
    {
        RandomMatch = Backup;
        return false;
    }

    return true;
}

bool UCoopGameInstance::ReturnToMainMenu(UObject* WorldContextObject, const FString& MainMenuMapPath)
{
    if (!WorldContextObject || !GEngine)
    {
        return false;
    }

    UWorld* World = GEngine->GetWorldFromContextObject(WorldContextObject, EGetWorldErrorMode::ReturnNull);
    if (!World)
    {
        return false;
    }

    const FString TrimmedPath = MainMenuMapPath.TrimStartAndEnd();
    if (!IsValidMapPackagePath(TrimmedPath))
    {
        return false;
    }

    if (ARatRaceGameMode* ArenaGameMode = World->GetAuthGameMode<ARatRaceGameMode>())
    {
        ArenaGameMode->PrepareForMainMenuReturn();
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

    ResetLobbyForMainMenu();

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

    UGameplayStatics::OpenLevel(WorldContextObject, FName(*TrimmedPath), true);
    return true;
}

void UCoopGameInstance::Init()
{
    Super::Init();
    KeptMenuBackgroundMediaSource = NormalizeBundledMediaSourcesInternal();
}

FString UCoopGameInstance::NormalizeMovieFilePath(const FString& InFilePath)
{
    FString Normalized = InFilePath.TrimStartAndEnd();
    if (Normalized.IsEmpty())
    {
        return FString();
    }

    if (Normalized.StartsWith(TEXT("file://"), ESearchCase::IgnoreCase))
    {
        Normalized.RightChopInline(7);
    }

    Normalized.ReplaceInline(TEXT("\\"), TEXT("/"));

    if (Normalized.StartsWith(TEXT("./Movies/"), ESearchCase::IgnoreCase))
    {
        return TEXT("./Movies/") + Normalized.Mid(9);
    }

    if (Normalized.StartsWith(TEXT("Movies/"), ESearchCase::IgnoreCase))
    {
        return TEXT("./Movies/") + Normalized.Mid(7);
    }

    const FString ContentMoviesMarker = TEXT("/Content/Movies/");
    const int32 MarkerIdx = Normalized.Find(ContentMoviesMarker, ESearchCase::IgnoreCase, ESearchDir::FromEnd);
    if (MarkerIdx != INDEX_NONE)
    {
        const FString RelativeSubPath = Normalized.Mid(MarkerIdx + ContentMoviesMarker.Len());
        if (!RelativeSubPath.IsEmpty())
        {
            return TEXT("./Movies/") + RelativeSubPath;
        }
    }

    const FString MoviesMarker = TEXT("/Movies/");
    const int32 MoviesIdx = Normalized.Find(MoviesMarker, ESearchCase::IgnoreCase, ESearchDir::FromEnd);
    if (MoviesIdx != INDEX_NONE)
    {
        const FString RelativeSubPath = Normalized.Mid(MoviesIdx + MoviesMarker.Len());
        if (!RelativeSubPath.IsEmpty())
        {
            return TEXT("./Movies/") + RelativeSubPath;
        }
    }

    return Normalized;
}

UObject* UCoopGameInstance::NormalizeBundledMediaSourcesInternal()
{
    static const TCHAR* MenuBackgroundMediaSourcePath =
        TEXT("/Game/UI/Media/51f1949d-6bd9-4c27-9bd0-db6afb5e88e9.51f1949d-6bd9-4c27-9bd0-db6afb5e88e9");

    UFileMediaSource* MediaSource = Cast<UFileMediaSource>(
        StaticLoadObject(UFileMediaSource::StaticClass(), nullptr, MenuBackgroundMediaSourcePath));
    if (!MediaSource)
    {
        return nullptr;
    }

    const FString CurrentPath = MediaSource->FilePath;
    const FString NormalizedPath = NormalizeMovieFilePath(CurrentPath);
    if (NormalizedPath.IsEmpty() || !NormalizedPath.StartsWith(TEXT("./Movies/")))
    {
        return nullptr;
    }

    const FString ResolvedDiskPath = FPaths::ConvertRelativePathToFull(
        FPaths::ProjectContentDir(),
        NormalizedPath.RightChop(2));
    if (!FPaths::FileExists(ResolvedDiskPath))
    {
        UE_LOG(
            LogTemp,
            Warning,
            TEXT("Bundled movie file not found at normalized path: %s"),
            *ResolvedDiskPath);
        return nullptr;
    }

    if (CurrentPath != NormalizedPath || !MediaSource->Validate())
    {
        MediaSource->SetFilePath(NormalizedPath);
        UE_LOG(
            LogTemp,
            Log,
            TEXT("Normalized menu media source FilePath to project-relative path: %s"),
            *NormalizedPath);
    }

    if (!MediaSource->Validate())
    {
        UE_LOG(
            LogTemp,
            Warning,
            TEXT("Menu media source failed validation after path normalization: %s"),
            *MediaSource->GetUrl());
        return nullptr;
    }

    return MediaSource;
}

bool UCoopGameInstance::NormalizeBundledMediaSources()
{
    return NormalizeBundledMediaSourcesInternal() != nullptr;
}

bool UCoopGameInstance::IsValidResolvedMapPackageFilename(
    const FString& InLongPackageName,
    const FString& InResolvedFilename)
{
    const FString Extension = FPaths::GetExtension(InResolvedFilename, true);
    if (!Extension.IsEmpty())
    {
        return Extension.Equals(FPackageName::GetMapPackageExtension(), ESearchCase::IgnoreCase);
    }

    // In packaged IoStore builds, FPackageName::DoesPackageExist populates OutFilename using
    // EPackageExtension::EmptyString, yielding a non-empty local path without an extension
    // (e.g. "../../../RatRace/Content/UI/Maps/L_MainMenu"). Verify via AssetRegistry when
    // available so non-map packages are still rejected while valid IoStore maps succeed.
    if (IAssetRegistry* AssetRegistry = IAssetRegistry::Get())
    {
        TArray<FAssetData> Assets;
        AssetRegistry->GetAssetsByPackageName(FName(*InLongPackageName), Assets);
        if (!Assets.IsEmpty())
        {
            const FTopLevelAssetPath WorldClassPath = UWorld::StaticClass()->GetClassPathName();
            for (const FAssetData& Asset : Assets)
            {
                if (Asset.AssetClassPath == WorldClassPath)
                {
                    return true;
                }
            }
            return false;
        }
    }

    return true;
}

bool UCoopGameInstance::IsValidMapPackagePath(const FString& InLevelMapPath)
{
    const FString Trimmed = InLevelMapPath.TrimStartAndEnd();
    if (Trimmed.IsEmpty())
    {
        return false;
    }

    if (Trimmed.StartsWith(TEXT("/")))
    {
        if (!FPackageName::IsValidLongPackageName(Trimmed))
        {
            return false;
        }

        FString Filename;
        if (!FPackageName::DoesPackageExist(Trimmed, &Filename))
        {
            return false;
        }

        return IsValidResolvedMapPackageFilename(Trimmed, Filename);
    }

    FString ResolvedPackageName;
    return FPackageName::SearchForPackageOnDisk(Trimmed, &ResolvedPackageName);
}

void UCoopGameInstance::AssignGamepadsToLocalPlayers(bool bShowDebugOnScreen)
{
    // Pin connected gamepads deterministically to LocalPlayers[0..N-1] while keeping keyboard on player 0.
    IPlatformInputDeviceMapper& DeviceMapper = IPlatformInputDeviceMapper::Get();
    const TArray<ULocalPlayer*>& Players = GetLocalPlayers();

    TArray<FInputDeviceId> Gamepads;
    DeviceMapper.GetAllConnectedInputDevices(Gamepads);
    Gamepads.Remove(DeviceMapper.GetDefaultInputDevice());
    Gamepads.Sort([](const FInputDeviceId& A, const FInputDeviceId& B) { return A.GetId() < B.GetId(); });

    FString Summary = FString::Printf(TEXT("RatRace: %d gamepad(s), %d player(s)"), Gamepads.Num(), Players.Num());
    for (int32 i = 0; i < Gamepads.Num(); ++i)
    {
        if (!Players.IsValidIndex(i) || !Players[i])
        {
            Summary += FString::Printf(TEXT("\n  device %d -> no free player"), Gamepads[i].GetId());
            continue;
        }

        const FPlatformUserId TargetUser = Players[i]->GetPlatformUserId();
        const FPlatformUserId CurrentUser = DeviceMapper.GetUserForInputDevice(Gamepads[i]);
        if (CurrentUser != TargetUser)
        {
            DeviceMapper.Internal_ChangeInputDeviceUserMapping(Gamepads[i], TargetUser, CurrentUser);
        }
        Summary += FString::Printf(TEXT("\n  device %d -> player %d (user %d, was %d)"),
            Gamepads[i].GetId(), i, TargetUser.GetInternalId(), CurrentUser.GetInternalId());
    }

    UE_LOG(LogTemp, Log, TEXT("%s"), *Summary);
    if (bShowDebugOnScreen && GEngine)
    {
        GEngine->AddOnScreenDebugMessage(-1, 8.f, FColor::Cyan, Summary);
    }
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

bool UCoopGameInstance::IsValidMiniGameMapPath(const FString& InLevelMapPath)
{
    const FString Trimmed = InLevelMapPath.TrimStartAndEnd();
    if (Trimmed.IsEmpty())
    {
        return false;
    }

    if (Trimmed.StartsWith(TEXT("/")))
    {
        return FPackageName::IsValidLongPackageName(Trimmed) && FPackageName::DoesPackageExist(Trimmed);
    }

    return true;
}

void UCoopGameInstance::NotifyLobbyStateChanged()
{
    OnLobbyStateChanged.Broadcast();
}
