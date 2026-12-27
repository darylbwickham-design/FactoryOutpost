using UnrealBuildTool;
public class FactoryOutpost : ModuleRules
{
    public FactoryOutpost(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        PublicDependencyModuleNames.AddRange(new[] { "Core", "CoreUObject", "Engine", "FactoryGame", "SML", "FactoryParts" });
        PrivateDependencyModuleNames.AddRange(new[] { "PhysicsCore", "AssetRegistry", "Json", "JsonUtilities", "Projects", "ProceduralMeshComponent", "UMG", "Slate", "SlateCore", "InputCore" });
    }
}
