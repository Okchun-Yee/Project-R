# Tier 1 build for Project-R (AGENTS.md section 8).
# Engine path: $env:UE_ROOT, otherwise resolved from EngineAssociation in the .uproject.
# Exit codes: 0 success, 2 Live Coding active, 3 engine not found, other = UBT exit code.

param(
    [string]$Target   = 'ProjectREditor',
    [string]$Platform = 'Win64',
    [string]$Config   = 'Development'
)

$ErrorActionPreference = 'Stop'
$Root     = Split-Path $PSScriptRoot -Parent
$UProject = Join-Path $Root 'ProjectR.uproject'

if (Get-Process -Name 'LiveCodingConsole' -ErrorAction SilentlyContinue) {
    Write-Host 'BUILD BLOCKED: Live Coding is active. Close the editor (or use Live Coding via unreal-mcp), then retry.'
    exit 2
}

function Resolve-Engine {
    if ($env:UE_ROOT -and (Test-Path $env:UE_ROOT)) { return $env:UE_ROOT }

    $assoc = (Get-Content -Raw $UProject | ConvertFrom-Json).EngineAssociation
    if (-not $assoc) { return $null }

    if ($assoc -match '^\d+\.\d+$') {
        $key = "HKLM:\SOFTWARE\EpicGames\Unreal Engine\$assoc"
        $dir = (Get-ItemProperty -Path $key -Name 'InstalledDirectory' -ErrorAction SilentlyContinue).InstalledDirectory
        if ($dir) { return $dir }
    }

    $builds = Get-ItemProperty -Path 'HKCU:\SOFTWARE\Epic Games\Unreal Engine\Builds' -ErrorAction SilentlyContinue
    if ($builds -and $builds.PSObject.Properties[$assoc]) { return $builds.$assoc }

    # Launcher installs are not always in the registry; the launcher keeps its own list.
    $dat = Join-Path $env:ProgramData 'Epic\UnrealEngineLauncher\LauncherInstalled.dat'
    if (Test-Path $dat) {
        $hit = (Get-Content -Raw $dat | ConvertFrom-Json).InstallationList |
            Where-Object { $_.AppName -eq "UE_$assoc" } | Select-Object -First 1
        if ($hit -and (Test-Path $hit.InstallLocation)) { return $hit.InstallLocation }
    }

    return $null
}

$Engine = Resolve-Engine
if (-not $Engine) {
    Write-Host 'BUILD BLOCKED: engine not found. Set UE_ROOT or check EngineAssociation in ProjectR.uproject.'
    exit 3
}

$BuildBat = Join-Path $Engine 'Engine\Build\BatchFiles\Build.bat'
if (-not (Test-Path $BuildBat)) {
    Write-Host 'BUILD BLOCKED: Build.bat not found under the resolved engine path.'
    exit 3
}

$UbtArgs = @("-Project=$UProject", '-WaitMutex', '-NoHotReloadFromIDE')

# Inside the Codex sandbox only the workspace is writable. UBT and UBA default to
# %LOCALAPPDATA% and %ProgramData%, so point their log and storage into the project.
# UBT's own Trace.uba path is hard-coded under %LOCALAPPDATA%: writing it fails after a
# 20-second retry, which is harmless (the build result is unaffected).
# (verified 2026-12-03, UE 5.8.4 + Codex workspace-write sandbox)
if ($env:CODEX_SANDBOXED) {
    $UbtArgs += "-Log=$Root\Saved\Logs\UBT-sandbox.log"
    $UbtArgs += "-UBARootDir=$Root\Intermediate\UBA"
}

Write-Host "Building $Target $Platform $Config ..."
& $BuildBat $Target $Platform $Config @UbtArgs
$code = $LASTEXITCODE
if ($code -eq 0) { Write-Host 'BUILD SUCCEEDED' } else { Write-Host "BUILD FAILED (exit $code)" }
exit $code
