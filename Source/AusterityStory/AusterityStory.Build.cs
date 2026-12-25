using UnrealBuildTool;

public class AusterityStory : ModuleRules
{
	public AusterityStory(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PublicDependencyModuleNames.AddRange(new[] { "Core", "CoreUObject", "Engine", "AusterityCore", "AusteritySim" });
		PrivateDependencyModuleNames.AddRange(new[] { "EnhancedInput", "Json" });
	}
}
