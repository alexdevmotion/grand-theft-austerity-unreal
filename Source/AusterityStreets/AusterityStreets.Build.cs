using UnrealBuildTool;

public class AusterityStreets : ModuleRules
{
	public AusterityStreets(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PublicDependencyModuleNames.AddRange(new[] { "Core", "CoreUObject", "Engine", "AusterityCore", "AusteritySim", "PhysicsCore", "AIModule", "NavigationSystem" });
		PrivateDependencyModuleNames.AddRange(new[] { "Json" });
	}
}
