using UnrealBuildTool;

public class Austerity : ModuleRules
{
	public Austerity(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PublicDependencyModuleNames.AddRange(new[] { "Core", "CoreUObject", "Engine", "AusterityCore", "AusteritySim", "AusterityVehicles", "AusterityWorld", "AusterityPeople", "AusterityStreets", "AusterityStory", "AusterityAway", "AusterityAudio", "AusterityUI", "EnhancedInput", "InputCore" });
		PrivateDependencyModuleNames.AddRange(new[] { "ApplicationCore", "Json", "RenderCore", "Renderer", "RHI", "Slate", "SlateCore" });
	}
}
