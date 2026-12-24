param([switch]$NativeFixture,[switch]$BeltFixture,[switch]$SendFixture)
$ErrorActionPreference='Stop'
$pluginRoot=[IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..'))
$workspace=[IO.Path]::GetFullPath((Join-Path $pluginRoot '../../..'))
$runtime=Join-Path $workspace 'tmp/FOServer'
$dll=Join-Path $workspace 'tmp/FO/Mods/FactoryOutpost/Binaries/Win64/FactoryServer-FactoryOutpost-Win64-Shipping.dll'
if (!(Test-Path -LiteralPath $dll)) {throw 'Build the FactoryServer module first.'}
foreach ($otherMod in @('Highwater','PollutionProtocol')) {
    if (Test-Path -LiteralPath (Join-Path $runtime ('FactoryGame/Mods/'+$otherMod))) {throw 'Private server contains another mod.'}
}
$target=Join-Path $runtime 'FactoryGame/Mods/FactoryOutpost'
$binaries=Join-Path $target 'Binaries/Win64'
New-Item -ItemType Directory -Force -Path $binaries | Out-Null
Copy-Item -LiteralPath (Join-Path $pluginRoot 'FactoryOutpost.uplugin') -Destination $target -Force
Copy-Item -LiteralPath $dll -Destination $binaries -Force
@{BuildId='588266';Modules=@{FactoryOutpost='FactoryServer-FactoryOutpost-Win64-Shipping.dll'}} |
    ConvertTo-Json -Depth 4 | Set-Content (Join-Path $binaries 'FactoryServer-Win64-Shipping.modules')
$packages=Join-Path $workspace 'OvertimeModular/output/FactoryOutpost/Development'
$pakFolder=Join-Path $target 'Content/Paks/WindowsServer'
New-Item -ItemType Directory -Force -Path $pakFolder | Out-Null
foreach ($extension in @('pak','utoc','ucas')) {
    Copy-Item -LiteralPath (Join-Path $packages ('FactoryOutpostFactoryGame-Windows.'+$extension)) -Destination $pakFolder -Force
}
$stamp=Get-Date -Format 'yyyyMMdd-HHmmss'
$testUser=Join-Path $workspace ('tmp/FOServerUser-'+$stamp)
New-Item -ItemType Directory -Force -Path $testUser | Out-Null
$log=Join-Path $pluginRoot ('Evidence/server-'+$stamp+'.log')
$arguments=@('FactoryGame','-NoSteam','-Offline','-NoEOS','-NoMCP','-nullrhi','-nosound','-NoAnalytics','-NoCrashDialog','-NoCrashReports','-unattended',
    '-Port=15877','-multihome=127.0.0.1','-SavesUseProjectSavedDir','-FactoryOutpostProbe','-FactoryOutpostValidate','-FactoryOutpostExitAfterProbe',
    ('-userdir="'+$testUser+'"'),('-abslog="'+$log+'"'),
    '-ExecCmds="open /Game/FactoryGame/Map/GameLevel01/Persistent_Level?sessionName=OutpostServerTest?skipOnboarding=1"')
if ($NativeFixture) {$arguments+='-FactoryOutpostNativeFixture';$arguments+='-FactoryOutpostCarrierFixture'}
if ($BeltFixture) {
    if (!$NativeFixture) {throw 'Server belt fixture requires native construction.'}
    $arguments+='-FactoryOutpostPaymentFixture';$arguments+='-FactoryOutpostBeltFixture'
}
if ($SendFixture) {
    if (!$BeltFixture) {throw 'Server send fixture requires a completed belt bill.'}
    $arguments+='-FactoryOutpostSendFixture'
}
$exe=Join-Path $runtime 'Engine/Binaries/Win64/FactoryServer-Win64-Shipping-Cmd.exe'
$process=Start-Process -FilePath $exe -ArgumentList $arguments -WorkingDirectory $runtime -WindowStyle Hidden -PassThru
Write-Output "Server PID $($process.Id)"
Write-Output "Log $log"
Write-Output "User $testUser"
