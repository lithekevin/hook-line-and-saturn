using UnrealBuildTool;

public class HookLineSaturnEditorTarget : TargetRules
{
	public HookLineSaturnEditorTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Editor;
		DefaultBuildSettings = BuildSettingsVersion.Latest;
		IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
		ExtraModuleNames.AddRange(new string[] { "Saturn", "SaturnEditor" });
	}
}
