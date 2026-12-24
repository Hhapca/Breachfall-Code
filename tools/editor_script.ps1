# Runs a Python script from tools\unreal inside the full editor (with its window), for the few jobs
# that need a renderer. Example: exporting a skeletal mesh to FBX spawns a component and reads its
# render data, which does not exist in the windowless editor (the export then crashes).
# The script writes its report to BF_REPORT and closes the editor; this waits for the report.
#   .\tools\editor_script.ps1 -Script export_bodies.py
# -MaxCommitGB: if the whole machine's committed memory goes past it, this editor (and only this one)
# is stopped, so the other programs that are open never run out of memory.
param([Parameter(Mandatory = $true)][string]$Script, [int]$Minutes = 30, [double]$MaxCommitGB = 36)
. "$PSScriptRoot\ue_env.ps1"

$results = "$Short\tests\results"
New-Item -ItemType Directory -Force -Path $results | Out-Null
$base = [IO.Path]::GetFileNameWithoutExtension($Script)
$env:BF_ROOT = "$Short\"
$env:BF_REPORT = "$results\$($base)_$Stamp.json"
$env:BF_EDITOR = '1'
$log = "$results\$($base)_$Stamp.log"
Remove-Item $env:BF_REPORT -ErrorAction SilentlyContinue

Write-Host "Eseguo $Script nell'editor completo (si apre e si chiude da solo)..."
$shaders = '-ini:Engine:[DevOptions.Shaders]:NumUnusedShaderCompilingThreads=13'
$p = Start-Process -FilePath $Editor -PassThru -ArgumentList @(
    $Project, '/Engine/Maps/Entry', "-ExecutePythonScript=$Short\tools\unreal\$Script", '-unattended', '-nopause', '-nosplash', "-abslog=$log", $shaders)
$deadline = (Get-Date).AddMinutes($Minutes)
$peak = 0.0
while (-not $p.HasExited -and -not (Test-Path $env:BF_REPORT) -and (Get-Date) -lt $deadline) {
    Start-Sleep -Seconds 3
    $os = Get-CimInstance Win32_OperatingSystem
    $commit = ($os.TotalVirtualMemorySize - $os.FreeVirtualMemory) / 1MB
    if ($commit -gt $peak) { $peak = $commit }
    if ($commit -gt $MaxCommitGB) {
        Write-Host ("Memoria quasi finita ({0:N1} GB in uso): fermo l'editor" -f $commit) -ForegroundColor Red
        Stop-Process -Id $p.Id -Force -ErrorAction SilentlyContinue
        break
    }
}
Write-Host ("Memoria in uso al massimo: {0:N1} GB" -f $peak)
# the editor closes itself after the report; stop only this process if it hangs while closing
if (-not $p.WaitForExit(120000)) { Stop-Process -Id $p.Id -Force -ErrorAction SilentlyContinue }
Remove-Item Env:\BF_EDITOR -ErrorAction SilentlyContinue

if (Test-Path $log) { Select-String -Path $log -Pattern '\[BF\]' | ForEach-Object { $_.Line -replace '^.*?\[BF\]', '  -' } }
$ok = $false
if (Test-Path $env:BF_REPORT) {
    $report = Get-Content $env:BF_REPORT -Raw -Encoding UTF8 | ConvertFrom-Json
    $ok = [bool]$report.ok
    if ($report.error) { Write-Host $report.error -ForegroundColor Red }
}
if (-not $ok) {
    Write-Host "NON RIUSCITO. Log: $log" -ForegroundColor Red
    exit 1
}
Write-Host "Fatto. Report: $($env:BF_REPORT)" -ForegroundColor Green
exit 0
