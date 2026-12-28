# FoundryLab standalone integration check

The [corrected example](https://github.com/darylbwickham-design/FactoryOutpost/blob/c29d12d6f6a69a5a5c80ffd116c86f089e0a7180/Developer/FoundryLabExample.h) matched the wiki header and the compiled input. SHA-256 C5C316086FED743DCD57C1371756544E9E35E1BC18E3C1A36AF24276509E0048.

## Build

Windows x64 FactoryEditor Development, CSS Unreal 5.6.1, MSVC 14.44, SML 3.12.1. In a separate SDK tree, UnrealBuildTool and Unreal Header Tool generated the build actions and reflection code. The build ran the generated compile, resource and link actions for both modules with prebuilt SDK and SML libraries. The first link needed the SDK import libraries restored after build planning. Both DLLs linked. All 75 Outpost source/build inputs matched the canonical files. The FoundryLab module compiled the wiki world module and the exact header. No shipping build, cook or release.

The logs list exactly three mounted mods. DLL import checks, plugin discovery and runtime module checks found no Factory Parts. The bridge was absent. The test used the editor commandlet with NullRHI, audio disabled and Steam disabled. Unreal's automatic trace helpers exited normally.

## Results

| Run | Harness checks passed | Commandlet exit | Evidence |
|---|---:|---:|---|
| Normal scope | 77 | 0 | Assertions (local test record) · Log (local test record) |
| FoundryLab.Workshop selection | 21 | 0 | Assertions (local test record) · Log (local test record) |
| Mismatched base | 13 | 1 | Assertions (local test record) · Log (local test record) |

No harness assertion failed. The rejection test deliberately requires Workshop while only the vanilla base is selected. Outpost logged Wrong base profile or revision and left no applied plan or staged definition. Unreal treats that log error as a nonzero process exit. The initial combined run included this expected error. The table counts only the separate final runs. The positive runs logged 18 editor warnings each and zero errors.

The [harness](FoundryChecksCommandlet.cpp) supplies SML world ownership and the native six-port offer in fresh editor worlds. It directly invokes the example helpers and the real Outpost registry and plan. It checks native layout identity, ten iron plates and motion 2, JSON service activation, input 06 disabled, input 05 retained, pad 03, 4200 cm service range, no linked collector by default, both registration orders, late rejection and the legacy offer. Snapshots were inspected before game-world binding. The test deliberately checks that public readiness has not fired at that stage.

This does not verify SML automatic gameplay lifecycle dispatch, actual inventory spending, UI, world save/reload, a packaged consumer, multiplayer or the optional Parts adapter.
