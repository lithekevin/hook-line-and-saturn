using UnrealBuildTool;

public class Saturn : ModuleRules
{
	public Saturn(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		bUseUnity = false;                       // every file by itself: joined files share names, and which ones are joined depends on git
		PublicIncludePaths.Add(ModuleDirectory);

		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core", "CoreUObject", "Engine", "InputCore", "EnhancedInput", "NetCore",
			"Slate", "SlateCore", "ApplicationCore", "RHI", "RenderCore",
			"ProceduralMeshComponent", "Json", "JsonUtilities", "AudioMixer", "EngineSettings",
			"OnlineSubsystem", "OnlineSubsystemUtils", "Sockets", "Networking"
		});

		if (Target.Platform == UnrealTargetPlatform.Win64)
		{
			// router port mapping through the Windows UPnP service
			PublicSystemLibraries.AddRange(new string[] { "ole32.lib", "oleaut32.lib", "iphlpapi.lib" });
			DynamicallyLoadedModuleNames.Add("OnlineSubsystemSteam");
		}
	}
}
