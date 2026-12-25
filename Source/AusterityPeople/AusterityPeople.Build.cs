using UnrealBuildTool;

public class AusterityPeople : ModuleRules
{
	public AusterityPeople(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PublicDependencyModuleNames.AddRange(new[] { "Core", "CoreUObject", "Engine", "AusterityCore", "AusteritySim", "EnhancedInput", "InputCore", "AIModule", "NavigationSystem", "AnimGraphRuntime", "Niagara" });
		PrivateDependencyModuleNames.AddRange(new[] { "Json", "PhysicsCore", "RenderCore", "RHI" });
	}
}
