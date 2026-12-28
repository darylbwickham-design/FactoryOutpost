# Factory Outpost isolated game testing

> For the subsequent gift fix, stage checks, crash controls and updated local candidate, see [FICSMAS and Rift settlement](OUTPOST-RIFT-REGRESSION.md). The results and remaining items below describe the original package.

This record covers the local CL 588266 Steam Win64 candidate tested on 27 December 2026 UTC. The [build and engine checks](OUTPOST-VERIFICATION.md) are separate. The engine checks use stub game APIs.

## Outcome

**Standalone gameplay worked with a test-only desktop hardware fixture. Release qualification is still open.** The principal issues are a seasonal pickup that held the final Rift collision in the old pose, a Vulkan shutdown crash, a DX12 travel crash in one configuration and a hardware query that stalled the unmodified package in this offline environment.

The native game completed all six tutorial upgrades, crafting, the milestone ship round trip, six belt feeds, inventory payments, all five Project Assembly shipments and launch. The partial bill, site identities, building policy, linked storage and an occupied pad survived fresh processes. The player climbed both entrances on the Dune site. Both renderers installed pose 8 after a controlled obstruction cleared.

The 19 attempts comprise nine clean exits, seven supervisor stops, a startup error before logging and two access violations. Some diagnostic runs intentionally tested rejection. Process exit counts are not gameplay pass counts. There were no edits to canonical source or authored assets in this testing pass. The candidate and all 71 build inputs were checked again. Test binaries are local only. The session folder occupies approximately 24.5 GiB, including two independent runtime trees, and is excluded from distribution.

## Test boundary

* The source was an existing QA runtime. The private copy has 701 verified stock runtime and SML files. Installation of the two local packages brought the initial file count to 714. The only mod directories were SML 3.12.1, FactoryParts 0.4.1-dev and FactoryOutpost 0.11.4-dev. The 0.4.5 version in the release archive name belongs to Industry. No Industry or Overtime module was installed.
* The Outpost DLL SHA-256 was `A9D701E77246066F1924621D3F69CF66284601218B5E8D8151D5A58D3D84A1E5`. A separate diagnostic tree used the same Outpost objects with a frame counter and delayed Unreal stack sample. Diagnostic captures are excluded from candidate qualification.
* Each process ran on an inactive Windows desktop inside a single-process job. The supervisor checked its copy, isolated user data and temporary paths, disabled Steam, audio, cloud and online gameplay, and selected project-local saves. Only the shipping binary in the private copy was started. No game launcher or live save path was used. The test job had no child process allowance. NVIDIA Streamline logged blocked helper launches on DX12. No system volume changes were made.
* Session evidence (local test record) includes command lines, startup logs, supervisor results and for later runs process CPU and working set samples. Test profiles (local test record) hold disposable saves. A supervisor status of 124 means the QA job stopped without a completed exit. It does not establish a game crash. These artifacts are local and excluded from the distributable.

## Offline bootstrap findings

The first packaging smoke attempt (`terrainDX12`) stopped before engine logging with exit 1. Supplying the packaged project path fixed startup. The offscreen DX12 run duneDX12 (local test record) logged native descriptor replacement, loaded Dune Desert and wrote a disposable autosave. The private-window retry sandDX12 (local test record) reached descriptor registration. Neither returned a placement report. NullRHI runs duneNull (local test record) and offlineSand (local test record) stalled as well. Using the stock offline subsystem defaults still logged an unavailable online backend. An Unreal CPU trace requested on the latter run produced no trace file.

Native control (local test record) skipped the two replacements and milestone HUD binding. It also stopped after autosave. This control still loaded the Outpost DLL and its dependencies.

Two instrumented runs used the same object files plus a QA timing listener. The first (local test record) reached frame 338, and the second (local test record) reached frame 336. Both stopped advancing about ten seconds into gameplay, before the first 15-second probe. The second sample showed the desktop hardware query inside a checkbox default reaching Steam client libraries. The nearest exported game symbols were `UFGUserSettingLibrary::GetBoolValue`, `UFGUserSetting_CheckBox::GetDefaultValue` and `UFGGameUserSettings::IsRunningOnSteamDeckOrConsole`. The Unreal online subsystem explicitly reported Steam disabled. This sample identifies a wait on the offline path. It does not explain the historical rig wait or implicate Outpost in a renderer hang.

## Gameplay results

### Hardware fixture and standalone save

The Dune, reload and Assembly probes used a separate desktop fixture (local test record) linked with the existing Outpost shipping objects, SHA-256 `CEC508137F05EBC54235FE8A65BA1E6FE6FAF82FBE0C4185AF00110A9436D6EA`. In the private diagnostic path only, SML supplies the desktop value for that device classification. It requires the probe, no-Steam and no-sound switches. The normal 15 s capture interval, animation speed, game rules and authored content remain unchanged. The unmodified package still needs independent end-to-end verification. The separate short-interval test build was never used.

| Run | Observed result | Interpretation |
| --- | --- | --- |
| Fixed origin (local test record) | Both funded previews were rejected. Each ground trace returned zero at the dedicated fixture's fixed coordinates. No structure or payment was created. | Valid missing-ground rejection. This does not exercise a real cliff. |
| Dune Desert player spawn (local test record) | Native HUB and elevator recipes resolved to Outpost and Rift. Both were funded with zero placement objections, and both preview positions matched the built actors within the probe's 1 cm tolerance. Hit coordinates were (256072, −134189, 4170) and (271072, −134189, 4016) cm. The platform fit recheck passed. | The ground fixture required normal hologram validation. This was an authoritative standalone run using NullRHI. |
| Hardware (local test record) | Both models ready, 308 HUB and 27 Rift physical parts, central floor collision present, 12 workshop deck hits, level 6, two generators and the correct terminal parent. Six native inlet locations matched. The bench toggle passed. | This world skipped onboarding. The level check alone does not exercise six purchases or demonstrate climbing. |
| Settings and payment (local test record) | Rejected a conflicting definition, hid storage, unregistered Input1, blocked a disabled manual payment without debit, and restored inherited controls. An enabled offer of 20 moved the bill from 50 to 30 with zero excess inventory. The save completion callback succeeded. | The fixture reapplied `factoryoutpost.test.safe` as building selection before saving. Progression remained `factoryoutpost.vanilla`. |
| Fresh DX12 process (local test record) | Loaded only the disposable partial save. Both original site IDs matched the manifest. Profile fingerprint `factoryoutpost.vanilla.1`, both selections, 30 due, hidden storage, Input1 off and Inputs 2–6 registered were preserved. The bench, locker, toilet, terminal, calendar, minigame and both generators reported visible. Rendered deck (local test record). | No repeated payment or fallback observed. One carrier screenshot cannot establish all interactions or geometry. |
| Rift state (local test record) | The first Dune sample reported pose 0, revision 1, one body and no drum. At 60 seconds and again after reload it reported pose 1, revision 2, one body, radial drum hit and no pending blocker. | Coarse sampling confirms the settled change and persistence. The exact last frame, player contact and all intermediate clearances were not directly observed. |

### Character movement at both entrances

The reloaded geometry (local test record) contains 21 visible front entrance pieces and 35 rear pieces. Each entrance has four short treads with 17 cm rise over 34 cm run and two rails. The front has 15 rungs and 403.69 cm rails. The rear has 29 rungs and 789.16 cm rails. Both openings are on a real Dune slope. This establishes independent adaptation at each entrance.

The character fixture (local test record) on the same Dune site used a clone of the disposable save, test DLL hash `52F9BDC09E8349A0D5782C15D7C8D000BFB45E5561504D6BB3C2D1D052762D72` for the instrumented Outpost module. It moved the player to a starting point 245 cm outside each climb volume, then supplied movement and view direction through the local game controller. It did not force a grab or set the character's climb mode. The movement trace (local test record) recorded four runs of 320 ticks each.

| Approach | Start foot Z relative to deck | Evidence |
| --- | ---: | --- |
| Front ascent | −613.25 cm | 36 ticks on the matching native ladder, finished grounded at local X +733 cm inside the platform. |
| Rear ascent | −1,005.35 cm | 69 ticks on the matching native ladder, finished grounded at local X −2,103 cm inside the platform. |
| Front reversal | −613.25 cm | Reversed partway, 27 downward ticks on the ladder, finished on the ground outside. |
| Rear reversal | −1,005.35 cm | Reversed partway, 46 downward ticks on the ladder, finished on the ground outside. |

All four runs retained normal movement input. This is a character simulation on a single slope. Stepping backward onto the ladder from the deck, side exits and crossing onto mixed foundations remain open.

### HUB upgrade path

The separate DX12 onboarding world (local test record) exercised the live game systems in the private process. The HUB itself was fixture-built. It purchased the native tutorials 1, 1.5, 2, 3, 4 and 5, with levels advancing from 0 through 6 in order. Storage became visible at level 1, and the locker became visible at level 3. The integrated Craft Bench completed a craft. Tier 1 milestone `Schematic_1-1` was paid and purchased. The ship departed and returned at world time 255 s. The compound HUB probe passed and the process exited normally. The probe grants materials and calls native functions. It does not prove manual interaction, correct HUD row cleanup, preserved shopping entries or the intro dialogue sequence.

For this run a timing observer (local test record) was linked alongside the desktop fixture, DLL hash `B05124C6672AD015FCD9C9EB58338EE92936F0FCEC659051E178174B43D8951E`. At a 40 FPS cap, the trace (local test record) contained 9,767 samples after the first 10 world seconds. Frame interval p50, p95, p99 and maximum were 25.00, 25.67, 26.69 and 189.68 ms. Game thread p99 was 5.17 ms, render thread 5.61 ms and GPU 10.55 ms. The largest gap needs follow-up even with steady percentiles.

### Linked storage, workshop persistence and dismantling

A local service fixture (local test record) with hash `9F1D28C723F463813AD20FB34E45E2D834002808FFB996082301D0F8BC5BB654` used two NullRHI processes, a clone of the partial save and real Mk.1 storage containers. Its assertion record (local test record) spans both processes.

* First session (local test record) rejected linking while disabled and a container outside the configured range after enablement. Registering and applying the test building profile enabled the near link. Seven matching pieces reduced the native amount due from 30 to 23 once. A named pad could be reserved, a competing occupant was rejected and double assignment was refused.
* Reload (local test record) preserved the link, 23 due and the occupied seat. Another actor could neither steal nor release it. Release by the saved occupant and disconnect both succeeded.
* The native dismantle interface allowed removal and returned four refund rows totalling 2,650 pieces for the Rift and one row totalling 20 for the HUB. It listed nine HUB children. The test queried the refund and directly invoked dismantling after releasing the seat. Both structures retired, the visible Outpost display count fell from one to zero and both independent storage actors survived. The system still listed two site records. `FindOrCreateCarrierSite` permits reuse of empty records. This test did not confirm record reuse, credit to player inventory, automatic refunds of progress, docked crane cleanup or dismantling with a seat still occupied.

### Native Project Assembly and presentation

The first windowed DX12 attempt (local test record) failed with status 3 and an access violation during map travel. The recorded stack includes FactoryGame, Core and RenderCore. World validation and the payment sequence had yet to start. The offscreen retry (local test record) used delayed travel. Both conditions changed, so this is not a diagnosis of the crash.

The retry used the native fixture's elevated layout. It intentionally constructs with invalid aim to clear terrain. Its support heights, stairs and floating ends are unsuitable for grading. Only the earlier Dune run tested successful normal placement.

* The manual offer reduced 50 to 30. Six belt sources supplied five pieces each. The remaining bill went from 30 to 25, 15, 5 and 0 across successive samples. The sources emptied before the last pieces were credited. The first zero was at world time 105 s. The Rift UI (local test record) bound to the elevator and the probe invoked the native seal and send transitions.
* Phase history (local test record) recorded exactly five shipments with serials 1–5. The later inventory bills credited 2,100, 3,100, 1,350 and 2,456 items. The fixture invoked `LaunchProjectAssembly`. The native manager then visited phases 6 and 7 and reported completion, with no remaining target, at 285 seconds. The two subsequent commit serials belong to those distinct phases. The probe does not audit the contents of every granted reward.
* The standalone probe's `CampaignFixture` flag exercises the vanilla sequence. No Overtime content was involved. Its single-send field `nativeSendPassed` compares the current phase to a moving target. The next payment changes the target during the same sample. After the ending it remains phase 5 while the game is at phase 7. The false field and extra wait must be read alongside `campaignHistory`, `campaignCompleted` and the native phase manager. Amend the test in a later code pass to latch each fulfilled phase before mutating the target. This discrepancy is confined to the reported assertion on this run.

### Occupancy and the seasonal case

**Open issue.** In the five-shipment run, the native sequence advanced the permanent visual target through 3, 5, 6, 7 and 8 before the earlier movements finished. The last installed pose remained 1. In `OutpostLayoutLibrary.cpp` the authored endpoints at poses 1 and 8 are 22 s and 252 s. The motion started at world time 159.04 s, so the final collision test was due near 389.04 s. The 390 second sample (local test record) and 435 second sample (local test record) show a stationary registration revision of 3, pose 1 installed and pose 8 pending. The obstruction was `BP_GiftBundle_C_2147469248`. This is an observed mismatch. The model state reached 8 with the low bore still blocked and the upper fin ray missing.

The fixture was elevated. It proves a real seasonal actor can prevent the swap in that world. The incidence on ordinarily placed sites is unknown. The protection in `FOutpostShell::Clear` checks mobile occupants and solids including actors blocking pawns. The pending state retains the prior body. Future work should distinguish the actual obstructing component, a pickup resting on a closing or opening support, and a player, vehicle or buildable. Keep the safety checks. Report pending occupancy to the player and test clearing the pickup and reloading. Do not blanket-ignore pickups or displace a player.

## Controlled comparisons

### Loaded Dune terrain and real-time settlement test

The isolated observer (local test record) has DLL SHA-256 `7F4E4CAF8B57176A10C254CF609437F0B6B6421608218FD9CEBFFA1957BF8298`. It runs on a separate clone of the disposable partial save. It sets native phase 5 via the game phase manager solely to exercise the long motion from pose 1 to pose 8. This synthetic phase choice is excluded from shipment results. It leaves authored timing intact. A temporary 80 cm cube using the vehicle collision channel occupies local (550, −952.63, 21000) cm in the final fin. The fixture schedules its removal after settlement and can move only an obstructing seasonal gift clear inside this cloned world. The test does not simulate actual vehicle dynamics.

The DX12 terrain sweep (local test record) called the production fitting function on a temporary actor at 23 loaded ground locations. Each received 0°, 45°, 90°, 180° and 277° checks. Of 115 fits, 94 succeeded and all 94 succeeded again with movement disabled. The remaining 21 were rejected. All six measured front-to-rear changes above 1,800 cm were rejected. At (232072.09, −134188.86, 2315.39) cm the entrance ground separation was 4,884.49 cm at 0°. Measured fit time was 2.02 ms median, 2.74 ms p95, 3.26 ms maximum. These are single calls, excluding the locked recheck. The synthetic batch is excluded from frame summaries. This supports retaining the cliff guard and profiling repeated hologram validation, with normal native clearance tested separately. It does not repeat the exact earlier Grass Fields coordinate.

### What happens when the space clears

The DX12 time series (local test record) and event record (local test record) show the partial save reopening on pose 0 with 1 requested. Pose 1 installed near 9.02 s. This agrees with the saved 14 s elapsed on a 22 s first movement. The motion test then requested 8, observed at 12.4 s. Pose 1 stayed installed through motion. The new target became pending near 242.49 s, consistent with the remaining 230 s of authored duration. The QA obstruction was removed at 248.24 s. Pose 8 appeared by 249.99 s, with a single successful revision after the pending revision. The final probe (local test record) found four bodies, a solid drum, an upper fin hit and clear bore and crown gap. Compare the early (local test record) and settled (local test record) images from the same camera.

The observer samples the replicated settlement fields about ten times per second. The fixture records state changes at four checks per second. These times bound the change and show no revision churn during this movement. They cannot prove exact final-frame synchronization on every machine. A client or late joiner was not connected.

The Vulkan event record (local test record) shows a pending change at 242.51 s, box removal at 248.01 s and installation at 250.01 s. Its final probe (local test record) agrees with DX12 on the four bodies and all four traces. No FICSMAS pickup had to be moved by either controlled run. Release was demonstrated with a vehicle-channel proxy. Recovery from an actual gift bundle is still unverified.

DX12 (local test record) and Vulkan (local test record) registered both vertical native climb volumes with query collision, overlap events and pawn overlap response. The centreline bottoms reached 50.53 cm and 24.56 cm into the ground at the front and rear respectively. These readings cover the trigger volumes. The separate character test above covers traversal. The Vulkan terrain sweep (local test record) matched the DX12 fit and recheck counts at every yaw.

### Performance and shutdown

One sweep per renderer on the same PC, with an RTX 3060, requested 960 × 540 and a 40 FPS cap, measured elapsed time between world ticks and sampled the Unreal game, render and GPU timing counters. The counters can refer to different frames. The comparison omits the first 10 world seconds and 17.5–19 s for the artificial batch of terrain tests. It includes probe work and screenshots. No concurrent game process ran. These are diagnostic measurements, without a matching pre-change package or repeated runs.

| Session | Samples | Frame p50 / p95 / p99 / max in ms | Game / render / GPU p99 in ms | Frames over 50 / 100 ms | Peak sampled process working set |
| --- | ---: | --- | --- | --- | ---: |
| DX12 (local test record) | 10,609 | 24.99 / 25.61 / 26.15 / 85.89 | 5.14 / 5.23 / 10.11 | 6 / 0 | 6,221 MiB |
| Vulkan (local test record) | 10,606 | 25.02 / 25.61 / 26.01 / 107.83 | 4.63 / 7.55 / 12.94 | 6 / 2 | 6,609 MiB |

* The largest game-thread readings after the exclusions were 67.43 and 65.67 ms near the scheduled 260 s screenshot. The two one-second windows spanning the pending change and retry, 242–243 s and 249.5–250.5 s, had maximum frame intervals of 26.48 ms for DX12 and 26.18 ms for Vulkan. This does not isolate the cost of the collision code.
* The 4,767-pivot rig reported a 0.0 ms wait in each of the two motion runs. Combined asynchronous loading and registration measured 976.8 and 151.7 ms on DX12 and 882.3 and 194.1 ms on Vulkan. The earlier DX12 reload recorded 1,134.4 and 224.3 ms. These timings keep registration on the investigation list. They do not establish whether the historical 10.95 s wait is fixed or separate read, decode and polling. DX12 also logged 500 pipeline state creation hitches by world startup. No attribution to a single mod is supported.
* DX12 (local test record) exited normally. Vulkan (local test record) issued six allocation warnings for memory type 5 before world load. Heap 2 reported 214 MiB used and no budget remaining. It produced the settled image (local test record) and all expected samples. After a normal exit request, engine shutdown and object subsystem closure it raised a null access violation and returned status 3. **Vulkan shutdown failed.** The earlier SML-only reproduction prevents assigning this to Outpost. Neither that baseline nor a causal link to the allocation warnings was established anew.

## Remaining release checks

1. Reproduce the Steam hardware query in an environment that can use the unmodified candidate offline without redirecting to the live game. Repeat the windowed DX12 travel crash and Vulkan exit against matched SML-only and dependency-only controls. Keep the earlier baseline separate.
2. Exercise a reachable seasonal pickup and an unreachable one in a normally placed final shell. Verify collection, clearance, streaming, save/reload and late join while blocked. Review the two existing upper gaps and long-distance visibility at closer range with the owner. The two renderer screenshots establish the broad silhouette only.
3. Qualify a real dedicated server and a separate client. No verified matching private server runtime was available for this run. Still open are client prediction, replication and navigation, a real vehicle, a rider on retracting geometry, docking and crane cleanup, mixed foundations, a moving locked hologram, live belt obstruction and the exact Grass Fields comparison. The engine suite covered synthetic supports and all nine pose geometries. The in-game studies directly sampled 0, 1 and 8.
4. Check the remaining player-facing controls including manual interaction at both terminals, simultaneous submissions, final reward contents, locker customization, toilet, respawn, generator operation, calendar, minigame, HUD replacement, intro and shopping list retention. Validate an independently packaged provider and the campaign separately when integration testing with those modules is authorized. This run kept all nonessential modules out.
5. Repeat cold and warm tests against an older build with matched camera, hardware, settings and input. Capture game-thread stacks and per-stage timing with a trace-enabled runtime. Investigate registration costs, initial PSO stalls and the slowest outliers before making performance claims.
