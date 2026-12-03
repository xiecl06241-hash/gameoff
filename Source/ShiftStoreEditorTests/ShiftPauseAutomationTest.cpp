#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
    FShiftEditorSmokeTest,
    "ShiftStore.Editor.Smoke",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FShiftEditorSmokeTest::RunTest(const FString& Parameters)
{
    TestTrue(TEXT("Editor test module loads"), true);
    return true;
}
