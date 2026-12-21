# Controls & Lobby Reference

All bindings below are verified directly against `ARatRacePlayerController`, `URatRaceLobbySubsystem`, `SRatRacePauseMenu`, and `ARatRaceTugMode`.

> **Hardware verification note:** Keyboard controls and automated Enhanced Input paths are verified (`55/55` UE Automation, `37/37` Windows v8 manual acceptance). **Physical gamepads: Not manually verified** due to lack of physical controllers during testing ([#5](https://github.com/SerebryanskyKD/RatRace/issues/5), [#20](https://github.com/SerebryanskyKD/RatRace/issues/20)).

---

## 1. Gameplay Controls (Shared)

| Action | Keyboard (Player 1 only) | Gamepad (Per Local Player) | Notes |
| --- | --- | --- | --- |
| Move | `W` `A` `S` `D` | Left Stick (`Gamepad_Left2D`, radial deadzone `0.2`) | Relative to shared camera yaw |
| Jump | `Space` | `A` / Cross (`Gamepad_FaceButton_Bottom`) | Also triggers **Rematch** on `MatchResults` |
| Tail Grab (Hold) | `E` | `RT` / `R2` (`Gamepad_RightTrigger`) | Hold near opponent's tail; release to drop |
| Tail Release | Release `E` | Release `RT` / `R2` | Also releases automatically on break distance, elimination, pause, or round end |
| Plague Rat Bite | `E` | `RT` / `R2` | Consumes entire button hold so releasing never triggers a tail grab |
| Pause / Resume | `Esc` | `Start` (`Gamepad_Special_Right`) | Available during `Countdown`, `Playing`, and `RoundResults` (`bTriggerWhenPaused = true`) |
| Return to Main Menu (Results) | `M` or `Esc` | `B` / Circle (`Gamepad_FaceButton_Right`) | Active on `MatchResults` screen |

> **Single-keyboard limitation:** Full movement, jump, and interact controls (`WASD` / `Space` / `E`) are routed exclusively to **Player 1** (`bKeyboardForFirstPlayer`). Players 2–4 cannot simultaneously move around the arena from the same keyboard. The only mini-game where all four players can play simultaneously on one keyboard is **Tug of War** (using its four dedicated QTE key rows).

---

## 2. Mini-Game-Specific Controls

### Cat Paws (`L_RatRace`)
- Full movement (`WASD` / Left Stick), jump (`Space` / `A`), and tail grab (`E` / `RT`).

### Plague Rat (`L_PlagueRat`)
- Full movement and jump.
- **`E` / `RT` as Plague Rat:** attempts a close-range bite (`175 uu` radius). Consumes the press so no tail grab occurs right after transferring the role.
- **`E` / `RT` as Healthy Rat:** tail grab remains available.
- **When Stunned (`1.0 s`):** movement, jumping, biting, and grabbing are temporarily locked.

### Tug of War (`L_TugOfWar`)
Movement, jumping, and tail grabbing are disabled. Each player responds only to their own QTE prompts (held repeats are ignored):

| Player | Cue 1 | Cue 2 | Cue 3 |
| --- | :---: | :---: | :---: |
| Player 1 (Red) | `F` | `G` | `H` |
| Player 2 (Blue) | `U` | `I` | `O` |
| Player 3 (Green) | `J` | `K` | `L` |
| Player 4 (Yellow) | `1` | `2` | `3` |
| Any Gamepad | `X` / Square | `Y` / Triangle | `A` / Cross |

---

## 3. Tail Grab Behavior & Orientation

Tail grabbing is implemented in `URatRaceTailComponent` using character movement input and rotation interpolation (**no skeletal animation** or physics constraints):

- **Grab:** Press and hold `E` / `RT` within `100 uu` of an unheld, alive opponent's tail tip.
- **Orientation:** While holding a tail, automatic `bOrientRotationToMovement` is suspended on **both** characters:
  - The **grabbing rat** smoothly rotates to face the **held rat** and walks **backward** while pulling away. Player directional input is **not inverted**.
  - The **held rat** stays oriented **tail-first** toward the grabber.
- **Release & Recovery:** Normal `bOrientRotationToMovement` is restored immediately when the button is released, distance exceeds `500 uu`, either participant is eliminated, a Plague Rat bite consumes the interact press, the round ends, or the match resets.

---

## 4. Main Menu & Lobby Controls

Integrated into `WBP_MainMenu` (`Page_Levels`) by `URatRaceLobbySubsystem`.

| Action | Keyboard | Gamepad | UI Button |
| --- | --- | --- | --- |
| Join Next Player (up to 4) | `J` | `A` / `Start` (joins new pad or confirms) | `Join Player` |
| Toggle Ready / Not Ready | `1`–`4` (slot index) · `R` (P1) | `Y` / Triangle | Slot `Ready` / `Cancel` |
| Leave Player | `Backspace` / `Delete` (last non-host) | `B` / Circle | Slot `Leave` (P2–P4) |
| Select Mini-Game | Click card (`Cat Paws`, `Plague Rat`, `Tug of War`) | — | Mini-Game Cards 1–3 |
| Toggle Random Match | `M` | — | `Random Match (M)` |
| Start Match | — (click button when 2–4 ready) | `Start` (when ready) | `Start Match` |
| Back to Main Page | `Esc` | `B` / Circle | `Back` |

> Cards 4 and 5 in `WBP_MainMenu` are disabled placeholders with empty map paths.

---

## 5. Pause Menu Controls (`SRatRacePauseMenu`)

| Action | Keyboard | Gamepad |
| --- | --- | --- |
| Open / Close Pause | `Esc` | `Start` / `B` |
| Navigate Options | `W` / `S` / `Up` / `Down` / `Tab` | D-Pad Up/Down · Left Stick Up/Down |
| Confirm Option (`Resume` / `Main Menu` / `Confirm Exit` / `Cancel`) | `Enter` / `Space` | `A` / Cross |
| Mouse | Direct click on option buttons | — |

---

## 6. Multiplayer Setup Summary

1. Launch `RatRace.exe` (`L_MainMenu`).
2. Open the mini-game selection / lobby screen.
3. Connect controllers (if using gamepads) and join 2–4 players (`J`, `Join Player`, or gamepad join).
4. Pick a mini-game card **or** select `Random Match (M)`.
5. Mark all joined players **Ready** (`Start Match` stays locked until at least 2 players are joined and every player is ready).
6. Click `Start Match` (or press `Start` on gamepad).

> **Note:** Gamepad routing (`FRatRaceGamepadRouter`) forwards gamepad events directly to `UGameViewportClient` so local players 2–4 do not lose events due to Slate focus. When `IgnoreInput()` is active (such as inside the pause menu), events pass through to Slate UI. Direct manual testing with multiple physical controllers remains pending ([#5](https://github.com/SerebryanskyKD/RatRace/issues/5), [#20](https://github.com/SerebryanskyKD/RatRace/issues/20)).
