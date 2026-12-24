using UnrealBuildTool;

public class AusterityVehicles : ModuleRules
{
	public AusterityVehicles(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PublicDependencyModuleNames.AddRange(new[] { "Core", "CoreUObject", "Engine", "AusterityCore", "AusteritySim", "EnhancedInput", "InputCore", "PhysicsCore", "Chaos", "ChaosVehicles", "ChaosVehiclesCore" });
		PrivateDependencyModuleNames.AddRange(new[] { "Json", "ProceduralMeshComponent", "RenderCore" });
	}
}
