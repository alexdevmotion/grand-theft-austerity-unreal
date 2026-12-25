using UnrealBuildTool;

public class AusterityAway : ModuleRules
{
	public AusterityAway(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PublicDependencyModuleNames.AddRange(new[] { "Core", "CoreUObject", "Engine", "AusterityCore", "AusteritySim" });
		PrivateDependencyModuleNames.AddRange(new[] { "EnhancedInput", "InputCore", "Json", "PhysicsCore", "Slate", "SlateCore" });
	}
}
