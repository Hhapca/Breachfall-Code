using UnrealBuildTool;

public class Breachfall : ModuleRules
{
	public Breachfall(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		// light private PCH instead of the multi-GB shared editor PCH (see BreachfallPCH.h)
		PrivatePCHHeaderFile = "BreachfallPCH.h";

		// headers are included as "Folder/File.h" from the module root
		PublicIncludePaths.Add(ModuleDirectory);

		PublicDependencyModuleNames.AddRange(new string[] {
			"Core",
			"CoreUObject",
			"Engine",
			"InputCore",
			"EnhancedInput"
		});

		PrivateDependencyModuleNames.AddRange(new string[] {
			"AnimationCore", "RenderCore",
			"Json",
			"PhysicsCore",
			"MediaAssets", // the film behind the menu
			"DeveloperSettings",
			"Slate",
			"SlateCore",
			// breakable walls: 2D booleans, triangulation and a mesh rebuilt at run time
			"GeometryCore",
			"GeometryFramework",
			"GeometryAlgorithms"
		});
	}
}
