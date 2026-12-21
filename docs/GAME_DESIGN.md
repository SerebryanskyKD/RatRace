# RatRace — Game Design Document

> **Status:** Living document synchronized with `v0.1.0-alpha.3` (Windows build `v8`, December 21, 2026).
> Implemented mechanics reflect verified C++ source code. Planned or unapproved items are explicitly labeled **Proposed** or **TBD**.
> The original Russian working design document is preserved at [`docs/GDD/Дизайн-документ.md`](GDD/Дизайн-документ.md).

---

## 1. Game Overview

**RatRace** is a local shared-screen party game where 2–4 players control colored rats competing inside tabletop/box-themed arenas across short mini-games. Players earn points by outlasting opponents, escaping hazards, passing roles, or executing timed prompts.

| Field | Value |
| --- | --- |
| Title | RatRace |
| Genre | Local Multiplayer Party Game |
| Players | 2–4 local players, single shared screen (no splitscreen) |
| Target Audience | Friends and family looking for quick, readable local couch competition (*TBD: formal age rating / market positioning*) |
| Platforms | Windows x64 (implemented); other platforms *TBD* |
| Current Release Status | Playable Alpha / Early Preview (`v0.1.0-alpha.3`, Development build) |
| Target Tone | Friendly, playful, warm, lighthearted competition |

---

## 2. Game Concept

Players are mice/rats competing in bite-sized, easy-to-learn mini-games with a low barrier to entry. Every mini-game communicates its objective on screen during a short countdown and resolves quickly so groups can run multiple matches back-to-back. The thematic goal in the GDD is surviving challenges and earning cheese as the victory symbol (*cheese victory presentation is Proposed / not yet implemented in 3D*, see [#24](https://github.com/SerebryanskyKD/RatRace/issues/24)).

---

## 3. Core Gameplay Loop

### Match Level

1. **Main Menu & Lobby (`L_MainMenu`):** Players join (2–4 participants), toggle readiness, and select either a specific mini-game card or **Random Match**.
2. **Arena Load:** The selected map loads with the confirmed roster, player colors, and shared camera.
3. **Countdown (`3 s`):** Round title, short rules, and controls hint display while movement is locked.
4. **Playing:** Active mini-game loop runs until its timer expires or an early-end condition triggers.
5. **Round Results (`3 s`):** Awards points, displays survivors/outcome, and updates cumulative totals.
6. **Next Round or Match Results:** Repeats until `TotalRounds` complete (default `3`), then shows match winner(s) or a tie.
7. **Post-Match:** Players may start a **Rematch** (preserving roster/colors, resetting scores) or return to the **Main Menu** (resetting the lobby).

---

## 4. Match Structure

| Parameter | Default Value | Notes |
| --- | --- | --- |
| Player Count | 2–4 | Enforced by lobby (`MinPlayers = 2`, `MaxPlayers = 4`); direct editor launch defaults to 4 |
| Rounds per Match | 3 | Single mini-game repeats 3 rounds on its arena; Random Match runs 1 round per distinct mini-game |
| Countdown Duration | `3.0 s` | `ARatRaceGameMode::CountdownDuration` |
| Round Results Display | `3.0 s` | `ARatRaceGameMode::ResultsDuration` |
| Pause Support | Yes (`Esc` / `Start`) | Freezes game world, timers, and hazards during `Countdown`, `Playing`, and `RoundResults` |

---

## 5. Local Multiplayer

- All 2–4 players share a single fixed angled top-down camera (`CameraPitch = -55°`, `CameraFOV = 60°`, auto-fit `92%` margin for 16:9). Splitscreen is forcefully disabled.
- Player colors are assigned consistently from lobby to arena:
  - **Player 1:** Red `(0.90, 0.05, 0.05)`
  - **Player 2:** Blue `(0.05, 0.20, 0.90)`
  - **Player 3:** Green `(0.05, 0.75, 0.10)`
  - **Player 4:** Yellow `(0.95, 0.80, 0.05)`
- Gamepads map to local players via `IPlatformInputDeviceMapper` and `FRatRaceGamepadRouter`. Keyboard controls default to Player 1, except in **Tug of War**, where each player has a dedicated 3-key QTE row.
- Single-player mode (1 rat) is **not** supported (`ClampMin = 2`).

---

## 6. Player Interaction

### Movement and Jumping *(Implemented)*

- Character class: `ARatRaceCharacter` (`ACharacter` + `UCharacterMovementComponent`).
- Base walk speed: **`600 uu/s`** (`WalkSpeed`).
- Jump velocity: **`700 uu/s`** (`JumpVelocity`).
- Air control: **`0.6`** (`AirControlAmount`).
- Gravity scale: **`1.5`** (`GravityScaleAmount`).
- Rotation rate: **`720°/s`** yaw (`TurnRateYaw`).
- Movement direction is relative to the shared camera's yaw.

### Tail Grabbing *(Implemented — Stun Proposed in #18)*

Available in **Cat Paws** and for **healthy rats in Plague Rat** (disabled in **Tug of War** and for eliminated/stunned players).

- Hold **`E`** (keyboard Player 1) or **`RT` / `R2`** (gamepad) to grab the nearest opponent's tail tip within `100 uu` of the grabber's mouth offset `(60, 0, -70)`.
- Pull is implemented via additive `AddMovementInput` (no physics constraints):
  - `SlackLength = 120 uu`
  - `PullRampLength = 150 uu`
  - `MaxPullStrength = 2.0`
  - `GrabberRecoil = 0.5`
  - `BreakDistance = 500 uu`
- **Orientation behavior (v8):** While holding a tail, `bOrientRotationToMovement` is suspended on both rats. The **grabber faces the held rat** and walks backward smoothly when pulling (input is **not** inverted); the **held rat stays oriented tail-first** toward the grabber.
- Standard orientation restores automatically on release, break distance, elimination of either participant, pause/bite consumption, round end, or rematch.
- *Current limitation:* Tail meshes are rigid cylinders driven by actor movement and rotation — **no skeletal animation** is implemented. Tail-grab stun/recovery/immunity remains **Proposed** ([#18](https://github.com/SerebryanskyKD/RatRace/issues/18)).

### Item Pickup & Carry *(Proposed / Not Implemented)*

Defined in the original GDD for future delivery objectives and tracked in [#26](https://github.com/SerebryanskyKD/RatRace/issues/26). States (ground/held, drop on stun) and movement restrictions are **TBD**.

---

## 7. Scoring and Winning Conditions

- **Per-Round Scoring:** Awarded once per round via `ARatRaceGameMode::AwardRoundPoints()` to every non-eliminated participant (`+1` point each).
- **Early Round End:** Triggered automatically when `AlivePlayerCount <= 1`.
- **Match Winner(s):** Calculated by `RatRaceMatchScoring::FindWinners(Scores)`. Highest positive total wins; multiple tied leaders produce a **joint win** (`Player X and Player Y tie`). If all scores are `0`, `No winner` is reported.
- **Extended Scoring / Tie-Breaker Rounds:** *TBD / Proposed* (currently ties remain joint victories).

---

## 8. Mini-Game Descriptions *(Implemented)*

### 8.1. Cat Paws (`L_RatRace`)

- **Duration:** `60 s` active round.
- **Arena:** `2000 × 3000 uu` procedural floor with low platforms (`ARatRaceArenaBuilder`).
- **Hazard Actor:** `ARatRaceCatPawsHazard` — object pool of up to **`6` simultaneously active zones** reusing non-shadow-casting meshes and shared dynamic materials.
- **Attack Sequence:**
  1. Initial delay after round start: **`1.5 s`** (`FirstAttackDelay`).
  2. Each paw shows a yellow **non-damaging warning telegraph** for **`1.0 s`** (`TelegraphDuration`).
  3. Red **active strike hitbox** triggers for **`0.65 s`** (`ActiveDuration`). Overlapping alive rats are eliminated once.
  4. Multiple paws operate **independently** (one slot can strike while another telegraphs).
- **Strike Footprint:** Length `750–1200 uu`, width `500–750 uu`.
- **Fairness Guarantees:** `MinSafeAreaFraction = 0.35` (≥35% clear arena across all active zones), `MinWaveSafeAreaFraction = 0.50` (≥50% clear per wave).
- **Pause & Cleanup:** All wave and slot timers pause cleanly during the pause menu. All zones hide and reset on round end; difficulty resets to Tier 1 on the next round.
- **Scoring & Early End:** Ends at `60 s` or when `<= 1` rat remains alive. Surviving rats receive `+1` point.

#### Cat Paws Difficulty Escalation

| Round Time | Normalized Progress | Paws per Wave | Wave Interval |
| --- | --- | :---: | :---: |
| `0–15 s` | `0.00 – 0.25` | `1` | `2.5 s` |
| `15–30 s` | `0.25 – 0.50` | `2` | `2.0 s` |
| `30–45 s` | `0.50 – 0.75` | `2` | `1.5 s` |
| `45–60 s` | `0.75 – 1.00` | `3` | `1.0 s` |

```mermaid
flowchart LR
    A["Round Start (0s)<br/>1.5s Delay"] --> B["Spawn Wave<br/>(Stage Paws & Interval)"]
    B --> C["Telegraph (1.0s)<br/>Warning Only — No Damage"]
    C --> D["Active Strike (0.65s)<br/>Eliminates Hit Rats"]
    D --> E{"Pause Active?"}
    E -->|Yes| F["Freeze All Timers"]
    F --> E
    E -->|No| G{"Timer 0s or<br/>≤1 Rat Alive?"}
    G -->|No| B
    G -->|Yes| H["Clear All Zones<br/>Award +1 to Survivors"]
```

```mermaid
xychart-beta
    title "Cat Paws Difficulty Over 60s Round"
    x-axis ["0-15s", "15-30s", "30-45s", "45-60s"]
    y-axis "Paws per Wave / Interval (s)" 0 --> 3.5
    bar [1, 2, 2, 3]
    line [2.5, 2.0, 1.5, 1.0]
```

---

### 8.2. Plague Rat (`L_PlagueRat`)

- **Duration:** `30 s` active round (reduced from `45 s` in `v0.1.0-alpha.3`).
- **Arena:** Dedicated quarantine-crate themed arena (`ARatRacePlagueMode`), 8 randomized open-floor spawn candidates. Cat Paws hazards are completely disabled.
- **Role Selection:** Exactly one random rat starts as the **Plague Rat** when the round begins.
- **Visual Indicators:** Ground toxic ring (`PlagueAuraMesh`), overhead beacon (`PlagueMarkerMesh`), amber stun marker (`StunMarkerMesh`), and a `0.45 s` transfer flash burst. Player body colors remain visible.
- **Speed Bonus:** Active plague rat receives **`+20%` speed** (`PlagueSpeedMultiplier = 1.20`, raising speed from `600` to **`720 uu/s`**). The bonus **never stacks** across transfers, transfers immediately to the new infected rat, and resets to `600 uu/s` (`1.0x`) on the former carrier and at round end.
- **Bite Transfer (`E` / `RT`):** Consumes the full button hold so releasing never accidentally grabs a tail. Transfers plague to the closest healthy rat within **`175 uu`** (3D center-to-center).
- **Stun & Anti-Ping-Pong Cooldown:**
  - Newly infected rat is **stunned for `1.0 s`** (`MaxWalkSpeed = 0`, cannot move, jump, bite, or grab).
  - Bite cooldown of **`1.25 s`** prevents immediate reverse-bites so the former plague rat can escape.
  - Both stun and cooldown were **manually verified in Windows v8** (8/8 checks passed).
- **Ending & Scoring:** At `0 s`, the remaining plagued rat is eliminated (`0 pts`) and **all healthy rats earn `+1` point**.

| Parameter | Value | Source Property |
| --- | --- | --- |
| Round Duration | `30 s` | `ARatRacePlagueMode::RoundDuration` |
| Base Walk Speed | `600 uu/s` | `ARatRaceCharacter::WalkSpeed` |
| Infected Walk Speed | `720 uu/s` (`+20%`) | `PlagueSpeedMultiplier = 1.20f` |
| Bite Radius | `175 uu` | `BiteRadius = 175.f` |
| Post-Bite Stun | `1.0 s` | `BiteStunDuration = 1.0f` |
| Bite Cooldown | `1.25 s` | `BiteCooldownDuration = 1.25f` |
| Transfer Flash | `0.45 s` | `TransferFlashDuration = 0.45f` |

```mermaid
flowchart TD
    S["Round Start (30s)<br/>Random Initial Plague Rat"] --> P["Plague Rat<br/>720 uu/s (+20%)"]
    H["Healthy Rats<br/>600 uu/s"] --> C{"Plague Presses E / RT<br/>within 175 uu?"}
    P --> C
    C -->|Cooldown Active| P
    C -->|Valid Bite| T["Transfer Plague Role<br/>Flash Burst (0.45s)"]
    T --> O["Former Plague → Healthy<br/>Speed Restored (600 uu/s)"]
    T --> N["New Plague → Stunned (1.0s)<br/>& Bite Cooldown (1.25s)"]
    N --> P
    O --> E{"Timer = 0s?"}
    P --> E
    E -->|Yes| W["Plague Eliminated (0 pt)<br/>Healthy Rats (+1 pt each)"]
```

---

### 8.3. Tug of War (`L_TugOfWar`)

- **Duration:** `30 s` active round.
- **Arena:** `ARatRaceTugArena` — individual 3-section platform for each of the 2–4 players, radiating outward from a central pit with a visual shared rope and knot.
- **Orientation (v8):** All rats **face away from the central pit** toward the outer edge of their platform throughout the round. Successful QTEs move players **forward** (outward); wrong or missed QTEs pull players **backward** (toward the pit) **without turning them around**. Normal movement orientation restores on round end/exit.
- **QTE Controls & Timing:**
  - Each player receives an independent sequence of 3 prompts with no immediate repeats.
  - Prompt window: **`1.35 s`** (`CueWindowSeconds`).
  - Gap between prompts: **`0.50 s`** (`CueGapSeconds`).
  - Starting position: `2.45` section lengths from the platform's inner start (`OuterLimit = 2.77`, `InnerLimit = 0.23`).
  - **Success:** moves outward by **`+0.34`** section lengths.
  - **Wrong key or missed prompt:** pulls inward by **`-0.40`** section lengths.
  - Held keys only count on initial press (`IE_Repeat` ignored).
- **Platform Collapse:**
  - **Section 1 (inner):** drops at **`10 s`**.
  - **Section 2 (middle):** drops at **`20 s`**.
  - **Section 3 (outer):** remains solid through **`30 s`**.
- **Scoring & Early End:** Last remaining player wins immediately (`+1 pt`). At `30 s`, all surviving players earn `+1 pt`. If all players fall simultaneously, **no points** are awarded.
- **Key Mappings:** P1 `F / G / H` · P2 `U / I / O` · P3 `J / K / L` · P4 `1 / 2 / 3` · Gamepad `X / Y / A`.

```mermaid
flowchart LR
    T0["0s — Round Start<br/>All 3 Sections Solid<br/>Start Position: 2.45"] --> T10["10s — Section 1 Drops<br/>(Innermost Removed)"]
    T10 --> T20["20s — Section 2 Drops<br/>(Middle Removed)"]
    T20 --> T30["30s — Timeout<br/>Section 3 Remains Solid<br/>Survivors +1 pt"]
    T0 -.->|QTE OK: +0.34 Outward<br/>Wrong/Miss: -0.40 Inward| T10
    T10 -.->|Unsupported Player Falls| E1["Early End if ≤1 Alive"]
    T20 -.->|Unsupported Player Falls| E1
```

---

## 9. Random Match

Random Match (`RatRaceRotation.h/.cpp` + `UCoopGameInstance`) automatically rotates through the catalog (`Cat Paws`, `Plague Rat`, `Tug of War`) over a 3-round match:

- Uses `FRatRaceShuffleBag` so every mini-game in the pool plays **once per cycle** in randomized order, never repeating the last game across cycle boundaries.
- Stores match state in `UCoopGameInstance` (`FRatRaceRotationMatchState`) so roster, player colors, current round, and cumulative scores survive `OpenLevel` map transitions.
- Direct card selection clears Random Match mode so single-mode matches stay on the chosen arena.

See [Random Match in Wiki](https://github.com/SerebryanskyKD/RatRace/wiki/%D0%A1%D0%BB%D1%83%D1%87%D0%B0%D0%B9%D0%BD%D1%8B%D0%B9-%D0%BC%D0%B0%D1%82%D1%87) and [Technical Architecture](ARCHITECTURE.md) for the full map-travel diagram.

---

## 10. UI / UX

- **Main Menu & Lobby (`WBP_MainMenu` + `URatRaceLobbySubsystem`):** Cards for the 3 playable mini-games (cards 4–5 locked), Random Match toggle (`M`), 4 player slots with colors and readiness states, Join / Ready / Leave / Start Match gating.
- **In-Match HUD (`ARatRaceHUD` / `SRatRaceMatchHUD`):** Hit-test-invisible Slate overlay mounted once for local player 0. Shows title, mode badge (`Random Match`), round counter, phase timer, alive count, compact rules, player cards (color, score, role/status), and center overlays for Countdown, Round Results, and Match Results.
- **Pause Menu (`SRatRacePauseMenu`):** Modal overlay (`Resume` / `Main Menu` with `Confirm Exit` / `Cancel`) supporting mouse, keyboard, and gamepad navigation.

---

## 11. Visual Direction & Audio

- **Target Direction (GDD):** Warm, matte 3D aesthetic with yellow-orange palette, angled top-down view (`-55°`), household-object/box arenas, and cheese victory props.
- **Current Implementation:** Procedural arenas built from UE basic shapes with distinct color themes per mini-game (`L_RatRace` warm box, `L_PlagueRat` quarantine crate, `L_TugOfWar` suspended section platforms) and cylinder/cube/tail primitive characters preserving distinct player colors.
- **Menu Media & Audio:** Looping background video (`RatRaceMenuBackground.mp4`) and UI click/ready sound assets packaged as NonUFS/Cooked content. In-match SFX, music, and final 3D models/animations are **Proposed / TBD** ([#24](https://github.com/SerebryanskyKD/RatRace/issues/24)).

---

## 12. Current Limitations & Future Development

- **Not yet verified on hardware:** Physical gamepads ([#5](https://github.com/SerebryanskyKD/RatRace/issues/5), [#20](https://github.com/SerebryanskyKD/RatRace/issues/20)).
- **Placeholder visuals:** Primitive characters and arenas without skeletal animation ([#24](https://github.com/SerebryanskyKD/RatRace/issues/24)).
- **Proposed future scope (no committed dates):**
  - Tail-grab stun, recovery, and post-stun immunity ([#18](https://github.com/SerebryanskyKD/RatRace/issues/18)).
  - Shared item pickup, carry, and stun-drop system ([#26](https://github.com/SerebryanskyKD/RatRace/issues/26)).
  - Full GDD mini-game lineup QA ([#27](https://github.com/SerebryanskyKD/RatRace/issues/27)).
  - Asset/map audit and historical log warning triage ([#14](https://github.com/SerebryanskyKD/RatRace/issues/14), [#15](https://github.com/SerebryanskyKD/RatRace/issues/15)).
  - Shipping build packaging and broader hardware profiling (*TBD*).
