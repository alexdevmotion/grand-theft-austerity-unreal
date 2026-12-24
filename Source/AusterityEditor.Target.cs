using UnrealBuildTool;

public class AusterityEditorTarget : TargetRules
{
	public AusterityEditorTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Editor;
		DefaultBuildSettings = BuildSettingsVersion.Latest;
		IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
		ExtraModuleNames.Add("Austerity");
		ExtraModuleNames.Add("AusterityEditor");
	}
}
