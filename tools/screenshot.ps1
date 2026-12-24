# Starts the game, waits for shaders and lighting to settle, photographs every camera tagged
# "BFShot" in the map and closes. PNGs land in tests\screenshots\<Label>_<date>\.
# The first run compiles thousands of shaders: it can take 20-40 minutes. Later runs take ~1 minute.
#   .\tools\screenshot.ps1 -Label o1
#   .\tools\screenshot.ps1 -Label o1 -Windowed      (shows the game window while capturing)
#   .\tools\screenshot.ps1 -Label hud -PlayerShots '30_partita=BFGoTo -170 -430 35 0;31_pausa=BFPauseMenu 1'
#                                                  (more pictures from the player's eyes, with the interface,
#                                                  each after a console command)
#   .\tools\screenshot.ps1 -Label clic -Map /Game/Maps/L_Lobby -OnlyPlayer -PlayerShots '1=BFClick 492 34;2=BFKey Escape'
#                                                  (only those pictures; BFClick and BFKey are real clicks and
#                                                  keys: a walk through the menus as the player would do it)
param(
    [string]$Label = 'shots',
    [string]$Map = '/Game/Maps/L_Rifugio',
    [int]$Width = 1920,
    [int]$Height = 1080,
    [int]$Settle = 6,
    [int]$Timeout = 3600,
    [int]$MinFreeMB = 7000,
    [string]$PlayerShots = '',
    [string]$Only = '',       # '01_,07_': only the cameras whose name begins like that
    [switch]$OnlyPlayer,
    [switch]$Windowed,
    [switch]$Force
)
. "$PSScriptRoot\ue_env.ps1"

# The first run compiles shaders and needs several GB of committed memory. When Windows runs out,
# the game crashes and other programs may fail too, so check first.
$os = Get-CimInstance Win32_OperatingSystem
$freeMB = [int]($os.FreeVirtualMemory / 1KB)
# a page file with a maximum size can still grow: Windows extends it when memory runs short
if (-not (Get-CimInstance Win32_ComputerSystem).AutomaticManagedPagefile) {
    foreach ($pf in @(Get-CimInstance Win32_PageFileSetting)) {
        $usage = Get-CimInstance Win32_PageFileUsage | Where-Object { $_.Name -eq $pf.Name } | Select-Object -First 1
        if ($usage -and $pf.MaximumSize -gt $usage.AllocatedBaseSize) { $freeMB += [int]($pf.MaximumSize - $usage.AllocatedBaseSize) }
    }
}
if ($freeMB -lt $MinFreeMB -and -not $Force) {
    Write-Host ("Memoria libera insufficiente: {0} MB disponibili, ne servono almeno {1}." -f $freeMB, $MinFreeMB) -ForegroundColor Yellow
    Write-Host 'Programmi che ne usano di piu:'
    Get-Process | Group-Object Name | ForEach-Object {
        [pscustomobject]@{ Nome = $_.Name; Processi = $_.Count; MB = [int](($_.Group | Measure-Object PrivateMemorySize64 -Sum).Sum / 1MB) }
    } | Sort-Object MB -Descending | Select-Object -First 6 | Format-Table -AutoSize | Out-String | Write-Host
    Write-Host 'Chiudi i programmi pesanti (es. il browser) e riprova, oppure usa -Force.'
    exit 2
}

$dir = "$Short\tests\screenshots\$($Label)_$Stamp"
New-Item -ItemType Directory -Force -Path $dir | Out-Null

$argList = @("`"$Project`"", $Map, '-game', '-windowed', "-ResX=$Width", "-ResY=$Height", '-ForceRes',
    '-nosound', '-unattended', '-nosplash', '-NoLoadingScreen',
    # 4 shader compiler processes instead of 6: less memory during the first run
    '-ini:Engine:[DevOptions.Shaders]:PercentageUnusedShaderCompilingThreads=75',
    "-BFCaptureDir=`"$dir`"", "-BFCaptureSettle=$Settle", "-BFCaptureTimeout=$Timeout", '-BFCaptureExit',
    "-abslog=`"$dir\log.txt`"")
if (-not $Windowed) { $argList += '-RenderOffScreen' }
if ($PlayerShots) { $argList += "-BFPlayerShots=`"$PlayerShots`"" }
if ($Only) { $argList += "-BFCaptureOnly=$Only" }
if ($OnlyPlayer) { $argList += '-BFOnlyPlayerShots' }

Write-Host "Avvio il gioco per gli screenshot ($Width x $Height) -> $dir"
$p = Start-Process -FilePath $Editor -ArgumentList ($argList -join ' ') -PassThru -Wait
$pngs = @(Get-ChildItem $dir -Filter *.png -ErrorAction SilentlyContinue)
Write-Host ("Uscita {0}, {1} screenshot salvati." -f $p.ExitCode, $pngs.Count)
$pngs | ForEach-Object { Write-Host ("  " + $_.Name) }
if ($pngs.Count -eq 0) { exit 1 }
