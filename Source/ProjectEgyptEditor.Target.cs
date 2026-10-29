using UnrealBuildTool;

public class ProjectEgyptEditorTarget : TargetRules
{
	public ProjectEgyptEditorTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Editor;
		DefaultBuildSettings = BuildSettingsVersion.V5;
		IncludeOrderVersion = EngineIncludeOrderVersion.Unreal5_5;
		ExtraModuleNames.Add("ProjectEgypt");
	}
}
