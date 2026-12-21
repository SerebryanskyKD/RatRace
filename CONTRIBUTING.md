# Contributing to RatRace

Thank you for your interest in contributing to **RatRace**. Please follow these guidelines to keep the codebase, assets, and documentation consistent.

---

## 1. Branch Workflow

- Active development happens on **`dev`**.
- Stable/released snapshots are merged into **`main`** via Pull Requests (for example `review/v0-1-0-alpha-3` → `main`).
- Do **not** force-push, rewrite published commit timestamps, or modify published release tags.
- Open focused Pull Requests targeting the appropriate branch with clear summaries and verification evidence.

---

## 2. Coding Conventions

- **Engine:** Unreal Engine `5.7.4` (C++20 compatible UE coding standard).
- **Naming:** Follow standard Unreal prefixes (`A` Actors, `U` UObjects/Components/Subsystems, `F` structs/plain types, `S` Slate widgets, `E` enums, `b` booleans).
- **Architecture:** Keep mini-game logic isolated inside derived `ARatRaceGameMode` subclasses and their dedicated actors. Share common systems (scoring, HUD, pause, lobby, rotation, tail grabbing) rather than duplicating them.
- **Input & UI:** Keep runtime Enhanced Input bindings clean in `EndPlay` / `CleanupGameplayInput`. Avoid blocking Slate gameplay overlays (`HitTestInvisible` for match HUD).
- **Performance:** Target integrated GPUs (reference: AMD Radeon 780M, DX12). Avoid re-enabling Lumen, Ray Tracing, VSM, Substrate, or TSR without benchmarked justification.

---

## 3. Binary Assets & Git LFS

- All `.uasset`, `.umap`, and `.mp4` files are tracked via **Git LFS**.
- Always run `git lfs install` and `git lfs pull` before opening the project.
- Edit Blueprints, Widget Blueprints, and maps **only** through Unreal Editor — never hand-edit binary files.
- Keep backups of critical Blueprint assets outside the repository before making changes.

---

## 4. Testing Requirements

Before proposing gameplay or system changes:

1. Build `RatRaceEditor Win64 Development` with `0` errors.
2. Run the full UE Automation suite (`RatRace.*`) — see [docs/BUILD.md](docs/BUILD.md) and [docs/TESTING.md](docs/TESTING.md).
3. Add or update targeted automation tests for any new rule, bug fix, or edge case.
4. For packaging/map/media changes, run `Scripts/PackageWindowsDemo.ps1` and smoke-test all four maps (`L_MainMenu`, `L_RatRace`, `L_PlagueRat`, `L_TugOfWar`).
5. Run `git diff --check` to catch whitespace or merge issues.

---

## 5. Bug Reporting

When opening a [GitHub Issue](https://github.com/SerebryanskyKD/RatRace/issues):

- Specify the build/release version (e.g., `v0.1.0-alpha.3` / Windows `v8`) and commit SHA if known.
- Include number of local players and input devices used (keyboard vs gamepad).
- List exact reproduction steps, expected behavior, and actual behavior.
- Scrub any personal local paths or secrets before attaching logs.

---

## 6. Documentation Updates

- Keep **README**, **Wiki**, and new public documentation in **English**.
- Update affected docs (`docs/GAME_DESIGN.md`, `docs/CONTROLS.md`, `docs/ARCHITECTURE.md`, `docs/TESTING.md`, `CHANGELOG.md`) in the same change set when mechanics, parameters, or test results change.
- Clearly distinguish **Implemented**, **Verified**, **Proposed**, and **TBD** items.
- Use relative links inside the repository and avoid hard-coding machine-specific user paths.
