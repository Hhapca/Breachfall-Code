# Breachfall - common environment for every tool script.
# Finds Unreal Engine 5.7 and, when the project folder path is long, maps a short drive letter
# to it with "subst" (Unreal builds fail beyond the 260-character Windows path limit).
# Usage inside another script:  . "$PSScriptRoot\ue_env.ps1"

$BFRoot = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path.TrimEnd('\')

# ---- Unreal Engine -----------------------------------------------------------------------
$ueCandidates = @($env:BF_UE_ROOT, 'C:\Program Files\Epic Games\UE_5.7', 'D:\Epic Games\UE_5.7') | Where-Object { $_ }
$UE = $ueCandidates | Where-Object { Test-Path (Join-Path $_ 'Engine\Binaries\Win64\UnrealEditor.exe') } | Select-Object -First 1
if (-not $UE) { throw 'Unreal Engine 5.7 non trovato. Imposta la variabile BF_UE_ROOT con la cartella UE_5.7.' }

# ---- short path ----------------------------------------------------------------------------
$Short = $BFRoot
if ($BFRoot.Length -gt 60) {
    $mapped = $null
    foreach ($line in (subst)) {
        if ($line -match '^([A-Z]):\\: => (.+)$' -and $Matches[2].TrimEnd('\') -eq $BFRoot) { $mapped = $Matches[1]; break }
    }
    if (-not $mapped) {
        $used = (Get-PSDrive -PSProvider FileSystem).Name
        $mapped = @('B', 'R', 'W', 'X', 'Y', 'Z') | Where-Object { $used -notcontains $_ } | Select-Object -First 1
        if (-not $mapped) { throw 'Nessuna lettera di unita libera per il percorso breve (subst).' }
        subst "$($mapped):" "$BFRoot" | Out-Null
    }
    $Short = "$($mapped):"
}

$Project   = "$Short\game\Breachfall\Breachfall.uproject"
$Editor    = "$UE\Engine\Binaries\Win64\UnrealEditor.exe"
$EditorCmd = "$UE\Engine\Binaries\Win64\UnrealEditor-Cmd.exe"
$BuildBat  = "$UE\Engine\Build\BatchFiles\Build.bat"
$Stamp     = Get-Date -Format 'yyyyMMdd_HHmmss'

function Invoke-BFLogged([string]$CommandLine, [string]$LogFile) {
    # runs a native command through cmd so its output lands in a plain UTF-8/ANSI log file
    New-Item -ItemType Directory -Force -Path (Split-Path $LogFile) | Out-Null
    cmd /c "$CommandLine > `"$LogFile`" 2>&1"
    return $LASTEXITCODE
}
