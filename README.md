<div align="center">

<img src="RatRace.png" alt="RatRace Icon" width="128" />

# RatRace

**A local shared-screen multiplayer party game built with Unreal Engine 5.7.4**

*Playable Alpha / Early Preview — `v0.1.0-alpha.3` (Windows x64 Development Build)*

[Download Latest Windows Release](https://github.com/SerebryanskyKD/RatRace/releases/tag/v0.1.0-alpha.3) · [Wiki](https://github.com/SerebryanskyKD/RatRace/wiki) · [Documentation](docs/GAME_DESIGN.md) · [Issues](https://github.com/SerebryanskyKD/RatRace/issues)

</div>

---

## Game Overview

**RatRace** is a local multiplayer party game for **2–4 players** sharing a single screen (no splitscreen). Players control colored rats competing in short, fast-paced mini-games for survival points. Matches can be played by choosing an individual mini-game directly from the lobby or as a three-round **Random Match** rotation across all available arenas.

The project is currently a **Playable Alpha / Early Preview** prepared for demonstration on December 22, 2026. It is not a finished commercial product.

## Key Features

- **Local shared-screen multiplayer** for **2–4 players** with distinct colors (Red, Blue, Green, Yellow) and no splitscreen.
- **Three playable mini-games** on dedicated arenas: **Cat Paws**, **Plague Rat**, and **Tug of War**.
- **Individual mini-game selection** directly from the main menu lobby (placeholder cards 4–5 remain locked).
- **Random Match mode** that rotates all three mini-games across a 3-round match using a no-immediate-repeat shuffle bag.
- **Shared cumulative scoring** with tie/joint-winner support and a final match results screen.
- **Pause menu and rematch support** (`Esc` / `Start` to pause with confirmed return to main menu; `Space` / `A` for rematch preserving the roster).
- **Persistent roster across arena transitions** when rotating between maps, plus clean lobby reset when returning to the main menu.
- **Integrated-graphics optimization** tuned for DirectX 12 on AMD Radeon 780M (FXAA, 2-cascade CSM, single-capture SkyLight; Lumen, TSR, Ray Tracing, VSM, Substrate, and Motion Blur disabled).
- **Packaged Windows x64 prerelease** runnable without Unreal Editor.

## Screenshots

Gameplay screenshots from Windows x64 Development v8 are queued for manual capture in [`docs/images/`](docs/images/README.md). Only genuine in-game captures will be added; see the [screenshot checklist](docs/images/README.md) for the planned views (Main Menu, Lobby, Cat Paws, Plague Rat, Tug of War, Random Match, Match Results, and Pause Menu).

## Available Mini-Games

| Mini-Game | Map | Round Duration | Core Objective | Scoring |
| --- | --- | --- | --- | --- |
| **Cat Paws** | `L_RatRace` | 60 s | Dodge escalating multi-paw waves (`1 → 2 → 2 → 3` paws per wave) after `1.0 s` non-damaging warnings; tail grabbing is enabled. | `+1 pt` to each surviving rat (timeout or last survivor) |
| **Plague Rat** | `L_PlagueRat` | 30 s | One random rat starts plagued (`+20%` speed, `720 uu/s`). Bite another rat (`E` / `RT`) to pass the plague with stun (`1.0 s`) and cooldown (`1.25 s`). | `+1 pt` to each healthy rat at `0 s`; plagued rat eliminated |
| **Tug of War** | `L_TugOfWar` | 30 s | Hit individual QTE prompts to pull outward away from the central pit. Inner platform sections drop at `10 s` and `20 s`; outer section stays. | `+1 pt` to survivors (or last remaining player); `0 pts` if all fall simultaneously |

See [Game Design Document](docs/GAME_DESIGN.md) for full rules, parameters, and diagrams.

## Random Match

Select **Random Match (`M`)** in the lobby to play a 3-round match across all three arenas:

- Draws from a **shuffle bag (`FRatRaceShuffleBag`)** built from the mini-game catalog (`Cat Paws`, `Plague Rat`, `Tug of War`).
- Every available mini-game appears **once** in a standard 3-round match with no immediate repeats across cycle boundaries.
- Transitions between `L_RatRace`, `L_PlagueRat`, and `L_TugOfWar` while preserving player count, colors, and cumulative scores.
- Updates HUD title, rules, controls hints, and isolates each mini-game's mechanics cleanly.
- Rematch preserves the current roster/colors, resets scores, and reshuffles the order; returning to the main menu resets the lobby.

## Local Multiplayer

- Supports **2–4 local players** configured in the main menu lobby (`L_MainMenu`) before entering a match.
- Direct launch of an arena map in Unreal Editor defaults to 4 players for testing.
- Uses a single shared camera (`ARatRaceArenaBuilder::GetArenaCamera`) with splitscreen disabled (`bUseSplitscreen=False`).
- Gamepad device routing (`FRatRaceGamepadRouter`) maps connected controllers to local players; keyboard movement defaults to **Player 1** (with independent QTE key rows for all 4 players in Tug of War).
- **Important:** Physical gamepads have **not** been manually verified on hardware (tracked in [#5](https://github.com/SerebryanskyKD/RatRace/issues/5) and [#20](https://github.com/SerebryanskyKD/RatRace/issues/20)).

## Download and Installation

### Latest Windows Prerelease

- **Release:** [RatRace v0.1.0-alpha.3 — Gameplay & Balance Update](https://github.com/SerebryanskyKD/RatRace/releases/tag/v0.1.0-alpha.3)
- **Download:** [`RatRace-v0.1.0-alpha.3-Windows-x64.zip`](https://github.com/SerebryanskyKD/RatRace/releases/download/v0.1.0-alpha.3/RatRace-v0.1.0-alpha.3-Windows-x64.zip)
- **Archive Size:** `416,619,088` bytes (`397.32 MiB`)
- **Configuration:** Windows x64 `Development` build (not `Shipping`)
- **SHA256:** `fa2093b3239921bde499e5ee91c6f4ae291cbd2d9cfafe679e9863852a2d56d5`

### Quick Start

1. Download `RatRace-v0.1.0-alpha.3-Windows-x64.zip`.
2. *(Optional)* Verify the SHA256 checksum in PowerShell:
   ```powershell
   Get-FileHash .\RatRace-v0.1.0-alpha.3-Windows-x64.zip -Algorithm SHA256
   ```
3. Extract the **entire** ZIP archive, keeping its folder structure intact.
4. Launch `RatRace.exe`.

For building from source, see [Build Instructions](docs/BUILD.md).

## Controls

| Action | Keyboard (Player 1, unless noted) | Gamepad (Per Player) |
| --- | --- | --- |
| Move | `W` `A` `S` `D` | Left Stick |
| Jump / Rematch (Results) | `Space` | `A` / Cross |
| Tail Grab (Hold) / Plague Bite (Press) | `E` | `RT` / `R2` |
| Tug of War QTE | P1 `F`/`G`/`H` · P2 `U`/`I`/`O` · P3 `J`/`K`/`L` · P4 `1`/`2`/`3` | `X` / `Y` / `A` |
| Pause / Resume | `Esc` | `Start` |
| Return to Menu (Match Results) | `M` / `Esc` | `B` / Circle |
| Lobby Actions | `J` Join · `1`–`4` / `R` Ready · `Backspace`/`Del` Leave · `M` Random Match | `A`/`Start` Join/Start · `Y` Ready · `B` Leave |

See [Controls & Lobby Reference](docs/CONTROLS.md) for complete input details and caveats.

## System Requirements

Minimum hardware requirements have **not** been formally benchmarked across a wide matrix of PCs. The current Windows build has been profiled on the following reference laptop:

| Component | Reference System (Tested) |
| --- | --- |
| OS | Windows 11 Home (64-bit) |
| CPU | AMD Ryzen 7 8845H (8C/16T) |
| GPU | AMD Radeon 780M integrated graphics (DirectX 12, SM6) |
| RAM | 32 GB (27.8 GB visible to OS) |
| Storage | ~1 GB extracted (compressed ZIP is ~397 MiB) |

See [Performance Report](docs/PERFORMANCE.md) for exact FPS, 1% lows, GPU frame times, and methodology notes.

## Technology Stack

- **Engine:** Unreal Engine `5.7.4`
- **Platform:** Windows x64 (`DirectX 12`, `SM6`)
- **Gameplay & Core:** C++ (`RatRace` runtime module)
- **UI & Menus:** Slate (`SRatRaceMatchHUD`, `SRatRacePauseMenu`), UMG / Blueprint (`WBP_MainMenu`, `WBP_MiniGameCard`, `BP_MainMenuBootstrap`)
- **Input:** Enhanced Input (runtime-constructed `UInputAction` and `UInputMappingContext`), custom Slate gamepad preprocessor (`FRatRaceGamepadRouter`)
- **Packaging:** Unreal Automation Tool (`BuildCookRun`), Pak + IoStore + compression, Git LFS for binary assets

## Development Status

**Current Stage:** Playable Alpha / Early Preview (`v0.1.0-alpha.3`, Windows build `v8`, PR [#30](https://github.com/SerebryanskyKD/RatRace/pull/30)).

| Verification Suite | Result | Notes |
| --- | --- | --- |
| UE Automation (`RatRace`) | **55/55 passed** | 21 clean, 34 with known test-harness / negative-path warnings, 0 failed |
| Manual Acceptance (Windows v8) | **37/37 passed** | Plague Rat 8/8, Cat Paws 10/10, Tug of War 5/5, Tail Grab 7/7, Regressions 7/7 |
| Packaged DX12 Smoke Tests | **4/4 passed** | `L_MainMenu`, `L_RatRace`, `L_PlagueRat`, `L_TugOfWar` (`ExitCode=0`) |
| GitHub Issues | **17 closed / 9 open** | 26 total issues tracked |

## Documentation and Wiki

- **[GitHub Wiki](https://github.com/SerebryanskyKD/RatRace/wiki)** — concise player and developer navigation hub.
- **Core Guides:**
  - [Game Design Document](docs/GAME_DESIGN.md)
  - [Controls & Lobby](docs/CONTROLS.md)
  - [Technical Architecture](docs/ARCHITECTURE.md)
  - [Build & Packaging](docs/BUILD.md)
  - [Testing & QA](docs/TESTING.md)
  - [Performance Report](docs/PERFORMANCE.md)
- **Project Records:**
  - [Changelog](CHANGELOG.md) · [Contributing](CONTRIBUTING.md)
  - [Project State (RU)](docs/PROJECT_STATE.md) · [Roadmap (RU)](docs/ROADMAP.md) · [Tasks (RU)](docs/TASKS.md) · [Bugs (RU)](docs/BUGS.md)
  - [Asset Registry (RU)](docs/ASSET_REGISTRY.md) · [Development Environment (RU)](docs/ENVIRONMENT.md) · [Development Log (RU)](docs/DEVELOPMENT_LOG.md)
  - [Original Russian GDD](docs/GDD/Дизайн-документ.md)

## Known Limitations

- Physical gamepads have **not** been manually verified on hardware ([#5](https://github.com/SerebryanskyKD/RatRace/issues/5), [#20](https://github.com/SerebryanskyKD/RatRace/issues/20)).
- Characters and arenas currently use simplified UE basic-shape primitives without skeletal walking animations ([#24](https://github.com/SerebryanskyKD/RatRace/issues/24)).
- Only three mini-games are implemented; additional planned mechanics such as tail-grab stun ([#18](https://github.com/SerebryanskyKD/RatRace/issues/18)) and carried items ([#26](https://github.com/SerebryanskyKD/RatRace/issues/26)) are out of scope for the current release.
- Performance data is confirmed on a single reference laptop; results on other hardware are not guaranteed.
- Published alpha downloads use the `Development` configuration, not `Shipping`.
- Legacy prototype Blueprint/input assets in `Content/coop/` and historical editor log warnings remain to be triaged ([#14](https://github.com/SerebryanskyKD/RatRace/issues/14), [#15](https://github.com/SerebryanskyKD/RatRace/issues/15)).

## Contributors / Credits

Maintained in the [SerebryanskyKD/RatRace](https://github.com/SerebryanskyKD/RatRace) repository. Please check the repository commit history for individual authorship records.

## License

No license file is currently present in this repository (`LICENSE` not configured). All rights are reserved by the repository owners unless a license is explicitly added.
