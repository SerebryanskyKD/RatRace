# Technical Architecture

This document describes the actual C++ architecture of **RatRace** (Unreal Engine `5.7.4`, single runtime module `RatRace`), verified directly against `Source/RatRace/`.

---

## 1. Module & Project Structure

| Path | Responsibility |
| --- | --- |
| `RatRace.uproject` | UE `5.7` descriptor; plugins: `EnhancedInput`, `ModelingToolsEditorMode` (Editor only) |
| `Config/DefaultEngine.ini` | Default maps (`L_MainMenu`, editor startup `L_RatRace`), `RatRaceGameMode`, `CoopGameInstance`, `bUseSplitscreen=False`, `L_TugOfWar` map prefix override, DX12/FXAA renderer profile |
| `Config/DefaultGame.ini` | Packaging settings (`PPBC_Development`, Pak, IoStore, compression), `MapsToCook` (4 maps), NonUFS `Movies` staging |
| `Config/DefaultInput.ini` | `EnhancedPlayerInput`, `EnhancedInputComponent`, `bFilterInputByPlatformUser=False` |
| `Source/RatRace/RatRace.Build.cs` | Public deps: `Core`, `CoreUObject`, `Engine`, `InputCore`, `EnhancedInput`; Private deps: `ApplicationCore`, `AssetRegistry`, `MediaAssets`, `Slate`, `SlateCore`, `UMG` |
| `Source/RatRace/` | All runtime gameplay, UI, input, rotation, and mode classes |
| `Source/RatRace/Tests/` | 13 UE Automation test files (`55` registered `RatRace.*` tests) |
| `Content/UI/` | `L_MainMenu`, `WBP_MainMenu`, `WBP_MiniGameCard`, `WBP_PlayerJoinedToast`, `BP_MainMenuBootstrap`, media & UI audio |
| `Content/coop/maps/` | `L_RatRace`, `L_PlagueRat`, `L_TugOfWar` (active); `L_CoopTest`, `MainMap` (legacy) |
| `Content/Movies/` | `RatRaceMenuBackground.mp4` (staged NonUFS) |
| `Scripts/PackageWindowsDemo.ps1` | Portable PowerShell wrapper for `RunUAT.bat BuildCookRun` |

---

## 2. Core Classes

| Class | Base | File(s) | Responsibility |
| --- | --- | --- | --- |
| `UCoopGameInstance` | `UGameInstance` | `CoopGameInstance.h/.cpp` | Lobby roster (2–4), readiness, confirmed roster state, `ResetLobbyForMainMenu()`, map validation for Editor/IoStore, GC-safe menu background media normalization, `RandomMatch` state & travel wrappers, gamepad assignment |
| `URatRaceLobbySubsystem` | `UTickableWorldSubsystem` | `RatRaceLobbySubsystem.h/.cpp` | Attaches runtime lobby UI and `FRatRaceLobbyInputProcessor` to live `WBP_MainMenu` (`IsInViewport()`), binds cards 1–3 via `RatRaceMiniGames::GetCatalog()`, handles keyboard/gamepad lobby navigation & start gating |
| `FRatRaceMiniGameDef` / `FRatRaceShuffleBag` / `FRatRaceRotationMatchState` | Plain structs | `RatRaceRotation.h/.cpp` | Single catalog source (`CatPaws`, `PlagueRat`, `TugOfWar`), pool filtering (`BuildRotationPool`), no-immediate-repeat shuffle bag, persistent Random Match state inside `UCoopGameInstance` |
| `ARatRaceGameMode` | `AGameModeBase` | `RatRaceGameMode.h/.cpp` | Base match lifecycle (`Countdown` → `Playing` → `RoundResults` → `MatchResults`), player spawning/colors/respawn, pause menu control, scoring, rematch, return to main menu, virtual hooks for derived mini-games, `CatPaws` hazard management |
| `ARatRacePlagueMode` | `ARatRaceGameMode` | `RatRacePlagueMode.h/.cpp` | Plague Rat specialization (`L_PlagueRat`): `30 s` round, random spawns, plague selection, `+20%` speed, bite transfer (`175 uu`), stun (`1.0 s`), cooldown (`1.25 s`), transfer flash, eliminates plagued at timeout |
| `ARatRaceTugMode` | `ARatRaceGameMode` | `RatRaceTugMode.h/.cpp` | Tug of War specialization (`L_TugOfWar`): `30 s` round, per-player QTE sequences (`1.35 s` window, `0.50 s` gap), timed section drops (`10 s`, `20 s`), outward orientation lock/restore, joint or early win |
| `ARatRaceCatPawsHazard` | `AActor` | `RatRaceCatPawsHazard.h/.cpp` | Reusable pool of up to `6` paw slots (`FRatRaceCatPawSlot`), 4-stage difficulty progression, independent telegraph (`1.0 s`) and strike (`0.65 s`), safe-area checks (`≥35%` arena / `≥50%` wave), pause-safe timers |
| `ARatRaceArenaBuilder` | `AActor` | `RatRaceArenaBuilder.h/.cpp` | Builds runtime floor/platforms from engine cubes, auto-fit shared camera, 2-cascade CSM directional light, single-capture SkyLight, and `ApplyVisualTheme()` |
| `ARatRaceTugArena` | `ARatRaceArenaBuilder` | `RatRaceTugArena.h/.cpp` | Radial 3-section platforms per player, shared visual rope segments and central knot |
| `ARatRaceCharacter` | `ACharacter` | `RatRaceCharacter.h/.cpp` | Primitive body/nose/tail meshes, player color MID, movement settings (`600 uu/s`), speed multiplier, plague aura/beacon & stun indicator meshes (non-shadow-casting), `URatRaceTailComponent` |
| `URatRaceTailComponent` | `USceneComponent` | `RatRaceTailComponent.h/.cpp` | Tail-tip grab point, mutual `TWeakObjectPtr` link (`HeldTail` / `Holder`), pull via `AddMovementInput`, orientation suspension/restoration on both rats, safe release in `EndPlay`/break/elimination |
| `ARatRacePlayerController` | `APlayerController` | `RatRacePlayerController.h/.cpp` | Runtime Enhanced Input (`IA_Move`, `IA_Jump`, `IA_Grab`, `IA_ReturnToMenu`, `IA_Pause`, Tug QTE `TugMappingContext`), camera view target lock, `RestoreGameplayInputMode()` / `SetPauseMenuInputMode()`, `CleanupGameplayInput()` |
| `FRatRaceGamepadRouter` | `IInputProcessor` | `RatRaceGamepadRouter.h/.cpp` | Forwards gamepad events straight to `UGameViewportClient` so players 2–4 bypass Slate focus routing; passes through during `IgnoreInput()` for pause menu UI |
| `ARatRaceHUD` | `AHUD` | `RatRaceHUD.h/.cpp` | Mounts single Slate overlay (`SRatRaceMatchHUD`) and modal pause menu (`SRatRacePauseMenu`) for local player 0 only; early-outs `Tick()` for secondary players; `bTickEvenWhenPaused = true` |
| `SRatRaceMatchHUD` | `SCompoundWidget` | `SRatRaceMatchHUD.h/.cpp` | Non-blocking (`HitTestInvisible`) HUD displaying title, Random Match badge, timer, alive count, rules, player roster cards, and phase overlays |
| `SRatRacePauseMenu` | `SCompoundWidget` | `SRatRacePauseMenu.h/.cpp` | Modal pause menu (`Resume` / `Main Menu` → `Confirm Exit` / `Cancel`) supporting mouse, keyboard, and gamepad |
| `RatRaceMatchScoring` | Namespace | `RatRaceMatchScoring.h` | Pure helper `FindWinners(Scores)` returning single winner, tied winners, or empty when max score is `0` |

---

## 3. High-Level Architecture

```mermaid
flowchart TB
    GI["UCoopGameInstance<br/>(Lobby, Media, RandomMatch State)"]
    Cat["RatRaceMiniGames Catalog<br/>& FRatRaceShuffleBag"]
    Lobby["URatRaceLobbySubsystem<br/>(WBP_MainMenu + InputProcessor)"]
    Router["FRatRaceGamepadRouter<br/>(Slate IInputProcessor)"]
    PC["ARatRacePlayerController [0..3]<br/>(Runtime Enhanced Input)"]
    Char["ARatRaceCharacter<br/>(Body, Indicators, Movement)"]
    Tail["URatRaceTailComponent<br/>(Grab, Pull, Orientation)"]
    GM["ARatRaceGameMode<br/>(Base Lifecycle, Scoring, Pause)"]
    Plague["ARatRacePlagueMode<br/>(L_PlagueRat)"]
    Tug["ARatRaceTugMode<br/>(L_TugOfWar)"]
    Paws["ARatRaceCatPawsHazard<br/>(6-Slot Wave Pool)"]
    Arena["ARatRaceArenaBuilder<br/>/ ARatRaceTugArena"]
    HUD["ARatRaceHUD (Player 0)<br/>SRatRaceMatchHUD + SRatRacePauseMenu"]

    GI --> Cat
    GI --> Lobby
    Lobby --> GI
    Router --> PC
    PC --> Char
    Char --> Tail
    GM --> Plague
    GM --> Tug
    GM --> Paws
    GM --> Arena
    GM --> HUD
    GI -.->|Survives OpenLevel| GM
    PC -.->|Interact / Pause / QTE| GM
```

---

## 4. Lobby-to-Match Lifecycle

```mermaid
sequenceDiagram
    participant U as Players (2–4)
    participant W as WBP_MainMenu
    participant L as URatRaceLobbySubsystem
    participant G as UCoopGameInstance
    participant M as Arena GameMode
    participant H as ARatRaceHUD

    U->>W: Open L_MainMenu
    L->>W: AttachToMainMenu (IsInViewport check)
    U->>L: Join (2–4) & Toggle Ready
    L->>G: TryJoinNextPlayer / SetPlayerReady
    U->>L: Select Mini-Game Card OR Random Match (M)
    U->>L: Start Match
    L->>G: ConfirmLobbyRoster + OpenLevel(Arena)
    M->>G: ResolveTargetPlayerCount (keep confirmed roster)
    M->>H: Mount SRatRaceMatchHUD (Player 0 only)
    M->>M: StartRoundCountdown → StartRound
```

---

## 5. Match State Machine

```mermaid
stateDiagram-v2
    [*] --> Countdown: StartMatch / NextRound
    Countdown --> Playing: CountdownDuration (3s)
    Playing --> RoundResults: Timer 0s OR ≤1 Alive
    RoundResults --> Countdown: CurrentRound < TotalRounds (Single Mode)
    RoundResults --> MapTravel: Random Match Next Round
    MapTravel --> Countdown: OpenLevel(Next Arena)
    RoundResults --> MatchResults: Final Round Finished
    MatchResults --> Countdown: Rematch (Space / A)
    MatchResults --> MainMenu: Return (M / Esc / B)
    Countdown --> Paused: Pause (Esc / Start)
    Playing --> Paused: Pause (Esc / Start)
    RoundResults --> Paused: Pause (Esc / Start)
    Paused --> Countdown: Resume (if paused in Countdown)
    Paused --> Playing: Resume (if paused in Playing)
    Paused --> RoundResults: Resume (if paused in RoundResults)
    Paused --> MainMenu: Confirm Exit
    MainMenu --> [*]
```

---

## 6. Random Match Map Travel

```mermaid
flowchart LR
    L["Lobby: Random Match (M)"] --> S["BeginRandomMatchState()<br/>BuildRotationPool → FRatRaceShuffleBag"]
    S --> R1["Round 1 Map<br/>OpenLevel(Draw 1)"]
    R1 --> C1["CommitRandomMatchRoundScores(1)<br/>AdvanceRandomMatchRound(1)"]
    C1 --> R2["Round 2 Map<br/>OpenLevel(Draw 2)"]
    R2 --> C2["CommitRandomMatchRoundScores(2)<br/>AdvanceRandomMatchRound(2)"]
    C2 --> R3["Round 3 Map<br/>OpenLevel(Draw 3)"]
    R3 --> C3["CommitRandomMatchRoundScores(3)<br/>FinishRandomMatchState()"]
    C3 --> MR["MatchResults<br/>(Cumulative Scores & Winners)"]
    MR -->|Rematch| SR["RestartRandomMatch()<br/>Keep Roster, Reset Scores, Reshuffle"]
    SR --> R1
    MR -->|Menu| RM["ResetLobbyForMainMenu()<br/>ClearRandomMatchState()"]
```

---

## 7. Input Handling

```mermaid
flowchart LR
    Dev["Gamepad / Keyboard"] --> Pre["FRatRaceGamepadRouter<br/>(Slate IInputProcessor)"]
    Pre -->|"Pause / IgnoreInput()"| UI["SRatRacePauseMenu<br/>(Slate Focus)"]
    Pre -->|"Active Gameplay"| VP["UGameViewportClient<br/>(Maps Device → ULocalPlayer)"]
    VP --> PC["ARatRacePlayerController<br/>(Enhanced Input Subsystem)"]
    PC -->|"IA_Move / IA_Jump"| Move["ARatRaceCharacter<br/>(Camera-Relative Movement)"]
    PC -->|"IA_Grab (E / RT)"| Hook{"GameMode::<br/>HandleInteractActionStarted()"}
    Hook -->|"Consumed (Plague Bite)"| Bite["ARatRacePlagueMode::TryPlagueBite"]
    Hook -->|"Not Consumed"| Tail["URatRaceTailComponent::TryGrab / Release"]
    PC -->|"TugMappingContext"| QTE["ARatRaceTugMode::SubmitCue"]
    PC -->|"IA_Pause (bTriggerWhenPaused)"| Pause["ARatRaceGameMode::TogglePauseMenu"]
```

---

## 8. Tail Grab Lifecycle

```mermaid
stateDiagram-v2
    [*] --> Idle: Tick Disabled
    Idle --> Holding: TryGrab() succeeds<br/>(Alive, Unheld, ≤100 uu)
    Holding --> Pulling: Tick Enabled<br/>Suspend bOrientRotationToMovement<br/>on Both Rats
    Pulling --> Pulling: Grabber faces held rat<br/>Held rat faces tail-first<br/>ApplyPull (Slack 120, Break 500)
    Pulling --> Idle: Release (E/RT Up)
    Pulling --> Idle: Distance > 500 uu
    Pulling --> Idle: Elimination / UnPossess / EndPlay
    Pulling --> Idle: Pause / Round End / Bite Consumes
    note right of Idle: Restore bOrientRotationToMovement<br/>on Both Participants
```

---

## 9. Timer Lifecycle, Pause & State Cleanup

- **Game-World Timers:** Match phases (`PhaseTimerHandle`, `RoundTimerHandle`), Cat Paws wave/slot timers (`WaveTimerHandle`, `StateTimerHandle`), Plague Rat stun/cooldown timers (`StunTimerHandle`, `BiteCooldownTimerHandle`), and Tug of War elapsed clock (`GetWorld()->GetTimeSeconds()`) are all paused automatically by `UGameplayStatics::SetGamePaused(true)`.
- **Round Transitions:** Derived modes clear active hazards, plague/stun/speed modifiers, tail links, and orientation overrides in `EndRoundGameplay()` and `ResetPlayersForRound()`.
- **Return to Main Menu (`PrepareForMainMenuReturn()`):**
  1. Stops Cat Paws hazards and clears GameMode timers.
  2. Unregisters `FRatRaceGamepadRouter` and device-connection delegate.
  3. Unmounts `SRatRaceMatchHUD` and `SRatRacePauseMenu` cleanly.
  4. Removes Enhanced Input mapping contexts and releases tail grabs on all controllers.
  5. Calls `UCoopGameInstance::ResetLobbyForMainMenu()` to drop extra `ULocalPlayer` instances (`1..N-1`), clear readiness/selection/confirmed roster, and clear `RandomMatch` state.
  6. Restores `UIOnly` cursor/viewport flags for `L_MainMenu`.

---

## 10. Mode Isolation

Each mini-game inherits from `ARatRaceGameMode` and overrides only the hooks it needs (`ConfigureArenaBuilder`, `BeginRoundGameplay`, `EndRoundGameplay`, `OnBeforeAwardRoundPoints`, `OnMatchReset`, `ResetPlayersForRound`, `GetSpawnTransform`, `BuildRoundResultsSummary`, `PopulateModeHudState`, `HandleInteractActionStarted`, `CanPlayerUseTailGrab`, `CanPlayerMoveOrJump`).

- `ARatRaceCatPawsHazard` is spawned **only** in base `Cat Paws` (`L_RatRace`).
- Plague markers, speed multipliers, and bite handling exist **only** in `ARatRacePlagueMode` (`L_PlagueRat`).
- Tug platforms, QTE `TugMappingContext`, and outward orientation lock exist **only** in `ARatRaceTugMode` (`L_TugOfWar`).
