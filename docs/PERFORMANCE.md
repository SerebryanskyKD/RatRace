# Performance Report

All measurements below were captured on **packaged Windows x64 Development (DX12)** builds using Unreal Engine 5.7's built-in `CsvProfile -csvGpuStats`.

**Measured Build Commits:** `v6.1` (`dc0a914`), `v7` (`39d98a1` / `a43aac1`, `v0.1.0-alpha.2`), `v8` (`3da06a5`, `v0.1.0-alpha.3`).

> **Disclaimer:** These results reflect a **single reference laptop** and automated windowed captures without live player input. They are **not** minimum system requirements and do **not** guarantee equivalent frame rates on other GPUs, CPUs, drivers, resolutions, or power states.

---

## 1. Reference Hardware & Software

| Component | Specification |
| --- | --- |
| CPU | AMD Ryzen 7 8845H (8C / 16T) |
| GPU | AMD Radeon 780M integrated graphics (Driver `32.0.31019.2002`) |
| RAM | 32 GB (27.8 GB visible to OS) |
| Display | `2880×1800 @ 120 Hz` |
| OS | Windows 11 Home (64-bit, `10.0.26300`) |
| Power Plan | Balanced (see per-table battery vs AC conditions below) |
| RHI / Flags | DirectX 12 (`SM6`), `r.VSync 0`, `t.MaxFPS 0`, windowed (`r.SetRes <W>x<H>w`) |
| `1% Low` Formula | `1000 / mean(slowest 1% of steady-state FrameTime ms samples)` |

---

## 2. Confirmed Optimizations (Windows v7 & v8)

| Area | Change Applied | Source |
| --- | --- | --- |
| Anti-Aliasing | Replaced heavy Epic TSR (`8.4–9.9 ms` GPU) with FXAA (`r.AntiAliasingMethod=1`, `0.19–0.31 ms`) | `Config/DefaultEngine.ini` |
| Dynamic GI / Reflections | Disabled Lumen GI (`r.DynamicGlobalIlluminationMethod=0`) and Reflections (`r.ReflectionMethod=0`) | `Config/DefaultEngine.ini` |
| Ray Tracing / MDF / Substrate | Disabled `r.RayTracing`, `r.RayTracing.RayTracingProxies.ProjectEnabled`, `r.GenerateMeshDistanceFields`, `r.Substrate` | `Config/DefaultEngine.ini` |
| Shadows | Disabled Virtual Shadow Maps (`r.Shadow.Virtual.Enable=0`); tightened `ADirectionalLight` CSM to **2 cascades** over `4500 uu` | `Config/DefaultEngine.ini`, `RatRaceArenaBuilder.cpp` |
| Post-Process / Shaders | Disabled `r.DefaultFeature.MotionBlur` and `r.SkinCache.CompileShaders` | `Config/DefaultEngine.ini` |
| SkyLight | Switched from per-frame `bRealTimeCapture = true` to single `RecaptureSky()` on spawn | `RatRaceArenaBuilder.cpp` |
| Match HUD | Added early-out in `ARatRaceHUD::Tick()` for secondary local players (`!IsPrimaryLocalPlayerHUD()`), avoiding 3× redundant allocations in 4P matches | `RatRaceHUD.cpp` |
| Hazard & Indicator Meshes | Disabled shadow casting on flat warning/impact/aura/marker overlays; pooled up to `6` Cat Paws slots with shared dynamic materials (v8) | `RatRaceCharacter.cpp`, `RatRaceCatPawsHazard.cpp` |
| Packaged Size | IoStore container dropped from **`268.22 MiB` (v6.1)** to **`212.81 MiB` (v7)** / **`212.82 MiB` (v8)** (`-55.4 MiB`) | Packaged build |

---

## 3. Baseline (v6.1) vs Optimized (v7) — **On Battery**

**Conditions:** Windows 11 Balanced power plan, **on battery** (`12%` during v6.1, `6%` during v7), `3.0 s` warmup discarded.

*Note on windowed pacing:* Once v7 GPU time dropped below `16.67 ms`, Windows DXGI windowed swapchain paced `1920×1080w` and `1600×900w` at `~60 FPS`, while `1280×720w` ran uncapped.

| Scene / Mini-Game | Resolution | Players | v6.1 Avg FPS | v7 Avg FPS | v6.1 1% Low | v7 1% Low | v6.1 GPU (ms) | v7 GPU (ms) | v6.1 RAM (MB) | v7 RAM (MB) |
| --- | --- | :---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| `L_MainMenu` | `1920×1080w` | 1P | 60.1 | **60.0** | 48.5 | **47.3** | 10.9 | **5.0 (-54%)** | 2117.6 | **1810.5** |
| `L_RatRace` (Cat Paws) | `1920×1080w` | 4P | 28.2 | **60.0** | 17.3 | **46.8** | 31.2 | **6.2 (-80%)** | 2024.1 | **1331.4** |
| `L_RatRace` (Cat Paws) | `1920×1080w` | 2P | 25.3 | **59.7** | 15.8 | **43.0** | 35.2 | **7.6 (-78%)** | 2048.2 | **1328.2** |
| `L_PlagueRat` (Plague Rat) | `1920×1080w` | 4P | 29.2 | **59.4** | 15.8 | **42.7** | 30.2 | **6.1 (-80%)** | 2029.3 | **1371.6** |
| `L_PlagueRat` (Plague Rat) | `1920×1080w` | 2P | 34.1 | **59.6** | 20.4 | **44.2** | 25.5 | **6.1 (-76%)** | 2050.8 | **1318.5** |
| `L_TugOfWar` (Tug of War) | `1920×1080w` | 4P | 38.3 | **60.0** | 26.1 | **53.4** | 21.8 | **5.8 (-73%)** | 2022.2 | **1127.7** |
| `L_TugOfWar` (Tug of War) | `1920×1080w` | 2P | 51.0 | **60.0** | 43.1 | **51.6** | 15.5 | **5.4 (-65%)** | 2055.2 | **1089.2** |
| `L_RatRace` (Cat Paws) | `1600×900w` | 4P | 31.4 | **60.0** | 21.4 | **55.2** | 27.8 | **6.5 (-77%)** | 2020.0 | **1084.0** |
| `L_RatRace` (Cat Paws) | `1280×720w` | 4P | 39.8 | **168.9** | 29.3 | **105.2** | 20.7 | **4.2 (-80%)** | 1940.7 | **1089.8** |

- Long frames (`>33.3 ms`): dropped from up to **62** per run in v6.1 to **0** across all 9 v7 scenarios.
- Arena RAM footprint dropped by **~32–47%** (from ~2.0 GB to `1.08–1.37 GB`).

---

## 4. Comparative Cat Paws Benchmark (v7 vs v8) — **AC Power**

**Conditions:** Windows 11 Balanced power plan, **AC power (100% battery, plugged in)**, `5.0 s` warmup discarded, `r.VSync 0`, `t.MaxFPS 0`, uncapped frame pacing.

*Do **not** compare the AC-power numbers below directly against the battery-mode table above as a version speedup — power state and swapchain pacing differ.*

| Run | Build | Resolution | Players | Raw Frames | Avg FPS | 1% Low FPS | Med / P95 FT (ms) | GPU Time (ms) | Draw Calls | RAM (MB) | Frames >33.3 ms |
| --- | --- | --- | :---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| `v7_CatPaws_4P_1080p` | v7 | `1920×1080w` | 4P | 1800 | **139.1** | 73.7 | `6.84 / 10.72` | **4.82** | 73 | 1099.0 | 0 |
| `v8_CatPaws_4P_1080p_MaxDiff` | v8 (`3` paws/wave @ `1.0 s`, up to `6` active) | `1920×1080w` | 4P | 1800 | **142.0** | 75.0 | `6.65 / 10.44` | **4.80** | 75 | 1096.0 | 0 |
| `v8_CatPaws_4P_1080p_Normal` | v8 (normal progression) | `1920×1080w` | 4P | 1800 | **156.5** | 92.0 | `6.19 / 8.10` | **4.50** | 74 | 1094.4 | 0 |
| `v8_CatPaws_4P_720p_MaxDiff` | v8 (max difficulty) | `1280×720w` | 4P | 2400 | **143.7** | 74.4 | `6.57 / 10.10` | **4.52** | 75 | 1087.8 | 0 |

Multi-paw waves in v8 add only ~2 draw calls (`73 → 75`) and preserve identical GPU frame time (`4.82 → 4.80 ms`) with zero frames over `33.3 ms`.

---

## 5. Skeletal Character Integration Benchmark (v8 vs v9.1, DX12) — **On Battery**

**Conditions:** Windows 11 Balanced power plan, **on battery (`69%`)**, DirectX 12 (`SM6`), `1920×1080w`, `4` players, `-FixedSeed`, `r.VSync 0`, `t.MaxFPS 0`, `1200` captured frames with `3.0 s` warmup discarded. Source report: `<ToolsDir>\Reports\Perf-v8-vs-v9.1-DX12-1080p\summary.json`.

*Note on windowed pacing:* As in Section 3, Windows DXGI windowed swapchain paced `1920×1080w` at `~60 Hz` on battery while GPU time remained well below `16.67 ms`. Compare **GPU Time (ms)** and **Draw Calls** directly for the real rendering cost delta of the skeletal characters (`SK_Rat` 34,224 tris, `SK_Rat_Plague` 37,996 tris, `SK_Scarf` 6,208 tris, LOD0 only).

| Scene / Mini-Game | Build | Avg FPS | 1% Low FPS | Med / P95 / P99 FT (ms) | Max FT (ms) | GPU Time (ms) | Game / Render Thread (ms) | Draw Calls | Frames >33.3 ms |
| --- | --- | ---: | ---: | --- | ---: | ---: | --- | ---: | ---: |
| `L_RatRace` (Cat Paws, max diff `0.85`, 4P) | v8 | 60.0 | 47.2 | `16.64 / 18.90 / 20.24` | 22.80 | **7.65** | `2.99 / 16.65` | 59.0 | 0 |
| `L_RatRace` (Cat Paws, max diff `0.85`, 4P) | v9.1 | 60.0 | 46.7 | `16.62 / 19.42 / 20.46` | 24.28 | **8.14 (+0.49)** | `3.09 / 16.65` | 156.2 | 0 |
| `L_PlagueRat` (Plague Rat, 4P) | v8 | 60.0 | 49.0 | `16.66 / 18.80 / 19.91` | 21.47 | **7.52** | `2.88 / 16.64` | 66.0 | 0 |
| `L_PlagueRat` (Plague Rat, 4P) | v9.1 | 60.0 | 45.6 | `16.64 / 19.80 / 20.97` | 26.19 | **8.43 (+0.91)** | `3.21 / 16.65` | 218.3 | 0 |
| `L_TugOfWar` (Tug of War, 4P) | v8 | 60.0 | 48.9 | `16.65 / 18.71 / 19.61` | 23.02 | **6.12** | `2.56 / 16.65` | 107.5 | 0 |
| `L_TugOfWar` (Tug of War, 4P) | v9.1 | 60.0 | 48.1 | `16.66 / 18.73 / 19.86` | 23.80 | **6.87 (+0.75)** | `2.76 / 16.65` | 217.3 | 0 |

- **GPU impact:** Adding four LOD0 skeletal rats with Leader Pose scarves and morph targets adds **`+0.49` to `+0.91 ms` GPU** (`+6.4%` to `+12.3%`) in DX12 at 1080p on battery, keeping total GPU time at **`6.87–8.43 ms`** with **0 frames >33.3 ms**.
- **LOD recommendation:** Not urgently required for v9.1 given `~2×` GPU headroom under `16.67 ms` even on battery. Before adding dense arena environment art, consider adding LOD1 (`~8–12k` tris) and/or merging flat-color material slots into a shared palette texture to reduce character draw calls (`156–218` → `<90`).

---

## 6. Methodology Limitations

- Automated captures did **not** simulate live player input across a full 3-round Random Match.
- Battery-mode v6.1/v7 1080p/900p runs experienced `~60 Hz` windowed present pacing once GPU time fell below `16.67 ms`.
- Measurements apply solely to the AMD Ryzen 7 8845H / Radeon 780M Development build configuration listed above.
