# Factory Outpost provider API 1.1

See [standalone setup and consumer bridge migration](STANDALONE.md). Only SML is required for Outpost. Shared plan instructions apply to consumers that install the bridge.

Use [OutpostProviderRegistry.h](../Source/FactoryOutpost/Public/OutpostProviderRegistry.h), [OutpostProfile.h](../Source/FactoryOutpost/Public/OutpostProfile.h) and [OutpostProvider.h](../Source/FactoryOutpost/Public/OutpostProvider.h). The [public guide](https://github.com/darylbwickham-design/FactoryOutpost/wiki) covers hardware, payment, movement and existing consumers. This development contract still needs a cooked consumer, host and client test.

## Registration

1. Declare the FactoryOutpost dependency in your plugin and module. Create a `UOutpostProfileAsset` under your own plugin mount. Set `Plugin` to the mod reference, for example `FoundryLab`. Use stable names such as `FoundryLab.Provider` and `FoundryLab.Profile.Workshop` for `ProviderId` and `ProfileId`. Use schema 1, API major 1, minimum minor 1 and positive `ContentRevision`. MinApiMinor must be 0 or 1. Keep stable IDs within 128 characters. Use letters, digits, dots, underscores and hyphens with no empty segments.
2. Either tick `RequestActivation` and cook the asset and its references, or pass it to the registry on all roles during SML world module `CONSTRUCTION`. Asset Registry discovery visits mounted assets in package order. The activation flag defaults off. Explicit registration can use a transient asset. The supplied module must own the declared plugin. Repeating the same object is safe. Distinct active objects with the same profile ID fail.
3. Leave `Campaign` empty for a normal world. For a typed campaign profile, use the exact selection supplied by a primary in the shared plan. A profile cannot choose a campaign. Never pair an active legacy Outpost manifest with typed registration. Prepare rejects that combination. Out-of-scope registration succeeds without activation. An unrelated mod and an unrequested asset leave default gameplay intact.
4. Use `RegisterProfile` for Replace and `RegisterExtension` for Extend. Both are Blueprint callable on the world subsystem. Check the returned status and error. `Validate` checks manifest shape. Dependencies, grants, references, delivery routes and world state are checked later. Subscribe to `OnProfileReady` before initialization or check `IsProfileReady` first. Read `GetEffectiveProfile`, `GetOrders`, `GetGuide` and `GetDiagnostics`. Treat ready as a notification. Keep payments and unlocks in a single authoritative commit path.

```cpp
// From the owning UGameWorldModule during CONSTRUCTION
FString Error;
auto* Registry = GetWorld()->GetSubsystem<UOutpostProviderRegistry>();
if (!Registry || !Registry->RegisterProfile(this, MyCookedAsset, Error))
{
    UE_LOG(LogTemp, Error, TEXT("Outpost registration failed %s"), *Error);
}
```

Blueprint authors use Get World Subsystem, Register Profile or Register Extension and the same event and queries. Data-only mods can fill the fields on the assets and use discovery. Include every soft reference in the cook. If activation is mandatory even when the supplying plugin is absent, set `RequiredProfile` in Game.ini on all roles to the exact replacement ID. This pin cannot select or require an extension. For a mandatory extension in a bridged installation, require its binding definition from your FactoryParts pack.

```ini
[FactoryOutpost.Startup]
RequiredProfile=FoundryLab.Profile.Workshop
```

This setting requires an already requested replacement. It cannot select an asset, enable a campaign, break a tie or pin an extension. Omit it for a default installation.

## Replacements and extensions

* The normal base is `FactoryOutpost.Profile.Vanilla`, revision 1. Its HUB and Space Elevator presentation uses Outpost carriers, native HUB upgrades and milestone ship, six belt inputs, manual delivery, five Project Assembly shipments, final launch and 12 workshop pads. Linked storage and shared dock markers are opt-in. With no requests Outpost uses the original schema 2 native layout signature.
* At most one in-scope Replace profile may take the base. Supply `Building` and/or `Progression` as separate `UOutpostProfile` assets with distinct owner-qualified IDs and positive definition versions. Hardware rules govern features, inputs, pads, occupancy constraints, range and build costs. Progression governs milestone tiers, phase bills and orders. An omitted standalone domain stays separately configurable unless a field edit or added order supplies it. A claimed domain is locked to the resolved snapshot. The host controls unclaimed settings.
* Choose `Native`, `Provider` or `Disabled` separately for `HubControl` and `RiftControl`. Native elevator control needs a delivery route. Non-native elevator control needs hardware with conveyor inputs switched off and cannot write native phase bills. Custom orders require manual delivery and an available terminal. A combined site supplies its own recipe, physical installation and controls for both terminals. Its consumer owns construction and phase costs. Keep its payment ledger in one place.
* An Extend profile declares `BaseProfileId` and exact `BaseRevision`. Pin `FactoryOutpost.Profile.Vanilla` and 1 for a standalone extension. To extend a custom base, the owner must list the extension profile ID in `AllowedExtensions`. The extension can add its own orders via `Progression`. To edit existing fields, each edit must also match a base `Grants` entry by extension profile ID, field and target. Use separate grants when permissions differ. Extensions cannot take over terminal controls, add a guide, replace hardware assets, supply native bill tables or delegate authority.
* Supply capability ranges in `Requirements`. A domain's `RequiredProviders` can reference an active provider ID or a selected pack ID. The primary can publish `Guide` rows under `<ProfileId>.` on a `<Plugin>.` track, or name its own existing `Track` and leave `Guide` empty. Guide rows contain data only. Grant recipe rewards only from the order owner's installed recipe classes. Keep campaign narrative, tier choices, custom recipes and entitlement registration in the consumer.

## Field changes

Use typed `Settings` or opt into `ReadSettingsPatch` and stage a UTF-8 file at `Content/Outpost/Profiles/<ProfileId>.json` as UFS content in the declaring plugin. See the [schema](outpost-settings.schema.json) and [sample file](FoundryLab.Profile.Service.json). A requested file is mandatory. Limits are 64 KiB, 1–256 JSON rows and 256 typed plus JSON edits per request. Match schema, profile and revision. Use only `replace` and integer values. Supply an item descriptor class path only for amount changes. All other targets use their exact IDs.

| Field | Target | Value |
|---|---|---|
| Feature | An `EOutpostFeature` name such as `Storage` | 0 or 1 |
| Input | `factoryoutpost.input.01` through `.06` | 0 or 1 |
| Pad | `factoryoutpost.pad.01` through `.12` | 0 or 1 |
| LinkedStorageRange | `FactoryOutpost.LinkedStorage` | 1–1,000,000 cm |
| ConstructionAmount | `FactoryOutpost.Hub` or `FactoryOutpost.Rift` | Positive count for an existing item |
| Tier | Installed milestone class path | 0–9 |
| NativeAmount | Native Project Assembly phase object path | Positive count for an existing item |
| OrderAmount | Resolved order ID | Positive count for an existing item |
| Movement | Order ID with exactly one movement | 1–8 |

The registry copies each source domain and collects additions in profile ID order. It then applies settings and authorized `UOutpostBalance` assets. A missing stock cost override is seeded from the existing recipe or phase before changing one line. Other lines stay intact. A second write to a field, target and item in the same domain fails, including typed versus JSON collisions. The patch format cannot change rig, mesh, collision, animation timing or arbitrary Unreal properties.

## Activation and saves

Standalone Outpost resolves its own layout and requests. Only FactoryOutpost.Sites version 1 is available locally. In a bridged world FactoryParts supplies the only world plan. Registration closes at freeze. Each active 1.1 request contributes pack `<ProfileId>` with definition `<ProfileId>.OutpostBinding` requiring `FactoryOutpost.Profiles.Resolve`. A bridged consumer can put the binding ID in its own definition's `Requires`. The resolver pack is conditional. It requires `FactoryOutpost.Sites` and uses the existing Rift layout. During Prepare, Outpost rejects active errors, competing replacements, missing requirements, wrong revisions, conflicting writes and invalid final data. Apply stages the choice. Undo releases it. An explicit invalid request blocks activation.

On authority, the world state checks the saved plan, profile metadata, fingerprint, occupied pads and installed content before publishing readiness. The replicated profile ID, provider, revision, ordered extensions and fingerprint must match the local plan and effective content on a joining peer. The fingerprint detects changes to resolved data. It is not an authentication mechanism. Keep versions, settings and cooked assets identical across roles. Use a fresh world for a new binding. Unmarked existing saves cannot silently acquire a 1.1 resolver. Keep stable IDs and payment semantics, bump content revisions when changing published data and plan a ledger-preserving migration before changing a bound world. Restart to change provider selection.

The original `UOutpostProviderLibrary::RegisterOutpost` and `UOutpostCampaignSite::ClaimBuildingRecipes` entry points remain available for compatibility. Supply one registration path per selected world. See the [consumer transition](https://github.com/darylbwickham-design/FactoryOutpost/wiki/Campaign).

## Independent smoke test

Use the [corrected FoundryLab example](https://github.com/darylbwickham-design/FactoryOutpost/wiki/FoundryLab-1-1). The historical file `Developer/FoundryLabExample.h` still names the Parts enum twice. In a consumer copy, change both `EFactoryShipmentAction::Order` references to `EOutpostShipmentAction::Order`. This is necessary even when calling only RegisterService because the compiler parses the whole header.

Follow the [C++ walkthrough](https://github.com/darylbwickham-design/FactoryOutpost/wiki/Cpp) in an independent FoundryLab world module. Run each row in a fresh normal world. For service tests stage [FoundryLab.Profile.Service.json](FoundryLab.Profile.Service.json) as described above.

| Calls during construction | Expected result |
|---|---|
| None, or a discovered asset with activation off | Native controls, six inlets and no example order |
| `FoundryLab::RegisterPrimary(this, Error)` | Native controls, ten-plate `FoundryLab.Plates` order with motion 2 |
| `FoundryLab::RegisterService(this, false, Error)` | Vanilla base, inlet 06 off, linked range 4200 cm, linked storage still off |
| Primary plus `RegisterService(this, true, Error)` in either order | Same effective identity both ways, order retained and both permitted edits applied |
| Two bases, wrong revision, unknown target, missing JSON, unapproved grant or conflicting write | Outpost activation fails. Do not grant anything if the registry never becomes ready. |

Read `GetOrders()` to inspect the definition without paying. For the payment test, add a confirmation UI as in the [terminal example](https://github.com/darylbwickham-design/FactoryOutpost/wiki/Cpp). `RequestOrder` can spend items. Confirm once, reload, then retry the same ID and check for exactly one debit and one completion. Compare effective identity and hardware on the authority and client. Change the patch on only one peer and verify rejection. Test a different named scope separately, with the same activation rules. See the [verification record](https://github.com/darylbwickham-design/FactoryOutpost/wiki/Diagnostics) for evidence and remaining game checks.
