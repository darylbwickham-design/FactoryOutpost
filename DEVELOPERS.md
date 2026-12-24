# Factory Outpost integration

## Runtime dependencies

SML `^3.12.1`, FactoryParts `^0.4.1`. See [the dependency manifest](dependencies.json). Engine plugins in the descriptor are supplied by the game environment.

Use [MakeVanillaProfile](Public/OutpostProfileLibrary.h) with a valid Outer to construct a UOutpostProfile. Inspect [OutpostProfile.h](Public/OutpostProfile.h) for pad IDs, inputs and service options. Start from the vanilla profile and override only the services your mod owns. Preserve stable IDs across saves. Creating the profile alone does not activate it.

Use [world state](Public/OutpostWorldState.h) to inspect sites and profile selection. Apply changes on authority and check reported errors. Keep your campaign in your own plugin. Avoid a second replacement of the HUB or elevator descriptors. Test construction, partial delivery, reload and both dismantle orders before shipping.

[Browse the public C++ reference headers](Public). These are interface snapshots. The Steam ZIP is a runtime build. For native compilation use matching editor modules and generated headers in your Satisfactory development project. Do not put the reference headers into the game Mods folder.

## Consumer plugin

Add this entry to your .uplugin Plugins array. For C++ add `FactoryOutpost` to PrivateDependencyModuleNames in Build.cs, or use PublicDependencyModuleNames when exposing its types from your public headers. Declare FactoryParts directly too if you call its API.

```json
{
  "Name": "FactoryOutpost",
  "Enabled": true,
  "SemVersion": "^0.11.4"
}
```
