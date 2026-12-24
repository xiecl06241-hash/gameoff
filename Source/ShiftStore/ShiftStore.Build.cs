using UnrealBuildTool;

public class ShiftStore : ModuleRules
{
	public ShiftStore(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PrivateDependencyModuleNames.Add("Json");
		PrivateDependencyModuleNames.Add("UnLua");

		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core", "CoreUObject", "Engine", "InputCore", "EnhancedInput",
			"AIModule", "NavigationSystem",
			"UMG" , "Slate" ,"SlateCore"
		});
	}
}
