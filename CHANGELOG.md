# Changelog

All notable changes to **RatRace** are documented here. Published prereleases use the Windows x64 `Development` build configuration. Where implementation commit dates differ from release publication dates, both are noted.

---

## [Unreleased]

- Expanded public English documentation (`README.md`, `CHANGELOG.md`, `CONTRIBUTING.md`, `docs/GAME_DESIGN.md`, `docs/CONTROLS.md`, `docs/ARCHITECTURE.md`, `docs/BUILD.md`, `docs/PERFORMANCE.md`, `docs/images/README.md`) — commit `1288d52` (2026-12-21), merged via PR [#31](https://github.com/SerebryanskyKD/RatRace/pull/31) (`efa1d5e`).
- Localized GitHub Wiki into Russian (`3b8a62e`, 2026-12-21) and synchronized all repository docs with published Git history.

---

## [v0.1.0-alpha.3] — Published 2026-12-21 — Gameplay & Balance Update

- **Tag:** `v0.1.0-alpha.3` (tag object `b39e0a2` → merge commit `719d1fb`, implementation `3da06a5`, 2026-12-21)
- **PR:** [#30](https://github.com/SerebryanskyKD/RatRace/pull/30) · **Build:** Windows `v8` · **Release:** [v0.1.0-alpha.3](https://github.com/SerebryanskyKD/RatRace/releases/tag/v0.1.0-alpha.3)

### Changed
- **Plague Rat balance (#23):** Reduced active round duration from `45 s` to `30 s`; increased infected speed bonus from `+12%` (`1.12x`) to `+20%` (`1.20x`, `720 uu/s`); updated HUD and lobby rule descriptions.
- **Cat Paws escalating waves:** Upgraded `ARatRaceCatPawsHazard` to a pooled multi-paw system (up to `6` simultaneous active zones with shared dynamic materials) progressing across 4 stages (`0–15 s`: 1 paw / `2.5 s`, `15–30 s`: 2 / `2.0 s`, `30–45 s`: 2 / `1.5 s`, `45–60 s`: 3 / `1.0 s`), with independent telegraph (`1.0 s`) and strike (`0.65 s`) states and ≥35% guaranteed safe space.
- **Tug of War orientation:** Players face **away from the central pit** across all 2–4 positions, retain outward orientation when pulled backward, and restore standard movement orientation at round end/exit.
- **Tail grabbing movement:** Grabbing rat faces the held rat and walks backward smoothly without input inversion; standard orientation restores on release, break, elimination, pause, or round end.

### Verified & Known Limitations
- **55/55** UE Automation tests passed (`21` clean, `34` with known test-harness/negative-path warnings, `0` failed); **37/37** manual acceptance checks passed on Windows `v8` (2026-12-21), including manual verification of Plague Rat stun and anti-ping-pong bite cooldown; **4/4** packaged DX12 smoke checks passed.
- Physical gamepads remain not manually verified (#5, #20).

---

## [v0.1.0-alpha.2] — Published 2026-12-21

- **Tag:** `v0.1.0-alpha.2` (tag object `37278e1` → merge commit `13ce178`, implementation commits `97bacef`, `dc0a914`, `39d98a1`, `a43aac1`, 2026-12-21)
- **PR:** [#29](https://github.com/SerebryanskyKD/RatRace/pull/29) · **Build:** Windows `v7` · **Release:** [v0.1.0-alpha.2](https://github.com/SerebryanskyKD/RatRace/releases/tag/v0.1.0-alpha.2)

### Added & Fixed
- **Random Match rotation (#21, `97bacef`):** Catalog-driven 3-round rotation (`FRatRaceShuffleBag`) across all three mini-games with no immediate repeats, persistent roster/colors/scores across `OpenLevel`, and `Random Match (M)` lobby toggle.
- **Tug of War mini-game (#22, `dc0a914`):** Dedicated arena (`L_TugOfWar`), per-player 3-section platforms (sections drop at `10 s` and `20 s`; section 3 stays through `30 s`), independent QTE prompts (`1.35 s` window, `0.50 s` gap), early last-survivor win, joint survivor scoring, and fixed `Card_MiniGame03` direct selection.
- **Radeon 780M rendering optimization (#25, `39d98a1`):** Disabled Lumen GI/Reflections, Ray Tracing, Mesh Distance Fields, Substrate, VSM, SkinCache, and Motion Blur; switched AA from TSR to FXAA; 2-cascade CSM; single-capture `SkyLight`; skipped secondary-player HUD ticks; reduced IoStore size from `268.22 MiB` to `212.81 MiB`.

### Verified & Known Limitations
- **51/51** UE Automation tests passed; **4/4** packaged DX12 smoke checks passed; Windows `v7` manual acceptance **18/18** passed (2026-12-21).
- Physical gamepads (#5, #20) and Plague Rat stun/cooldown (#23) remained pending manual verification at release time.

---

## [v0.1.0-alpha.1] — Published 2026-12-20

- **Tag:** `v0.1.0-alpha.1` (tag object `0f4dd75` → commit `3cfbf0b`, merged into `main` via `616cac9`; implementation commits span `2026-10-14` through `2026-12-16`)
- **PR:** [#28](https://github.com/SerebryanskyKD/RatRace/pull/28) · **Build:** Windows `v4` · **Release:** [v0.1.0-alpha.1](https://github.com/SerebryanskyKD/RatRace/releases/tag/v0.1.0-alpha.1)

### Added & Fixed
- **Cat Paws (`L_RatRace`, `3bac9a8`, `9db6504`):** Telegraph-to-strike arena survival with tail grabbing, movement, jumping, elimination, and survivor scoring.
- **Plague Rat (`L_PlagueRat`, `db2f980`, 2026-12-14):** Dedicated arena with random initial infected role, bite transfer (`E` / `RT`), stun, cooldown, visual indicators, and healthy survivor scoring (`45 s` / `+12%` in `alpha.1`).
- **Local multiplayer, lobby & HUD (`0f1f103`, `98f448b`, `c0f0833`, 2026-12-04 — 2026-12-07):** Runtime lobby integrated into `WBP_MainMenu`, player join/leave/ready gating, distinct colors, Slate `SRatRaceMatchHUD`, and restored arena keyboard input after menu travel.
- **Match lifecycle, pause & packaging (`ddcf2b1`, `3a577d2`, `00ebf99`, `0668337`, `92f8290`, 2026-12-08 — 2026-12-12):** Rematch (`Space` / `A`), return to main menu with full lobby reset, modal pause menu (`SRatRacePauseMenu`, `Esc` / `Start`), IoStore map-path validation, and GC-safe relative path for `RatRaceMenuBackground.mp4`.

### Verified & Known Limitations
- **40/40** UE Automation tests passed; Windows `v4` manual acceptance **29/31** passed (2026-12-20; `2` unverified physical gamepad checks).
- Random Match (#21) and Tug of War (#22) were not included in `alpha.1`.
