param([switch]$Onboarding, [switch]$NativeFixture, [switch]$PaymentFixture, [switch]$VisualFixture, [switch]$BeltFixture, [switch]$SendFixture, [switch]$CarrierFixture, [switch]$SettingsFixture, [switch]$SaveFixture, [switch]$HubFixture, [switch]$MenuFixture, [switch]$GroundFixture, [switch]$CampaignFixture, [ValidateSet('Grass Fields','Rocky Desert','Northern Forest','DuneDesert')][string]$Region='Grass Fields', [string]$ReloadUser, [string]$FixtureOrigin)
$ErrorActionPreference='Stop'
function Copy-ProbeFile([string]$Source,[string]$Destination) {
    $fileTarget=if (Test-Path -LiteralPath $Destination -PathType Container) {Join-Path $Destination ([IO.Path]::GetFileName($Source))} else {$Destination}
    if ((Test-Path -LiteralPath $fileTarget) -and (Get-FileHash -LiteralPath $Source).Hash -eq (Get-FileHash -LiteralPath $fileTarget).Hash) {return}
    Copy-Item -LiteralPath $Source -Destination $Destination -Force
}
$pluginRoot=[IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..'))
$workspace=[IO.Path]::GetFullPath((Join-Path $pluginRoot '../../..'))
$runtime=Join-Path $workspace 'tmp/FORun'
$dll=Join-Path $workspace 'tmp/FO/Mods/FactoryOutpost/Binaries/Win64/FactoryGameSteam-FactoryOutpost-Win64-Shipping.dll'
if (!(Test-Path -LiteralPath $dll)) { throw 'Build the Steam module first.' }
if (Test-Path -LiteralPath (Join-Path $runtime 'FactoryGame/Mods/Highwater')) { throw 'Probe runtime contains Highwater.' }
$target=Join-Path $runtime 'FactoryGame/Mods/FactoryOutpost'
$binaries=Join-Path $target 'Binaries/Win64'
New-Item -ItemType Directory -Force -Path $binaries | Out-Null
Copy-ProbeFile (Join-Path $pluginRoot 'FactoryOutpost.uplugin') $target
Copy-ProbeFile $dll $binaries
$manifest=@{
    BuildId='588266'
    Modules=@{FactoryOutpost='FactoryGameSteam-FactoryOutpost-Win64-Shipping.dll'}
}
$manifest | ConvertTo-Json -Depth 4 | Set-Content (Join-Path $binaries 'FactoryGameSteam-Win64-Shipping.modules')
$stamp=Get-Date -Format 'yyyyMMdd-HHmmss'
$testUser=Join-Path $workspace ("tmp/FOUser-"+$stamp)
if ($ReloadUser) {
    $testUser=[IO.Path]::GetFullPath($ReloadUser)
    $allowedPrefix=[IO.Path]::GetFullPath((Join-Path $workspace 'tmp/FOUser-'))
    if (!$testUser.StartsWith($allowedPrefix,[StringComparison]::OrdinalIgnoreCase) -or !(Test-Path -LiteralPath $testUser -PathType Container)) {
        throw 'Reload is restricted to an existing private FOUser test directory.'
    }
    if ($NativeFixture -or $PaymentFixture -or $SaveFixture -or $SettingsFixture) { throw 'Reload must not create or pay fixture buildings.' }
}
New-Item -ItemType Directory -Force -Path $testUser | Out-Null
$recordFolder=Join-Path $testUser 'Saved/FactoryOutpost'
New-Item -ItemType Directory -Force -Path $recordFolder | Out-Null
$buildRecord=Join-Path $pluginRoot 'Evidence/FactoryGameSteam-Shipping-build.json'
if (Test-Path -LiteralPath $buildRecord) { Copy-Item -LiteralPath $buildRecord -Destination (Join-Path $recordFolder ('build-'+$stamp+'.json')) }
$log=Join-Path $pluginRoot ('Evidence/native-'+$stamp+'.log')
$skip=if ($Onboarding) {0} else {1}
$commands=if ($ReloadUser) {'t.MaxFPS 30,open /Game/FactoryGame/Map/GameLevel01/Persistent_Level?loadgame=FactoryOutpost_Partial'} else {'t.MaxFPS 30'}
$arguments=@(
    'FactoryGame',
    '-NoSteam','-Offline','-NoEOS','-NoMCP','-RenderOffScreen','-Windowed','-ResX=960','-ResY=540',
    '-nosplash','-NoMovie','-NoAnalytics','-NoCrashDialog','-NoCrashReports','-unattended','-nosound',
    '-SavesUseProjectSavedDir','-FactoryOutpostProbe','-FactoryOutpostValidate','-FactoryOutpostExitAfterProbe',
    ('-userdir="'+$testUser+'"'),('-abslog="'+$log+'"'),
    ('-ExecCmds="'+$commands+'"')
)
if (!$ReloadUser) {$arguments+=('-FactoryOutpostStartRegion="'+$Region+'"')}
if ($Onboarding) {$arguments+='-FactoryOutpostOnboarding'}
if ($MenuFixture) {$arguments+='-FactoryOutpostMenuFixture'}
if ($GroundFixture) {$arguments+='-FactoryOutpostGroundFixture'}
if ($CampaignFixture) {
    if (!$SendFixture) {throw 'Campaign fixture requires the native send fixture.'}
    $arguments+='-FactoryOutpostCampaignFixture'
}
if ($FixtureOrigin) {
    if ($FixtureOrigin -notmatch '^X=-?[0-9.]+ Y=-?[0-9.]+ Z=-?[0-9.]+$') {throw 'Fixture origin must be X=number Y=number Z=number.'}
    $arguments+=('-FactoryOutpostFixtureOrigin="'+$FixtureOrigin+'"')
}
if ($NativeFixture) { $arguments += '-FactoryOutpostNativeFixture' }
if ($HubFixture) {
    if (!$NativeFixture -or !$Onboarding -or $PaymentFixture -or $SaveFixture -or $SettingsFixture) { throw 'HUB fixture requires fresh onboarding construction without other payment fixtures.' }
    $arguments += '-FactoryOutpostHubFixture'
}
if (!$CarrierFixture) { $arguments += '-FactoryOutpostNativeControl' }
if ($PaymentFixture) {
    if (!$NativeFixture) { throw 'Payment fixture requires a fresh native construction fixture.' }
    $arguments += '-FactoryOutpostPaymentFixture'
}
if ($VisualFixture -or $CarrierFixture) {
    $packageGroup=if ($CarrierFixture) {'Development'} else {'Art'}
    $package=Join-Path $workspace ('OvertimeModular/output/FactoryOutpost/'+$packageGroup+'/FactoryOutpostFactoryGame-Windows.pak')
    if (!(Test-Path -LiteralPath $package)) { throw 'Cook and package migrated art first.' }
    $pakFolder=Join-Path $target 'Content/Paks/Windows'
    New-Item -ItemType Directory -Force -Path $pakFolder | Out-Null
    Copy-ProbeFile $package $pakFolder
    Copy-ProbeFile ([IO.Path]::ChangeExtension($package,'utoc')) $pakFolder
    Copy-ProbeFile ([IO.Path]::ChangeExtension($package,'ucas')) $pakFolder
    if ($VisualFixture) { $arguments += '-FactoryOutpostVisualFixture' }
}
if ($CarrierFixture) {
    if (!$NativeFixture -and !$ReloadUser) { throw 'Carrier fixture requires fresh native construction or a private reload.' }
    $arguments += '-FactoryOutpostCarrierFixture'
}
if ($SettingsFixture) {
    if (!$CarrierFixture) { throw 'Settings fixture requires Factory Outpost carriers.' }
    $arguments += '-FactoryOutpostSettingsFixture'
}
if ($SaveFixture) {
    if (!$SettingsFixture -or $BeltFixture) { throw 'Save fixture requires the settings fixture and no flowing belts.' }
    $arguments += '-FactoryOutpostSaveFixture'
}
if ($BeltFixture) {
    if (!$NativeFixture -or !$PaymentFixture) { throw 'Belt fixture requires native construction and partial payment.' }
    $arguments += '-FactoryOutpostBeltFixture'
}
if ($SendFixture) {
    if (!$BeltFixture) { throw 'Send fixture requires a completed six-belt flow test.' }
    $arguments += '-FactoryOutpostSendFixture'
}
$process=Start-Process -FilePath (Join-Path $runtime 'Engine/Binaries/Win64/FactoryGameSteam-Win64-Shipping.exe') -ArgumentList $arguments -WorkingDirectory $runtime -WindowStyle Hidden -PassThru
Write-Output "Probe PID $($process.Id)"
Write-Output "Log $log"
Write-Output "User $testUser"
