# Compiles the Breachfall C++ code.
#   .\tools\build.ps1              -> editor build (needed for tests, level scripts and play-in-editor)
#   .\tools\build.ps1 -Game        -> standalone game build
#   .\tools\build.ps1 -Jobs 4      -> more parallel compiler processes if RAM allows
# This PC has 16 GB of RAM and a fixed 8 GB page file: 16 parallel compilers exhaust virtual
# memory (errors C3859/C1076), so the default is 2 jobs with the classic executor.
param(
    [ValidateSet('Development', 'DebugGame', 'Shipping')][string]$Config = 'Development',
    [switch]$Game,
    [int]$Jobs = 2
)
. "$PSScriptRoot\ue_env.ps1"

$target = 'BreachfallEditor'
if ($Game) { $target = 'Breachfall' }
$log = "$Short\tests\results\build_$Stamp.log"

Write-Host "Compilo $target ($Config, $Jobs processi)..."
$code = Invoke-BFLogged "`"$BuildBat`" $target Win64 $Config -Project=`"$Project`" -WaitMutex -NoHotReloadFromIDE -NoUBA -MaxParallelActions=$Jobs" $log
Get-Content $log -Tail 15
if ($code -ne 0) {
    Write-Host "BUILD FALLITA (codice $code). Log completo: $log" -ForegroundColor Red
    exit $code
}
Write-Host "Build riuscita. Log: $log" -ForegroundColor Green
