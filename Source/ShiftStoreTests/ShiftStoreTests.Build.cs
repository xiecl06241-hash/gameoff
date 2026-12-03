using System.IO;
using UnrealBuildTool;

public class ShiftStoreTests : ModuleRules
{
    public ShiftStoreTests(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

        PublicDependencyModuleNames.AddRange(new string[]
        {
            "Core",
            "CoreUObject",
            "Engine",
            "InputCore",
            "ShiftStore",
            "UMG",
            "Slate",
            "SlateCore"
        });

        PrivateDependencyModuleNames.AddRange(new string[]
        {
            "Json",
            "Projects"
        });

        // Runtime headers live directly in Source/ShiftStore (no Public/Private split).
        PrivateIncludePaths.Add(
            Path.Combine(ModuleDirectory, "..", "ShiftStore"));
    }
}
