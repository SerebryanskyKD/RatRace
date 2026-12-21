# Build, Packaging & Installation Guide

This guide covers both **players** installing the prebuilt Windows archive and **developers** building, testing, and packaging **RatRace** from source.

> **Configuration note:** Published alpha releases use the **`Development`** configuration (`Windows x64`). No `Shipping` build has been published yet.

---

## 1. Player Installation (Prebuilt ZIP)

1. Download the latest archive from [GitHub Releases](https://github.com/SerebryanskyKD/RatRace/releases/tag/v0.1.0-alpha.3):
   - File: `RatRace-v0.1.0-alpha.3-Windows-x64.zip`
   - Size: `416,619,088` bytes (`397.32 MiB`)
   - SHA256: `fa2093b3239921bde499e5ee91c6f4ae291cbd2d9cfafe679e9863852a2d56d5`
2. Verify checksum (optional, Windows PowerShell):
   ```powershell
   Get-FileHash .\RatRace-v0.1.0-alpha.3-Windows-x64.zip -Algorithm SHA256
   ```
3. Extract the **entire** ZIP archive preserving its directory structure (do not move `RatRace.exe` out of its folder).
4. Run `RatRace.exe`.

---

## 2. Developer Prerequisites

| Requirement | Verified Version / Notes |
| --- | --- |
| Operating System | Windows 10/11 x64 |
| Unreal Engine | **5.7.4** (`EngineAssociation: "5.7"`) |
| IDE / Compiler | Visual Studio 2022 (`MSVC 14.44`, Desktop development with C++ workload) |
| Windows SDK | `10.0.22621.0` or `10.0.26100.0` |
| .NET SDK | Bundled with Unreal Engine (`8.0.x`) |
| Git & Git LFS | Git + **Git LFS 3.6+** (required for `.uasset`, `.umap`, and `.mp4` assets) |

Set an optional environment variable for portability across machines:

```powershell
$env:UE_ROOT = "C:\Program Files\Epic Games\UE_5.7"
```

---

## 3. Getting the Source Code

```powershell
git lfs install
git clone https://github.com/SerebryanskyKD/RatRace.git
cd RatRace
git checkout dev
git lfs pull
```

Confirm binary assets (maps, Blueprints, and `Content/Movies/RatRaceMenuBackground.mp4`) are actual files rather than LFS pointer text files.

---

## 4. Building & Running in Unreal Engine

### Open the Project
Open `RatRace.uproject` directly in Unreal Engine 5.7, or generate Visual Studio project files via Unreal Engine shell integration.

### Build `RatRaceEditor Win64 Development`

```powershell
& "$env:UE_ROOT\Engine\Build\BatchFiles\Build.bat" RatRaceEditor Win64 Development `
    -Project="$PWD\RatRace.uproject" -WaitMutex -NoHotReload
```

### Play in Editor (PIE) & Standalone
- **Editor Startup Map:** `/Game/coop/maps/L_RatRace` (direct play defaults to 4 players).
- **Full Menu Flow:** Open `/Game/UI/Maps/L_MainMenu` and start PIE (or Standalone Game) to test the lobby, card selection, Random Match, and transitions.

### Build `RatRace Win64 Development` (Game Target)

```powershell
& "$env:UE_ROOT\Engine\Build\BatchFiles\Build.bat" RatRace Win64 Development `
    -Project="$PWD\RatRace.uproject" -WaitMutex
```

---

## 5. Running UE Automation Tests

```powershell
$ReportDir = Join-Path $PWD "Saved\AutomationReports\ManualRun"
New-Item -ItemType Directory -Path $ReportDir -Force | Out-Null

& "$env:UE_ROOT\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" `
    "$PWD\RatRace.uproject" /Engine/Maps/Entry `
    -unattended -nullrhi -nosound -nop4 `
    -ddc=InstalledNoZenLocalFallback `
    "-ExecCmds=Automation RunTests RatRace" `
    "-TestExit=Automation Test Queue Empty" `
    "-ReportExportPath=$ReportDir" `
    "-abslog=$ReportDir\Unreal.log"
```

Inspect `$ReportDir\index.json` for pass/warning/fail counts. See [Testing & QA](TESTING.md) for targeted test filters and known harness warnings.

---

## 6. Windows Packaging (`Scripts/PackageWindowsDemo.ps1`)

The repository provides a portable PowerShell wrapper around `RunUAT.bat BuildCookRun`.

### Script Parameters

| Parameter | Default | Description |
| --- | --- | --- |
| `-EngineRoot` | Auto-detect (`$env:UE_ROOT`, registry, standard drives) | Path to Unreal Engine 5.7 installation |
| `-Configuration` | `Development` | `Development`, `Shipping`, or `DebugGame` |
| `-OutputDir` | `<RepoRoot>\Build\WindowsDemo` | Archive destination directory |
| `-Clean` | Off | Passes `-clean` to `BuildCookRun` |
| `-SkipBuild` | Off | Passes `-nobuild` |
| `-NoCook` | Off | Passes `-skipcook` |

### Packaging Command

```powershell
powershell -ExecutionPolicy Bypass -File .\Scripts\PackageWindowsDemo.ps1 `
    -EngineRoot "$env:UE_ROOT" `
    -Configuration Development `
    -OutputDir "<OutputDir>"
```

The script invokes `RunUAT.bat BuildCookRun` with:
`-platform=Win64 -build -cook -stage -pak -iostore -compressed -archive -prereqs -utf8output -unattended`.

### Required Maps & Media Checklist

Configured in `Config/DefaultGame.ini`:
- `/Game/UI/Maps/L_MainMenu`
- `/Game/coop/maps/L_RatRace`
- `/Game/coop/maps/L_PlagueRat`
- `/Game/coop/maps/L_TugOfWar`
- `+DirectoriesToAlwaysStageAsNonUFS=(Path="Movies")`

After packaging, confirm the background video file exists at:
`<OutputDir>\RatRace\Content\Movies\RatRaceMenuBackground.mp4`

*(In `Windows v8`, the IoStore container size is `212.82 MiB`.)*

---

## 7. Creating the Distributable ZIP & SHA256 Checksum

```powershell
$ZipPath = "<ReleaseDir>\RatRace-v0.1.0-alpha.3-Windows-x64.zip"
Compress-Archive -Path "<OutputDir>\*" -DestinationPath $ZipPath -Force
$Hash = (Get-FileHash -Path $ZipPath -Algorithm SHA256).Hash.ToLower()
"$Hash  $(Split-Path $ZipPath -Leaf)" | Set-Content -Path "$ZipPath.sha256" -Encoding ASCII
```

Verify the extracted archive on a clean directory outside the repository by launching `RatRace.exe` without Unreal Editor running.
