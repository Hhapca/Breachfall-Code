# Rebuilds the Unreal content (textures, materials, props, test map) from assets_src
# by running a Python script inside the editor in command-line mode (no window).
#   .\tools\level.ps1                           -> tools\unreal\build_test_range.py: the plain house of the tests
#   .\tools\level.ps1 -Script other_script.py
#   .\tools\level.ps1 -All                      -> everything again: what the maps share, the test range, the lobby, the two refuges
#   .\tools\level.ps1 -Script ..\rifugio_vecchio\unreal\build_rifugio.py  -> only the old refuge
#   .\tools\level.ps1 -Script alleggerisci.py  -> after building a map again: keeps once what two maps share
param([string]$Script = 'build_test_range.py', [switch]$All)
if ($All) {
    $env:BF_BASE = '1'   # what the menu and the code borrow, made again
    & $PSCommandPath -Script 'build_test_range.py'
    $env:BF_BASE = ''
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
    & $PSCommandPath -Script 'build_lobby.py'
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
    & $PSCommandPath -Script 'build_rifugio.py'
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
    & $PSCommandPath -Script '..\rifugio_vecchio\unreal\build_rifugio.py'
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
    & $PSCommandPath -Script 'alleggerisci.py'
    exit $LASTEXITCODE
}
. "$PSScriptRoot\ue_env.ps1"

$results = "$Short\tests\results"
New-Item -ItemType Directory -Force -Path $results | Out-Null
$env:BF_ROOT = "$Short\"
$env:BF_REPORT = "$results\level_$Stamp.json"
$log = "$results\level_$Stamp.log"

Write-Host "Eseguo $Script nell'editor (senza finestra)..."
& $EditorCmd $Project -run=pythonscript "-script=$Short\tools\unreal\$Script" -unattended -nopause -nosplash "-abslog=$log" | Out-Null
$code = $LASTEXITCODE

Select-String -Path $log -Pattern '\[BF\]' | ForEach-Object { $_.Line -replace '^.*?\[BF\]', '  -' }
$ok = $false
if (Test-Path $env:BF_REPORT) {
    $report = Get-Content $env:BF_REPORT -Raw -Encoding UTF8 | ConvertFrom-Json
    $ok = [bool]$report.ok
    if ($report.error) { Write-Host $report.error -ForegroundColor Red }
}
if (-not $ok) {
    Write-Host "LIVELLO NON COSTRUITO (exit $code). Log: $log" -ForegroundColor Red
    exit 1
}
Write-Host "Livello costruito. Report: $($env:BF_REPORT)" -ForegroundColor Green
# the editor can return 1 for harmless ensures (e.g. no BINKA decoder while importing sounds
# without an audio device): the report decides
exit 0
