using UnrealBuildTool;

public class AusterityUI : ModuleRules
{
	public AusterityUI(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PublicDependencyModuleNames.AddRange(new[] { "Core", "CoreUObject", "Engine", "AusterityCore", "EnhancedInput", "InputCore", "UMG", "Slate", "SlateCore", "CommonUI", "CommonInput" });
		PrivateDependencyModuleNames.AddRange(new[] { "Json", "ImageWrapper", "RenderCore" });
	}
}
