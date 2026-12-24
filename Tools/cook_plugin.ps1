param([string]$Engine='D:/UECSS87/Engine')
$ErrorActionPreference='Stop'
$pluginRoot=[IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..'))
$workspace=[IO.Path]::GetFullPath((Join-Path $pluginRoot '../../..'))
$sdk=Join-Path $workspace 'tmp/FO'
$project=Join-Path $sdk 'FactoryGame.uproject'
$content=Join-Path $sdk 'Mods/FactoryOutpost/Content'
$cooked=[IO.Path]::GetFullPath((Join-Path $sdk 'Mods/FactoryOutpost/Saved/Cooked'))
if (!$cooked.StartsWith($workspace+[IO.Path]::DirectorySeparatorChar,[StringComparison]::OrdinalIgnoreCase) -or
    $cooked -ne [IO.Path]::GetFullPath((Join-Path $workspace 'tmp/FO/Mods/FactoryOutpost/Saved/Cooked'))) {
    throw 'Refusing to clean an unexpected cook directory.'
}
if (Test-Path -LiteralPath $cooked) { Remove-Item -LiteralPath $cooked -Recurse -Force }
Copy-Item -LiteralPath (Join-Path $pluginRoot 'Content') -Destination (Join-Path $sdk 'Mods/FactoryOutpost') -Recurse -Force
# Keep this override in the private SDK. Standalone containers embed material shader maps.
$config=Join-Path $sdk 'Config/DefaultGame.ini'
$settings=Get-Content -LiteralPath $config -Raw
$settings=$settings -replace 'bShareMaterialShaderCode=True','bShareMaterialShaderCode=False'
Set-Content -LiteralPath $config -Value $settings
& (Join-Path $Engine 'Binaries/Win64/UnrealEditor-Cmd.exe') $project -run=cook -targetplatform=Windows -DLCName=FactoryOutpost -BasedOnReleaseVersion=SMLNonExistentBasedOnReleaseVersion -AllowUncookedAssetReferences -errorOnEngineContentUse "-CookDir=$content" -unattended -nullrhi -NoAssetRegistryCache "-abslog=$(Join-Path $pluginRoot 'Evidence/plugin-cook.log')"
if ($LASTEXITCODE) { throw 'Factory Outpost DLC cook failed.' }
