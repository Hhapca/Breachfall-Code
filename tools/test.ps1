# Runs the automated tests (C++ automation tests named Breachfall.*) in a headless editor.
#   .\tools\test.ps1                       -> all Breachfall tests
#   .\tools\test.ps1 -Filter Breachfall.Movement
#   .\tools\test.ps1 -Filter Breachfall.Mission.BotsPlayTheRound -Extra '-BFSeed=5'   (options for the tests)
param([string]$Filter = 'Breachfall', [string]$Extra = '')
. "$PSScriptRoot\ue_env.ps1"

$out = "$Short\tests\results\tests_$Stamp"
New-Item -ItemType Directory -Force -Path $out | Out-Null

Write-Host "Eseguo i test '$Filter'..."
& $EditorCmd $Project "-ExecCmds=Automation RunTests $Filter;Quit" "-TestExit=Automation Test Queue Empty" `
    "-ReportExportPath=$out" "-abslog=$out\log.txt" -unattended -nopause -nosplash -nullrhi $Extra | Out-Null

$index = Join-Path $out 'index.json'
if (-not (Test-Path $index)) {
    Write-Host "Nessun report prodotto. Log: $out\log.txt" -ForegroundColor Red
    exit 1
}
$report = Get-Content $index -Raw -Encoding UTF8 | ConvertFrom-Json
$failed = 0
foreach ($t in $report.tests) {
    $state = "$($t.state)"
    if ($state -eq 'Success') { Write-Host ("  OK    " + $t.fullTestPath) -ForegroundColor Green }
    else {
        $failed++
        Write-Host ("  FAIL  " + $t.fullTestPath) -ForegroundColor Red
        foreach ($e in $t.entries) { if ($e.event.type -eq 'Error') { Write-Host ("        " + $e.event.message) } }
    }
}
Write-Host ("Totale: {0} test, {1} falliti. Report: {2}" -f @($report.tests).Count, $failed, $out)
if ($failed -gt 0 -or @($report.tests).Count -eq 0) { exit 1 }
