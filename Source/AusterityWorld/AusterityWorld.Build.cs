using UnrealBuildTool;

public class AusterityWorld : ModuleRules
{
	public AusterityWorld(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PublicDependencyModuleNames.AddRange(new[] { "Core", "CoreUObject", "Engine", "AusterityCore", "PhysicsCore", "Niagara", "Landscape" });
		PrivateDependencyModuleNames.AddRange(new[] { "Json", "RenderCore", "Renderer", "RHI" });
	}
}
