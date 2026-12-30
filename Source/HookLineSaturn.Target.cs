using UnrealBuildTool;

public class HookLineSaturnTarget : TargetRules
{
	public HookLineSaturnTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Game;
		DefaultBuildSettings = BuildSettingsVersion.Latest;
		IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
		ExtraModuleNames.Add("Saturn");
		// The engine would add about 300 plugins that this game never uses. What it needs is listed here and in the .uproject.
		bAllowEnginePluginsEnabledByDefault = false;
		EnablePlugins.AddRange(new string[] { "XInputDevice", "WindowsDeviceProfileSelector", "ACLPlugin" });
	}
}
