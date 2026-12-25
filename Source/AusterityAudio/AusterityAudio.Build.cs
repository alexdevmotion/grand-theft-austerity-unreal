using UnrealBuildTool;

public class AusterityAudio : ModuleRules
{
	public AusterityAudio(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PublicDependencyModuleNames.AddRange(new[] { "Core", "CoreUObject", "Engine", "AusterityCore", "AudioMixer", "AudioExtensions", "SignalProcessing" });
		PrivateDependencyModuleNames.AddRange(new[] { "Json", "EnhancedInput", "PhysicsCore", "DeveloperSettings" });
	}
}
