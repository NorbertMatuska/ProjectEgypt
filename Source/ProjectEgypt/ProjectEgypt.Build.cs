using UnrealBuildTool;

public class ProjectEgypt : ModuleRules
{
	public ProjectEgypt(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core",
			"CoreUObject",
			"Engine",
			"InputCore",
			"AIModule",
			"GameplayTasks",
			"NavigationSystem",
			"EnhancedInput",
			"UMG",
			"Niagara",
			"AnimGraphRuntime",
		});

		PublicIncludePaths.Add(ModuleDirectory);
	}
}
