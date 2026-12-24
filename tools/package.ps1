# Makes the game that starts with a double click, without Unreal: the program, its data in compressed files, and an icon
# on the desktop.
#   .\tools\package.ps1                       -> cooks, packs and installs in <user folder>\Breachfall
#   .\tools\package.ps1 -To D:\Giochi\Breachfall
#   .\tools\package.ps1 -InstallOnly          -> copies the last packed game again (no cooking)
#   .\tools\package.ps1 -NoShortcut
#   .\tools\package.ps1 -NoInstall            -> stops at the packed game in Saved\StagedBuilds, to be tried first
#   .\tools\package.ps1 -Prerequisites        -> with Microsoft's installer beside (100 MB), for a PC without Unreal
# Needs about 15 GB of free disk while it works. The first time compiles all the shaders of the game (an hour or more);
# the next ones only what has changed. Saved settings and logs of an earlier copy are kept.
param(
    [ValidateSet('Development', 'Shipping')][string]$Config = 'Development',
    [string]$To = (Join-Path $env:USERPROFILE 'Breachfall'),
    [switch]$InstallOnly,
    [switch]$NoInstall,
    [switch]$Prerequisites,
    [switch]$NoShortcut
)
$ErrorActionPreference = 'Stop'
. "$PSScriptRoot\ue_env.ps1"
$log = "$Short\tests\results\package_$Stamp.log"
$staged = "$Short\game\Breachfall\Saved\StagedBuilds\Windows"

if (-not $InstallOnly) {
    $freeGB = (Get-PSDrive C).Free / 1GB
    if ($freeGB -lt 15) { throw ("Servono 15 GB liberi sul disco, ce ne sono {0:N0}." -f $freeGB) }
    # the program first, with the few compilers this computer can bear
    & "$PSScriptRoot\build.ps1" -Game -Config $Config
    if ($LASTEXITCODE) { exit $LASTEXITCODE }
    Write-Host "Preparo i dati del gioco. Log: $log"
    $extras = if ($Prerequisites) { '-prereqs' } else { '' }
    $uat = "$UE\Engine\Build\BatchFiles\RunUAT.bat"
    $code = Invoke-BFLogged ("`"$uat`" BuildCookRun -project=`"$Project`" -noP4 -utf8output -nocompileeditor -skipbuildeditor -platform=Win64 -clientconfig=$Config " +
        "-cook -stage -pak -iostore -compressed $extras -nodebuginfo -unattended") $log
    if ($code -ne 0) {
        Select-String -Path $log -Pattern 'Error:|ERROR:|AutomationTool exiting' | Select-Object -Last 15 | ForEach-Object { $_.Line }
        Write-Host "PREPARAZIONE FALLITA (codice $code). Log completo: $log" -ForegroundColor Red
        exit $code
    }
}
if (-not (Test-Path "$staged\Breachfall.exe")) { throw "Gioco preparato non trovato in $staged." }

if ($NoInstall) {
    $size = (Get-ChildItem $staged -Recurse -File -Exclude *.pdb | Measure-Object Length -Sum).Sum / 1GB
    Write-Host ("Gioco preparato in {0} ({1:N2} GB), non installato." -f $staged, $size)
    exit 0
}

# the data files are replaced as a whole (an old one left behind would be read too); the player's Saved folder stays
New-Item -ItemType Directory -Force -Path $To | Out-Null
$paks = Join-Path $To 'Breachfall\Content\Paks'
if (Test-Path $paks) { Remove-Item -Path "$paks\*" -Include '*.pak', '*.ucas', '*.utoc' -Force }
robocopy $staged $To /E /NFL /NDL /NJH /NJS /NP /XF '*.pdb' 'Manifest_*.txt' | Out-Null
if ($LASTEXITCODE -ge 8) { throw "Copia in $To non riuscita (robocopy $LASTEXITCODE)." }

if (-not $NoShortcut) {
    $link = (New-Object -ComObject WScript.Shell).CreateShortcut((Join-Path ([Environment]::GetFolderPath('Desktop')) 'Breachfall.lnk'))
    $link.TargetPath = Join-Path $To 'Breachfall.exe'
    $link.WorkingDirectory = $To
    $link.Description = 'Breachfall (versione di prova)'
    $link.Save()
}
$size = (Get-ChildItem $To -Recurse -File | Measure-Object Length -Sum).Sum / 1GB
Write-Host ("Gioco pronto in {0} ({1:N1} GB)." -f $To, $size) -ForegroundColor Green
exit 0
