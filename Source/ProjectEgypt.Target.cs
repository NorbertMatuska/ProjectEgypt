using UnrealBuildTool;

public class ProjectEgyptTarget : TargetRules
{
	public ProjectEgyptTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Game;
		DefaultBuildSettings = BuildSettingsVersion.V5;
		IncludeOrderVersion = EngineIncludeOrderVersion.Unreal5_5;
		ExtraModuleNames.Add("ProjectEgypt");
	}
}
