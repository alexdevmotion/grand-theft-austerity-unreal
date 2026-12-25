using UnrealBuildTool;

public class AusterityUI : ModuleRules
{
	public AusterityUI(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		// The game and the editor bundle these files differently, so names that are private to one file could clash in only one of the two.
		bUseUnity = false;
		PublicDependencyModuleNames.AddRange(new[] { "Core", "CoreUObject", "Engine", "AusterityCore", "EnhancedInput", "InputCore", "UMG", "Slate", "SlateCore", "CommonUI", "CommonInput" });
		PrivateDependencyModuleNames.AddRange(new[] { "EngineSettings", "Json", "ImageWrapper", "RenderCore", "RHI" });
	}
}
