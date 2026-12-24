# Starts the installed game (the one with the icon on the desktop), off screen, takes the pictures asked for and closes it.
# The player's settings and logs in the game's Saved folder are put back as they were.
#   .\tools\check_package.ps1                                   -> menu, the refuge in attack and in defence, the old refuge
#   .\tools\check_package.ps1 -Map '/Game/Maps/L_Rifugio?Side=Attack' -Shots '1_prova@5=stat none'
param(
    [string]$From = (Join-Path $env:USERPROFILE 'Breachfall'),
    [string]$Label = 'pacchetto',
    [string]$Map = '',
    [string]$Shots = '1_prova@4=stat none',
    [int]$Timeout = 900
)
. "$PSScriptRoot\ue_env.ps1"
$exe = Join-Path $From 'Breachfall\Binaries\Win64\Breachfall.exe'
if (-not (Test-Path $exe)) { throw "Gioco non trovato in $From. Lancia prima tools\package.ps1." }

$rounds = if ($Map) { @(@{ Name = 'prova'; Map = $Map; Shots = $Shots }) } else {
    @(
        @{ Name = 'menu'; Map = '/Game/Maps/L_Lobby'; Shots = '1_menu@5=stat none;2_operatori@3=BFMenuTab 1' },
        @{ Name = 'attacco'; Map = '/Game/Maps/L_Rifugio?Side=Attack'; Shots = '1_droni@5=stat none;2_azione@6=BFClock 0.5;3_spara@0.5=BFHold LeftMouseButton 0.4' },
        @{ Name = 'difesa'; Map = '/Game/Maps/L_Rifugio?Side=Defense'; Shots = '1_casa@5=stat none;2_telecamera@2=BFKey Five' },
        @{ Name = 'vecchio'; Map = '/Game/Maps/L_RifugioVecchio?Side=Attack'; Shots = '1_droni@5=stat none;2_azione@6=BFClock 0.5' }
    )
}

$dir = "$Short\tests\screenshots\$($Label)_$Stamp"
New-Item -ItemType Directory -Force -Path $dir | Out-Null
$saved = Join-Path $From 'Breachfall\Saved'
$kept = "$dir\Saved_giocatore"
if (Test-Path $saved) { Copy-Item $saved $kept -Recurse -Force }
$failed = 0
try {
    foreach ($round in $rounds) {
        $here = "$dir\$($round.Name)"
        New-Item -ItemType Directory -Force -Path $here | Out-Null
        $argList = @($round.Map, '-windowed', '-ResX=1920', '-ResY=1080', '-ForceRes', '-RenderOffScreen', '-nosound', '-unattended', '-nosplash',
            "-BFCaptureDir=`"$here`"", '-BFCaptureSettle=3', "-BFCaptureTimeout=$Timeout", '-BFCaptureExit', '-BFOnlyPlayerShots',
            "-BFPlayerShots=`"$($round.Shots)`"", "-abslog=`"$here\log.txt`"")
        $clock = [Diagnostics.Stopwatch]::StartNew()
        $p = Start-Process -FilePath $exe -ArgumentList ($argList -join ' ') -PassThru -Wait
        $pngs = @(Get-ChildItem $here -Filter *.png -ErrorAction SilentlyContinue)
        Write-Host ("{0}: uscita {1}, {2} foto, {3:N0} s" -f $round.Name, $p.ExitCode, $pngs.Count, $clock.Elapsed.TotalSeconds)
        Select-String -Path "$here\log.txt" -Pattern 'Fatal|Error: |LogBreachfall: Warning|Ensure condition' -ErrorAction SilentlyContinue | Select-Object -First 12 | ForEach-Object { '  ' + $_.Line.Substring(0, [math]::Min(220, $_.Line.Length)) }
        if ($p.ExitCode -ne 0 -or $pngs.Count -eq 0) { $failed++ }
    }
}
finally {
    # as it was before this check
    if (Test-Path $saved) { Remove-Item -Path $saved -Recurse -Force }
    if (Test-Path $kept) { Move-Item $kept $saved }
}
Write-Host "Foto in $dir"
exit $failed
