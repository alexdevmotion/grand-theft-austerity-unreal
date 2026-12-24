using UnrealBuildTool;

public class AusterityEditor : ModuleRules
{
	public AusterityEditor(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PublicDependencyModuleNames.AddRange(new[] { "Core", "CoreUObject", "Engine", "UnrealEd", "AusterityCore" });
		PrivateDependencyModuleNames.AddRange(new[] { "AssetTools", "AssetRegistry", "Json", "MeshDescription", "StaticMeshDescription" });
	}
}
