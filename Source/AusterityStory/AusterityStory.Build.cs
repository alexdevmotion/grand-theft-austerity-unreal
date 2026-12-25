using UnrealBuildTool;

public class AusterityStory : ModuleRules
{
	public AusterityStory(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		// Every file keeps its own small names to itself.
		bUseUnity = false;
		PublicDependencyModuleNames.AddRange(new[] { "Core", "CoreUObject", "Engine", "AusterityCore", "AusteritySim" });
		PrivateDependencyModuleNames.AddRange(new[] { "EnhancedInput", "InputCore", "Json" });
	}
}
