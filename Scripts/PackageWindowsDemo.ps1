[CmdletBinding()]
param(
    [string]$EngineRoot = "",

    [ValidateSet("Development", "Shipping", "DebugGame")]
    [string]$Configuration = "Development",

    [string]$OutputDir = "",

    [switch]$Clean,
    [switch]$SkipBuild,
    [switch]$NoCook
)

Set-StrictMode -Version Latest
$ErrorActionPreference = "Stop"

$RepoRoot = (Resolve-Path (Join-Path $PSScriptRoot "..")).Path
$ProjectPath = Join-Path $RepoRoot "RatRace.uproject"

if (-not (Test-Path -LiteralPath $ProjectPath)) {
    throw "Project file not found: $ProjectPath"
}

if ([string]::IsNullOrWhiteSpace($OutputDir)) {
    $OutputDir = Join-Path $RepoRoot "Build\WindowsDemo"
} elseif (-not [System.IO.Path]::IsPathRooted($OutputDir)) {
    $OutputDir = Join-Path $RepoRoot $OutputDir
}

function Resolve-UnrealEngineRoot {
    param(
        [string]$ExplicitRoot,
        [string]$UProjectPath
    )

    if (-not [string]::IsNullOrWhiteSpace($ExplicitRoot)) {
        return $ExplicitRoot
    }

    if (-not [string]::IsNullOrWhiteSpace($env:UE_ROOT) -and (Test-Path -LiteralPath $env:UE_ROOT)) {
        return $env:UE_ROOT
    }

    $engineAssociation = "5.7"
    try {
        $uprojectJson = Get-Content -LiteralPath $UProjectPath -Raw | ConvertFrom-Json
        if ($uprojectJson.EngineAssociation) {
            $engineAssociation = [string]$uprojectJson.EngineAssociation
        }
    } catch {
        # Fall back to default association.
    }

    $registryPaths = @(
        "HKLM:\SOFTWARE\EpicGames\Unreal Engine\$engineAssociation",
        "HKCU:\SOFTWARE\EpicGames\Unreal Engine\$engineAssociation"
    )

    foreach ($regPath in $registryPaths) {
        if (Test-Path -LiteralPath $regPath) {
            $installedDir = (Get-ItemProperty -LiteralPath $regPath -Name "InstalledDirectory" -ErrorAction SilentlyContinue).InstalledDirectory
            if (-not [string]::IsNullOrWhiteSpace($installedDir) -and (Test-Path -LiteralPath $installedDir)) {
                return $installedDir
            }
        }
    }

    $candidateDirs = @(
        "C:\Program Files\Epic Games\UE_$engineAssociation",
        "D:\Program Files\Epic Games\UE_$engineAssociation",
        "E:\Program Files\Epic Games\UE_$engineAssociation"
    )

    foreach ($candidate in $candidateDirs) {
        if (Test-Path -LiteralPath $candidate) {
            return $candidate
        }
    }

    throw "Could not locate Unreal Engine $engineAssociation installation. Pass -EngineRoot or set UE_ROOT."
}

$ResolvedEngineRoot = Resolve-UnrealEngineRoot -ExplicitRoot $EngineRoot -UProjectPath $ProjectPath
$RunUatPath = Join-Path $ResolvedEngineRoot "Engine\Build\BatchFiles\RunUAT.bat"

if (-not (Test-Path -LiteralPath $RunUatPath)) {
    throw "RunUAT.bat not found at: $RunUatPath"
}

New-Item -ItemType Directory -Path $OutputDir -Force | Out-Null
$ResolvedOutputDir = (Resolve-Path -LiteralPath $OutputDir).Path

$UatArgs = @(
    "BuildCookRun",
    "-project=$ProjectPath",
    "-noP4",
    "-platform=Win64",
    "-clientconfig=$Configuration",
    "-serverconfig=$Configuration",
    "-stage",
    "-pak",
    "-iostore",
    "-compressed",
    "-archive",
    "-archivedirectory=$ResolvedOutputDir",
    "-prereqs",
    "-utf8output",
    "-unattended"
)

if (-not $SkipBuild) {
    $UatArgs += "-build"
} else {
    $UatArgs += "-nobuild"
}

if (-not $NoCook) {
    $UatArgs += "-cook"
} else {
    $UatArgs += "-skipcook"
}

if ($Clean) {
    $UatArgs += "-clean"
}

Write-Host "Packaging RatRace Windows demo..."
Write-Host "  Project:       $ProjectPath"
Write-Host "  Engine:        $ResolvedEngineRoot"
Write-Host "  Configuration: $Configuration"
Write-Host "  OutputDir:     $ResolvedOutputDir"

& $RunUatPath @UatArgs
$ExitCode = $LASTEXITCODE

if ($ExitCode -ne 0) {
    Write-Error "RunUAT.bat BuildCookRun failed with exit code $ExitCode."
    exit $ExitCode
}

$PackagedExeCandidates = @(
    (Join-Path $ResolvedOutputDir "RatRace.exe"),
    (Join-Path $ResolvedOutputDir "Windows\RatRace.exe")
)
$PackagedExe = $PackagedExeCandidates | Where-Object { Test-Path -LiteralPath $_ } | Select-Object -First 1
Write-Host "Windows demo packaging succeeded."
if ($PackagedExe) {
    Write-Host "  Executable:    $PackagedExe"
}

exit 0
