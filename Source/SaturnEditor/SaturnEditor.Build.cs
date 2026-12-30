using UnrealBuildTool;

public class SaturnEditor : ModuleRules
{
	public SaturnEditor(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PublicIncludePaths.Add(ModuleDirectory);

		PrivateDependencyModuleNames.AddRange(new string[]
		{
			"Core", "CoreUObject", "Engine", "UnrealEd", "AssetTools", "AssetRegistry", "AudioEditor",
			"MeshDescription", "StaticMeshDescription", "MaterialEditor", "RenderCore", "RHI", "Saturn"
		});
	}
}
