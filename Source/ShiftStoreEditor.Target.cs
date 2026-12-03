using UnrealBuildTool;

public class ShiftStoreEditorTarget : TargetRules
{
    public ShiftStoreEditorTarget(TargetInfo Target) : base(Target)
    {
        Type = TargetType.Editor;
        DefaultBuildSettings = BuildSettingsVersion.Latest;
        IncludeOrderVersion = EngineIncludeOrderVersion.Latest;

        ExtraModuleNames.Add("ShiftStore");
        ExtraModuleNames.Add("ShiftStoreTests");
        ExtraModuleNames.Add("ShiftStoreEditorTests");
    }
}
