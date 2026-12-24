using UnrealBuildTool;

public class AusterityCore : ModuleRules
{
	public AusterityCore(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PublicDependencyModuleNames.AddRange(new[] { "Core", "CoreUObject", "Engine", "DeveloperSettings", "EnhancedInput", "InputCore", "Json", "JsonUtilities", "GameplayTags" });
	}
}
