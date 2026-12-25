using UnrealBuildTool;

public class AusterityStreets : ModuleRules
{
	public AusterityStreets(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		// The rule files keep short names in anonymous namespaces, which collide when files are joined.
		bUseUnity = false;
		PublicDependencyModuleNames.AddRange(new[] { "Core", "CoreUObject", "Engine", "AusterityCore", "AusteritySim", "PhysicsCore", "AIModule", "NavigationSystem" });
		PrivateDependencyModuleNames.AddRange(new[] { "Json" });
	}
}
