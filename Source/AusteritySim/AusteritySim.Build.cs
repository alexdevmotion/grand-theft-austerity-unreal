using UnrealBuildTool;

public class AusteritySim : ModuleRules
{
	public AusteritySim(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PublicDependencyModuleNames.AddRange(new[] { "Core", "CoreUObject", "Engine", "AusterityCore" });
	}
}
