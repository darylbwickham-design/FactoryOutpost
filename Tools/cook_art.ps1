param([string]$Engine='D:/UECSS87/Engine')
$ErrorActionPreference='Stop'
$pluginRoot=[IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..'))
$modularRoot=[IO.Path]::GetFullPath((Join-Path $pluginRoot '../..'))
& py -3 (Join-Path $PSScriptRoot 'stage_art.py')
if ($LASTEXITCODE) { throw 'Art staging failed.' }
$project=Join-Path $modularRoot 'tmp/OutpostArt/OutpostArt.uproject'
$evidence=Join-Path $pluginRoot 'Evidence'
New-Item -ItemType Directory -Force -Path $evidence | Out-Null
$editor=Join-Path $Engine 'Binaries/Win64/UnrealEditor-Cmd.exe'
& py -3 (Join-Path $PSScriptRoot 'extract_rig.py')
if ($LASTEXITCODE) { throw 'Published rig verification failed.' }
& $editor $project -run=pythonscript "-script=$(Join-Path $PSScriptRoot 'remap_art.py')" -nullrhi -unattended -nosplash "-abslog=$(Join-Path $evidence 'art-remap.log')"
if ($LASTEXITCODE) { throw 'Art remapping failed.' }
$content=Join-Path $modularRoot 'tmp/OutpostArt/Plugins/FactoryOutpost/Content'
Copy-Item -LiteralPath $content -Destination $pluginRoot -Recurse -Force
Copy-Item -LiteralPath (Join-Path $modularRoot 'tmp/OutpostArt/remap-result.json') -Destination (Join-Path $evidence 'art-dependencies.json') -Force
& $editor $project -run=cook -targetplatform=Windows "-CookDir=$content" -unattended -nullrhi -NoAssetRegistryCache "-abslog=$(Join-Path $evidence 'art-cook.log')"
if ($LASTEXITCODE) { throw 'Art cooking failed.' }
& py -3 (Join-Path $PSScriptRoot 'pack_art.py')
if ($LASTEXITCODE) { throw 'Art packaging failed.' }
