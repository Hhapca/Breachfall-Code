using UnrealBuildTool;

public class BreachfallEditorTarget : TargetRules
{
	public BreachfallEditorTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Editor;
		DefaultBuildSettings = BuildSettingsVersion.V6;
		IncludeOrderVersion = EngineIncludeOrderVersion.Unreal5_7;
		ExtraModuleNames.Add("Breachfall");
	}
}
