# Changelog

All notable changes to **RatRace** are documented here. Published prereleases use the Windows x64 `Development` build configuration.

---

## [v0.1.0-alpha.3] — 2026-12-21 — Gameplay & Balance Update

Prerelease: [v0.1.0-alpha.3](https://github.com/SerebryanskyKD/RatRace/releases/tag/v0.1.0-alpha.3) · PR [#30](https://github.com/SerebryanskyKD/RatRace/pull/30) · Windows build `v8`

### Changed
- **Plague Rat balance (#23):** Reduced active round duration from `45 s` to `30 s`; increased infected speed bonus from `+12%` (`1.12x`) to `+20%` (`1.20x`, `720 uu/s`); updated HUD and lobby rule descriptions.
- **Cat Paws escalating waves:** Upgraded `ARatRaceCatPawsHazard` to a pooled multi-paw system (up to `6` simultaneous active zones with shared dynamic materials) progressing across 4 stages (`0–15 s`: 1 paw / `2.5 s`, `15–30 s`: 2 / `2.0 s`, `30–45 s`: 2 / `1.5 s`, `45–60 s`: 3 / `1.0 s`), with independent telegraph (`1.0 s`) and strike (`0.65 s`) states and ≥35% guaranteed safe space.
- **Tug of War orientation:** Players now face **away from the central pit** across all 2–4 positions, retain outward orientation when pulled backward, and restore standard movement orientation at round end/exit.
- **Tail grabbing movement:** Grabbing rat now faces the held rat and walks backward smoothly without input inversion; standard orientation restores cleanly on release, break, elimination, pause, or round end.

### Added
- **Regression tests:** Added 4 targeted UE Automation tests (`55/55` total passed; `21` clean, `34` with known test-harness/negative-path warnings).
- **Manual verification:** Windows `v8` accepted (`37/37` passed), including explicit manual verification of Plague Rat stun and anti-ping-pong bite cooldown.

---

## [v0.1.0-alpha.2] — 2026-12-21

Prerelease: [v0.1.0-alpha.2](https://github.com/SerebryanskyKD/RatRace/releases/tag/v0.1.0-alpha.2) · PR [#29](https://github.com/SerebryanskyKD/RatRace/pull/29) · Windows build `v7`

### Added
- **Random Match rotation (#21):** Catalog-driven 3-round rotation (`FRatRaceShuffleBag`) across all three mini-games with no immediate repeats, persistent roster/colors/scores across `OpenLevel`, and `Random Match (M)` lobby toggle.
- **Tug of War mini-game (#22):** Dedicated arena (`L_TugOfWar`), per-player 3-section platforms (sections drop at `10 s` and `20 s`; section 3 stays through `30 s`), independent QTE prompts (`1.35 s` window, `0.50 s` gap), early last-survivor win, joint survivor scoring, and active `Card_MiniGame03` selection.
- **Radeon 780M rendering optimization (#25):** Disabled Lumen GI/Reflections, Ray Tracing, Mesh Distance Fields, Substrate, VSM, SkinCache, and Motion Blur; switched AA from TSR to FXAA; 2-cascade CSM; single-capture `SkyLight`; skipped secondary-player HUD ticks; reduced IoStore size from `268.22 MiB` to `212.81 MiB`.

### Verified
- `51/51` UE Automation tests passed; `4/4` packaged DX12 smoke checks passed; Windows `v7` manual acceptance `18/18` passed.

---

## [v0.1.0-alpha.1] — 2026-12-20

Prerelease: [v0.1.0-alpha.1](https://github.com/SerebryanskyKD/RatRace/releases/tag/v0.1.0-alpha.1) · PR [#28](https://github.com/SerebryanskyKD/RatRace/pull/28) · Windows build `v4`

### Added
- **Cat Paws (`L_RatRace`):** Telegraph-to-strike arena survival with tail grabbing, movement, jumping, elimination, and survivor scoring.
- **Plague Rat (`L_PlagueRat`):** Dedicated arena with random initial infected role, bite transfer (`E` / `RT`), stun, cooldown, visual indicators, and healthy survivor scoring.
- **Local multiplayer & lobby (2–4 players):** Runtime lobby integrated into `WBP_MainMenu`, player join/leave/ready gating, distinct colors, and gamepad router (`FRatRaceGamepadRouter`).
- **Match HUD & lifecycle:** Slate `SRatRaceMatchHUD`, round countdown/results/match results (winner & ties), rematch (`Space` / `A`), return to main menu with full lobby reset, and modal pause menu (`SRatRacePauseMenu`, `Esc` / `Start`).
- **Packaging & media fixes:** IoStore map-path validation and GC-safe relative path for `RatRaceMenuBackground.mp4`.

### Verified
- `40/40` UE Automation tests passed; Windows `v4` manual acceptance `29/31` passed (`2` unverified physical gamepad checks).
