# Standalone installation and optional integration

**Source preview.** Build 588266, SML ^3.12.1, FactoryOutpost 0.11.4-dev. Only SML is a required mod. ProceduralMeshComponent is an engine plugin. Use this revision on both ends. Earlier binaries with this version string still require FactoryParts. No replacement binary has been qualified.

## What changed

The earliest public source commit [ba6ba99](https://github.com/darylbwickham-design/FactoryOutpost/commit/ba6ba9930cdf75ed6ceee886cca39cfc756cb03a) imported the 8.7.13 snapshot with the dependency already present. The corresponding combined import was 0a52f99. The [descriptor](https://github.com/darylbwickham-design/FactoryOutpost/blob/ba6ba9930cdf75ed6ceee886cca39cfc756cb03a/FactoryOutpost.uplugin) required FactoryParts ^0.4.1. [Build.cs](https://github.com/darylbwickham-design/FactoryOutpost/blob/ba6ba9930cdf75ed6ceee886cca39cfc756cb03a/Source/FactoryOutpost/FactoryOutpost.Build.cs) exposed it publicly. [World startup](https://github.com/darylbwickham-design/FactoryOutpost/blob/ba6ba9930cdf75ed6ceee886cca39cfc756cb03a/Source/FactoryOutpost/Private/OutpostGameWorldModule.cpp) required the shared world plan to register even the native layout and used shared settings. This import has no earlier Outpost source revision that identifies the original change from a working standalone plugin.

[79384f8](https://github.com/darylbwickham-design/FactoryOutpost/commit/79384f8) extended this coupling into API 1.1 registration and binding. The architecture used the common plan to coordinate all worlds, even when no other providers were requested. Nothing in the native layout requires a Parts item catalogue. The previous isolated tests included Parts and cannot prove independent operation.

## Standalone or ordinary provider

1. Follow the [source setup](../README.md). Remove other mods from a disposable development project and check the module list before compiling. Keep the regular game and existing saves separate.
2. For the baseline install just SML and Outpost. Use a fresh vanilla world without a required profile, campaign flag or consumer. Expect `Factory Outpost using standalone resolver` in the log. Check `/outpost mode` and `/outpost`. The settings alias opens Outpost's own screen. Confirm the active profile is `FactoryOutpost.Profile.Vanilla`.
3. For a separate ordinary extension create a consumer depending on Outpost and SML. Copy [FoundryLabExample.h](FoundryLabExample.h) into the consumer module. See the [FoundryLab walkthrough](https://github.com/darylbwickham-design/FactoryOutpost/wiki/FoundryLab-1-1) for registration options and expected results. Use the [registration instructions](PROVIDERS.md). A normal API 1.1 request leaves Campaign empty. For a named typed profile, supply the matching primary through the bridge. A legacy manifest can instead advertise its own selection, but cannot run alongside an active typed profile. Only `FactoryOutpost.Sites` version 1 is supplied locally. Other required capabilities fail closed.
4. Standalone selection reads `[FactoryOutpost.Startup] Campaign` in Game.ini. `-FactoryCampaign=<name>` overrides that preference, and `-FactoryOutpostVanilla` takes priority. The old shared preference is used only with the bridge. `RequiredProfile` remains under FactoryOutpost.Startup. Explicit mismatches stop activation.

The single Outpost registry resolves profiles and validates the saved stamp and fingerprint. Clients compare replicated identities before binding. Outpost does not provide a separate network pre-login service. The existing world actor owns state, sites and order completions. The same Rift rig serves all nine poses. Standalone native phases 0–5 use poses 1, 3, 5, 6, 7, 8. A combined provider can sequence the eight movements independently.

## Shared-plan adapter for a combined consumer

Only the plugin coordinating a shared FactoryParts world needs this route. Merely installing Parts does not select it. Preserve existing Outpost-only providers. Do not install an adapter per content pack.

1. Use the matching development FactoryParts API with FactoryWorldPlan.h, FactorySettings.h and FactoryCapabilities.h. The coordinating plugin declares both FactoryOutpost and FactoryParts in its descriptor and module dependencies. Keep the runtime Outpost plugin unchanged. Copy [OutpostPartsMount.h](PartsBridge/OutpostPartsMount.h) and [OutpostPartsAdapter.h](PartsBridge/OutpostPartsAdapter.h) into that consumer's Private directory. Regenerate project files so UHT processes the mount class. Include the adapter header in the consumer's module implementation.
2. Keep one adapter alive in the existing IModuleInterface. Add the following members and merge the calls into its startup and shutdown functions. Install before game instance construction on each role. A registration failure must stop that consumer's startup before it attempts any grants. Never put the installation in a world construction callback.

```cpp
#include "OutpostPartsAdapter.h"

// Inside the consumer's existing IModuleInterface class
FOutpostPartsAdapter OutpostBridge;
void StartupModule() override
{
    if (!UOutpostPlan::Install(OutpostBridge))
    {
        UE_LOG(LogTemp, Fatal, TEXT("A single Outpost bridge must install before world creation."));
    }
}
void ShutdownModule() override
{
    UOutpostPlan::Remove(OutpostBridge);
}
```

3. In CONSTRUCTION register the existing primary and its handlers in Parts. Require FactoryOutpost.Sites and each mandatory profile binding. Leave the existing RegisterProfile call on the consumer's game world module. Set Campaign to the primary's selection. Reference an existing shared track by name with Guide empty. Do not also use ClaimBuildingRecipes. INITIALIZATION uses the same idempotent Freeze and Apply on the shared coordinator. Its Prepare, Apply, Undo, stamp and preflight stay authoritative. Outpost reads a snapshot of the frozen plan and never starts its local resolver on this route.
4. Expect `Factory Outpost using external plan bridge`. Shared settings and events use the consumer's Parts services. The mount subclass still implements IFactoryMountHost for existing Execute_ calls. Keep the primary's payment and reward owner. Never turn an observed commit into a second debit.
5. No change to Parts itself is required by these headers. Keep its schema 2 signature, contract version 1, capability ranges, ordered reachable rows, handler lifecycle, settings callbacks and mount interface compatible. If those change, adapt the consumer and test a migration before opening a bound world. The consumer must incorporate the adapter before using this Outpost revision in a combined build.

## Compatibility

Profile IDs, controls, revisions, settings JSON, registry operations, order IDs, motion IDs and saved field names are retained. The reflected C++ boundary changed. Recompile consumers and reconnect Blueprint struct pins. Use FOutpostDefinition, FOutpostRoute, FOutpostOrderItem, EOutpostShipmentAction and FOutpostCapabilityRequirement in Outpost guide and requirement fields. Keep Parts types on the shared side of the adapter. The adapter has `FOutpostPartsAdapter::Row<FOutpostDefinition>(SharedRow)` for explicit conversion. Re-author or convert older typed Data Assets with the old source available and compare all fields before cooking. Automatic migration of old cooked provider assets is unverified.

Standalone mount callers use UOutpostMountHost's GetOutpostSiteId, QueryOutpostSeats, TryHoldOutpostSeat, CommitOutpostSeat, CancelOutpostHold and ReleaseOutpostSeat with FOutpostSeat and FOutpostMountRequest. The bridge delegates to the same reservations. FOutpostActorBinding and FOutpostPlanStamp have local readers for the previous tagged structs, with no global redirects. Old schema 2 layout hashing is retained. A different active provider set, identity, plan or fingerprint still requires a matching installation or explicit migration. Do not remove campaign mods from a campaign save. Test only on copies.

## Qualification still required

From this directory run `py -3 -B Developer/verify-standalone.py`, `pwsh -File Developer/verify-provider.ps1` and `node Developer/verify_outpost.cjs`. In an MSVC developer shell run `cl /std:c++20 /Zs Developer\OutpostProviderRules.test.cpp`. These check dependencies, asset references, bridge fields, settings, rig geometry and the selection and debit helpers. The inventory tests use a small substitute for the engine inventory. See [provider probes](PROVIDERS.md#reading-development-probes) and [package checks](PROVIDERS.md#check-the-consumer-package).

The earlier [c29d12d source](https://github.com/darylbwickham-design/FactoryOutpost/tree/c29d12d6f6a69a5a5c80ffd116c86f089e0a7180) reached the world with only SML and Outpost on Windows CL 588266. Uninstrumented offline sessions timed out before the gameplay assertions. A diagnostic desktop-settings response allowed the native shipment and FoundryLab tests to progress. Those runs predate these fixes. They establish neither an ordinary player crash nor a clean game pass for this revision.

- Clean build with only SML and Outpost in Mods. Check client and server module imports, packaged descriptor, cook dependencies and startup logs for any other required mod. Run FactoryOutpost.Standalone.Binding and the existing profile and collision automation. Verify the schema 2 native stamp against a previous unmodified save copy.
- With SML and Outpost only, verify both entrances, terrain and cliff rejection, HUB construction and all six upgrades, services, native milestone ship, six Rift ports and manual partial payments, five shipments and launch. Check the settled proxy, gift clearance, unload, reload, occupied pads, dismantle, refunds and late join. Verify no second rig or payment. No Parts-loaded result counts as standalone evidence.
- Separately test FoundryLab with no Parts. Check the one-port edit, extension permissions, missing capability, conflicts and fingerprint mismatch. Verify the sample order, retry and reload. Use a separate reward-bearing order for the one-grant test. For a HUB order with movement, verify no charge with a missing, unloaded or obstructed separate Rift, then clear it and pay exactly once. Repeat with a combined site. Test interruption during debit, full inventory refund overflow and re-entry from an inventory callback.
- Compare `Outpost_WorldRefresh`, `Outpost_CarrierDiscovery`, `Outpost_CombinedDiscovery`, `Outpost_CarrierRefresh` and `Outpost_HatcherRefresh` in Unreal Insights for matching saves and settings. Check normal placement and streamed carriers are discovered on the next half-second refresh, with a ten-second fallback sweep. Verify hatcher state after dismantling the last deck and confirm that linked delivery and collision settlement still run on schedule.
- Separately test the adapted shared consumer with matching Parts. Check all nine payments, eight movements, seats, shared settings, committed events, mismatch refusal, rollback, save and peer identities. Compare prior save copies with partial payments and queued motion. Check an unrelated installed mod leaves native behavior unchanged.
