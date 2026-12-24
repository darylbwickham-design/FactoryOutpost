param(
    [ValidateSet('FactoryGameSteam','FactoryGameEGS','FactoryEditor','FactoryServer')]
    [string]$Target='FactoryGameSteam',
    [ValidateSet('Shipping','Development')]
    [string]$Configuration='Shipping',
    [string]$Engine='D:/UECSS87/Engine',
    [switch]$WholeProject,
    [switch]$Recompile
)
$ErrorActionPreference='Stop'
$pluginRoot=[IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..'))
$projectRoot=[IO.Path]::GetFullPath((Join-Path $pluginRoot '../../../tmp/FO'))
$project=Join-Path $projectRoot 'FactoryGame.uproject'
if (!(Test-Path -LiteralPath $project)) { throw 'Stage the private SDK before building.' }
$destination=Join-Path $projectRoot 'Mods/FactoryOutpost'
New-Item -ItemType Directory -Force -Path $destination | Out-Null
Copy-Item -LiteralPath (Join-Path $pluginRoot 'FactoryOutpost.uplugin') -Destination $destination -Force
$sourceRoot=Join-Path $pluginRoot 'Source'
Get-ChildItem -LiteralPath $sourceRoot -File -Recurse | ForEach-Object {
    $relative=[IO.Path]::GetRelativePath($sourceRoot,$_.FullName)
    $sourceTarget=Join-Path (Join-Path $destination 'Source') $relative
    $changed=!(Test-Path -LiteralPath $sourceTarget)
    if (!$changed) { $changed=(Get-FileHash -LiteralPath $_.FullName).Hash -ne (Get-FileHash -LiteralPath $sourceTarget).Hash }
    if ($changed) {
        New-Item -ItemType Directory -Force -Path ([IO.Path]::GetDirectoryName($sourceTarget)) | Out-Null
        Copy-Item -LiteralPath $_.FullName -Destination $sourceTarget -Force
        # A source edit made during an earlier build can predate its object file.
        # UBT must see the time of this changed private SDK copy.
        [IO.File]::SetLastWriteTimeUtc($sourceTarget,[DateTime]::UtcNow)
    }
}
if ($Recompile) {
    Get-ChildItem -LiteralPath (Join-Path $destination 'Source') -Filter '*.cpp' -File -Recurse | ForEach-Object {
        [IO.File]::SetLastWriteTimeUtc($_.FullName,[DateTime]::UtcNow)
    }
}
$logFolder=Join-Path $pluginRoot 'Evidence'
New-Item -ItemType Directory -Force -Path $logFolder | Out-Null
[string[]]$moduleArguments=@()
if (!$WholeProject) { $moduleArguments=@('-Module=FactoryOutpost') }
& (Join-Path $Engine 'Build/BatchFiles/Build.bat') $Target Win64 $Configuration "-Project=$project" @moduleArguments -NoHotReload -NoUBTMakefiles -DisableAdaptiveUnity -MaxParallelActions=4 -NoUBA "-Log=$(Join-Path $logFolder ($Target+'-'+$Configuration+'.log'))"
$buildExitCode=$LASTEXITCODE
if ($buildExitCode -eq 0) {
    $sourceManifest=@(Get-ChildItem -LiteralPath (Join-Path $destination 'Source') -File -Recurse | Sort-Object FullName | ForEach-Object {
        @{path=[IO.Path]::GetRelativePath($destination,$_.FullName);sha256=(Get-FileHash -LiteralPath $_.FullName -Algorithm SHA256).Hash.ToLowerInvariant()}
    })
    $moduleBinary=Join-Path $destination ('Binaries/Win64/'+$(if ($Target -eq 'FactoryEditor') {'UnrealEditor-FactoryOutpost.dll'} else {$Target+'-FactoryOutpost-Win64-'+$Configuration+'.dll'}))
    $buildRecord=@{target=$Target;configuration=$Configuration;gameBuild='588266';smlVersion='3.12.1';completedUtc=[DateTime]::UtcNow.ToString('o');sources=$sourceManifest}
    if (Test-Path -LiteralPath $moduleBinary) {$buildRecord.binary=@{name=[IO.Path]::GetFileName($moduleBinary);sha256=(Get-FileHash -LiteralPath $moduleBinary -Algorithm SHA256).Hash.ToLowerInvariant();bytes=(Get-Item -LiteralPath $moduleBinary).Length}}
    $buildRecord | ConvertTo-Json -Depth 6 | Set-Content -LiteralPath (Join-Path $logFolder ($Target+'-'+$Configuration+'-build.json'))
}
exit $buildExitCode

