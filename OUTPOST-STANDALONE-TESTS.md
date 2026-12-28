# Factory Outpost standalone package and FoundryLab test

This is a private Windows Steam Shipping candidate for CL 588266 and SML 3.12.1. [Source checkpoint](https://github.com/darylbwickham-design/FactoryOutpost/tree/c29d12d6f6a69a5a5c80ffd116c86f089e0a7180) · Package (local test record) · Checksums (local test record) · Machine-readable test record (local test record).

**Qualification remains open.** The stock package reached the world in both SML-only sessions. Both sessions stopped making observable progress before gameplay assertions and reached the supervisor's timeout. The successful two-mod gameplay runs used a diagnostic build. No public binary was released.

## Build and isolation

- Clean separate UHT and UnrealBuildTool plans for the two-mod project and the three-mod consumer. Compiled the new Win64 Shipping module actions against matching SDK import libraries. The shipping import table has SML, game and engine dependencies only. Neither the standalone build plan nor the module manifest requires Factory Parts. FoundryLab imports Outpost by design.
- Verified 120 source, example, descriptor and asset files against the development checkpoint, ignoring text newline differences. The eight versioned source fragments reconstruct Lance.bin with SHA-256 `FA4FB468EABF1BACDF69BA072D50E7241382AB8FBAF0316360123DEAC07A210C`. The standalone source gate passed for 74 source files, 42 assets and 28 bridge fields.
- Reused existing Outpost cook containers after matching all 42 editable assets and the rig to the earlier cook inputs. That cook was made in a multi-mod workspace. This pass rebuilt the code and packaged only Outpost. The ZIP has seven entries. Verified all seven by SHA-256 after extraction. The source ZIP for reused content is identified by hash in the verification file.
- DX12 offscreen at 960 × 540, hidden on inactive Windows desktops. Each process had its own single-process job, disposable user data, temporary files, local saves and log. Only private copies of the game were launched. Each log confirms audio disabled and Steam online subsystem disabled. Steam client DLLs still loaded in the offline HUB process. No system volume changes or live game launches. No Parts, Industry or Campaign modules mounted.
- Raw run folders are under `Runs`. Each includes session.txt, Game.log and exit.json. Gameplay captures are under `User\Saved\FactoryOutpost`. Test processes that reached a timeout were stopped by their own job. Exit 124 is the supervisor timeout, not a recorded engine crash.

## Standalone results

| Run | What happened |
|---|---|
| Standalone | SML and unmodified Outpost mounted. The world loaded, the native descriptor replacements registered and a local autosave was created. No gameplay capture before the 115 s timeout. |
| HubStandalone | Same two modules, onboarding enabled. No gameplay capture before the 195 s timeout. |
| NativeDiagnostic | Same two mod names, with a diagnostic Outpost DLL. All 28 profile checks passed. Normal exit. |
| HubDiagnostic | Diagnostic Outpost DLL. All 16 profile checks passed. All six tutorial upgrades paid and purchased in order. Storage visible at 1, locker visible at 3. Integrated bench crafting and ship departure and return passed. Normal exit. |

The diagnostic DLL linked the same Outpost objects with one extra test object. It supplies desktop hardware classification for the offline game settings query in the isolated diagnostic path. Previous investigations observed a Steam client wait there. This pass did not capture the stopped threads' stacks or prove the reason for the timeouts. The package excludes that object.

### Native progression and Rift

- Vanilla building and progression selections were active with fingerprint `factoryoutpost.vanilla.1`. Two sites and both models were ready. The six input placement check and bench disable and inherit checks passed.
- An inventory payment reduced the initial bill from 50 to 30. Six belts supplied five items each and cleared it. The next bills credited 2,100, 3,100, 1,350 and 2,456 items. Five shipments recorded serials 1 through 5. The ending opened, phase 7 reported completion and the target cleared. The final native serial was 7 after the ending phases.
- `nativeSendPassed` remained false. The probe compares current phase with a mutable shipment target that advances during the test and remains phase 5 after launch. The separate history and final phase checks establish progression. Do not treat all individual assertions as green.
- Captured installed poses 0, 1, 3 and 8. Final pose 8 had four collision bodies, positive drum and upper-fin hits, a clear bore and crown gap, and no pending obstruction. These are sampled results. The normal-speed animation ran without exhaustive intermediate sampling.
- The test directly constructed at elevated coordinates after the holograms rejected the floating positions. This exercises physical actors and native gameplay. It cannot establish normal placement, ladder reach or terrain acceptance.

## Independent provider

The consumer used the unmodified versioned [FoundryLab header](https://github.com/darylbwickham-design/FactoryOutpost/blob/c29d12d6f6a69a5a5c80ffd116c86f089e0a7180/Developer/FoundryLabExample.h) and [service JSON](https://github.com/darylbwickham-design/FactoryOutpost/blob/c29d12d6f6a69a5a5c80ffd116c86f089e0a7180/Developer/FoundryLab.Profile.Service.json). The test-only world module registers Workshop at construction and conditionally registers Service. It records the active profile, order, guide, native controls, settings, payment and duplicate attempt. The test positions an isolated character at the Rift terminal and invokes the authoritative SubmitOrder method directly. Manual UI interaction and remote RPC delivery were not exercised.

| Run | What happened |
|---|---|
| FoundryBase | Unmodified Outpost, SML and FoundryLab mounted. Three world modules discovered. No payment report before the 190 s timeout. |
| FoundryWorkshop | Diagnostic Outpost. Workshop selected with native controls, one ten-plate order, one guide row, movement 2, six registered inputs and range 3,500. First payment reduced the inventory from 270 to 260. Retry rejected with 260 remaining and one completed order. |
| FoundryService | The initial JSON-only pak lacked an IoStore companion. Unreal reported the missing .utoc. Registry and world plan rejected the missing settings. The profile fingerprint was empty, the two probe actors were stock game classes and no provider payment ran. Default field values and the generic profile-check flag alone would have misreported success. |
| FoundryLoose | Staging the same JSON loose confirmed one extension, range 4,200 and five registered inputs. Input 6 was unregistered. The order and duplicate checks passed. The longer run found pose 2 installed by the 90 s sample after the 75 s transition sample. |
| FoundryPacked | Unmodified package verified byte-for-byte. The desktop response came from the private FoundryLab test DLL. Unreal mounted the JSON pak and its .utoc and .ucas companions. No loose settings file was present. The profile fingerprint matched FoundryLoose. Only inputs 1–5 remained registered. Inventory went from 270 to 260 on payment and stayed at 260 on retry. The 90 s and 105 s samples both showed installed pose 2. Normal exit. |

For the UFS test the JSON was mapped under `../../../FactoryGame/Mods/FoundryLab/Content/Outpost/Profiles/`. UnrealPak generated a FoundryLab DLC container with no asset package imports using the matching cook metadata. The startup message about a pending root path did not prevent the file read. The Workshop fingerprint is `a723dda821cec0721c85317c6aa9c0a6`. Both Service variants produced `c36428e9704409f335465e7e183a67bc`. The QA-only consumer archive contains instrumentation and is unsuitable for distribution.

## Limits

- Separate uninstrumented gameplay qualification is still required. A matching private offline test without a desktop response stalled with and without the consumer. Neither an ordinary player crash nor a root cause was established.
- Only single-player, local authority, DX12 and Steam CL 588266 were tested here. No multiplayer, dedicated server, live Steam, Vulkan, cross-version migration, reload, campaign adapter, full terrain sweep, seasonal gift regression or complete HUD/terminal UI test in this pass. The order fixture checks the selected reward-free order and inventory delta. It does not test granting a reward.
- Native runs logged offline backend binding errors and an SML session-settings sort error. Muted narration also logged the missing audio device. No assertion that these logs were error-free or that unrelated game UI is qualified.
