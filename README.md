> **Historical archive.** See the [source snapshots and recovery instructions](Archive/README.md). Use the [development branch](https://github.com/darylbwickham-design/FactoryOutpost/tree/development-0.11.4) for active work.

# Factory Outpost

**Development 0.11.4-dev · API 1.1 · Satisfactory CL 588266**

Outpost and Rift replace HUB and Space Elevator presentation. Native progression stays active in ordinary worlds unless a provider explicitly requests changes. Third-party mods can define services, milestones, orders and field-level balance changes without depending on a particular campaign.

[Wiki](https://github.com/darylbwickham-design/FactoryOutpost/wiki) · [Setup](https://github.com/darylbwickham-design/FactoryOutpost/wiki/Setup) · [Public API](https://github.com/darylbwickham-design/FactoryOutpost/wiki/Reference) · [Provider guide](Developer/PROVIDERS.md) · [Troubleshooting and verification limits](https://github.com/darylbwickham-design/FactoryOutpost/wiki/Diagnostics)

## Start from source

Use the development branch with the matching SML SDK. The [plugin descriptor](FactoryOutpost.uplugin) requires SML ^3.12.1 as its only mod dependency. ProceduralMeshComponent ships with the engine. Read the [standalone and optional bridge guide](Developer/STANDALONE.md) before upgrading. This source revision still needs a clean build and in-game qualification. Older 0.11.4 binaries require Parts. Match the development source and packaged versions on all roles. The historical tag is a separate checkpoint.

1. Place this checkout at `Mods/FactoryOutpost` in a matching mod development project. Keep the folder and mod reference spelled FactoryOutpost.
2. From that directory run `py -3 BuildAssets/restore_lance.py` on Windows with Python 3.11 or newer. On other systems use an equivalent Python interpreter. The script verifies the eight tracked [rig parts](BuildAssets/LanceParts) and writes Content/Lance.bin. Never commit the assembled file.
3. Confirm the [public headers](Source/FactoryOutpost/Public) and the editable Content assets are present. Build and package with your matching SML toolchain. The historical authoring scripts are unnecessary for assembly or installation. Review their original paths before any regeneration.
4. Test first in a fresh standalone world. Type `/outpost mode` to check the campaign scope. Inspect the registry after readiness for the actual Outpost profile and extensions.

## Try an independent consumer

Copy [FoundryLabExample.h](Developer/FoundryLabExample.h) into the consumer module. See the [FoundryLab walkthrough](https://github.com/darylbwickham-design/FactoryOutpost/wiki/FoundryLab-1-1) for registration options and expected results.

See [service settings](Developer/FoundryLab.Profile.Service.json) and the [schema](Developer/outpost-settings.schema.json). These are developer examples, not an auto-selected campaign. Follow the [C++ setup](https://github.com/darylbwickham-design/FactoryOutpost/wiki/Cpp) or [Blueprint setup](https://github.com/darylbwickham-design/FactoryOutpost/wiki/Blueprint).

## Offline checks

Run from this directory after restoring the rig. The last command uses the Visual Studio x64 developer prompt.

```powershell
py -3 Developer/verify-standalone.py
pwsh -NoProfile -File Developer/verify-provider.ps1
node Developer/verify_outpost.cjs
cl /nologo /std:c++20 /Zs Developer/OutpostProviderRules.test.cpp
```

These tests cover schema cases, source invariants, rig geometry and selection rules. They do not certify a packaged consumer, networking or compatibility with an existing save. This is a development checkpoint, not a new mod release.
