# Starts the game by itself, without opening the Unreal editor: main menu, then the mission.
#   .\tools\play.ps1                  (or a double click on Gioca.cmd)
#   .\tools\play.ps1 -Window          -> in a window of 1600 x 900 instead of the whole screen
#   .\tools\play.ps1 -Side Attack     -> straight into the mission (Attack or Defense) in the refuge; -Place Vecchio: in the old one, -Place Villetta: in the house
# The screen mode chosen in the game's settings is kept. The very first start compiles the shaders and is slow.
param([switch]$Window, [ValidateSet('', 'Attack', 'Defense')][string]$Side = '', [ValidateSet('Rifugio', 'Vecchio', 'Villetta')][string]$Place = 'Rifugio', [switch]$Force, [string[]]$More = @())
. "$PSScriptRoot\ue_env.ps1"

# the game is the project's C++ code: compile it when it has never been done on this computer
if (-not (Test-Path "$Short\game\Breachfall\Binaries\Win64\UnrealEditor-Breachfall.dll")) {
    & "$PSScriptRoot\build.ps1"
    if ($LASTEXITCODE) { exit $LASTEXITCODE }
}

# 16 GB of memory are just enough: say it before starting, not with a crash after
$freeGB = (Get-CimInstance Win32_OperatingSystem).FreePhysicalMemory / 1MB
if ($freeGB -lt 5 -and -not $Force) {
    Write-Host ("Memoria libera: {0:N1} GB. Il gioco ne usa circa 6: se va a scatti, chiudi il browser e i programmi pesanti." -f $freeGB) -ForegroundColor Yellow
}

$file = @{ Rifugio = 'L_Rifugio'; Vecchio = 'L_RifugioVecchio'; Villetta = 'L_TestRange' }[$Place]
$map = if ($Side) { "/Game/Maps/$($file)?Side=$Side" } else { '/Game/Maps/L_Lobby' }
$argList = @("`"$Project`"", $map, '-game', '-nosplash')
if ($Window) { $argList += '-windowed', '-ResX=1600', '-ResY=900' }
$argList += $More
Write-Host 'Avvio Breachfall: il menu compare in qualche decina di secondi.'
Start-Process -FilePath $Editor -ArgumentList ($argList -join ' ')
