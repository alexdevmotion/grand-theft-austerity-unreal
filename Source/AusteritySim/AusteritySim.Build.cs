using System;
using System.Diagnostics;
using System.IO;
using UnrealBuildTool;

public class AusteritySim : ModuleRules
{
	public AusteritySim(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PublicDependencyModuleNames.AddRange(new[] { "Core", "CoreUObject", "Engine", "AusterityCore" });

		// The gameplay rules are a static library written in Blood. Every module that depends on
		// this one links it and may call the aus_* functions in austerity_sim.h directly.
		string Root = Path.GetFullPath(Path.Combine(ModuleDirectory, "../.."));
		string Third = Path.Combine(Root, "Source/ThirdParty/AusteritySim");
		string Library = Path.Combine(Third, "lib/libausterity_sim.a");
		PublicSystemIncludePaths.Add(Path.Combine(Third, "include"));
		PublicAdditionalLibraries.Add(Library);

		// Editing a rule makes UnrealBuildTool read this file again, and that rebuilds the library.
		foreach (string Source in Directory.GetFiles(Path.Combine(Root, "Sim"), "*.blood"))
		{
			ExternalDependencies.Add(Source);
		}
		ExternalDependencies.Add(Path.Combine(Root, "Tools/build-sim.sh"));
		ExternalDependencies.Add(Path.Combine(Third, "include/austerity_sim.h"));

		using Process Build = Process.Start(new ProcessStartInfo("/bin/sh", "Tools/build-sim.sh")
		{
			WorkingDirectory = Root,
			UseShellExecute = false
		});
		Build.WaitForExit();
		if (Build.ExitCode != 0 || !File.Exists(Library))
		{
			throw new BuildException("Tools/build-sim.sh could not build the gameplay rules");
		}
	}
}
