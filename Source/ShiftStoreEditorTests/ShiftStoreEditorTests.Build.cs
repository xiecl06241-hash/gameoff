using UnrealBuildTool;

public class ShiftStoreEditorTests : ModuleRules
{
    public ShiftStoreEditorTests(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

        PrivateDependencyModuleNames.AddRange(new string[]
        {
            "Core",
            "CoreUObject",
            "Engine",
            "UnrealEd",
            "ShiftStore",
            "UMG",
            "Slate",
            "SlateCore",
            "FunctionalTesting",
            "AutomationTest"
        });
    }
}
