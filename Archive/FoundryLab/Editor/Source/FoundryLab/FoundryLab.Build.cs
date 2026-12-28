using UnrealBuildTool;
public class FoundryLab : ModuleRules
{
 public FoundryLab(ReadOnlyTargetRules Target) : base(Target)
 {
  PCHUsage=PCHUsageMode.UseExplicitOrSharedPCHs;
  PrivateDependencyModuleNames.AddRange(new[]{"Core","CoreUObject","Engine","FactoryGame","SML","FactoryOutpost","Projects"});
  RuntimeDependencies.Add("$(PluginDir)/Content/Outpost/Profiles/FoundryLab.Profile.Service.json", StagedFileType.UFS);
 }
}