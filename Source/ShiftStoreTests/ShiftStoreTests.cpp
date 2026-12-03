#include "Modules/ModuleManager.h"
#include "TestBridge/ShiftTestBridge.h"
#include "ShiftFeedbackTest.h"
#include "ShiftPauseTestRunner.h"
#include "ShiftSensitivityTestRunner.h"
#include "ShiftLocalizationTestRunner.h"
#include "ShiftStoreGameMode.h"
#include "ShiftPlayerController.h"

class FShiftStoreTestsModule : public IModuleInterface
{
public:
    virtual void StartupModule() override
    {
        ShiftTestBridge::SpawnFeedbackTest.BindLambda(
            [](AShiftStoreGameMode* GameMode)
            {
                if (GameMode && GameMode->GetWorld())
                {
                    GameMode->GetWorld()->SpawnActor<AShiftFeedbackTest>();
                }
            });
        ShiftTestBridge::PauseTick.BindLambda(
            [](AShiftPlayerController* PC, float Dt)
            {
                if (PC) FShiftPauseTestRunner::Tick(*PC, Dt);
            });

        ShiftTestBridge::PauseFinish.BindLambda(
            [](AShiftPlayerController* PC)
            {
                if (PC) FShiftPauseTestRunner::Finish(*PC);
            });

        ShiftTestBridge::SensitivityTick.BindLambda(
            [](AShiftPlayerController* PC, float Dt)
            {
                if (PC) FShiftSensitivityTestRunner::Tick(*PC, Dt);
            });

        ShiftTestBridge::SensitivityFinish.BindLambda(
            [](AShiftPlayerController* PC)
            {
                if (PC) FShiftSensitivityTestRunner::Finish(*PC);
            });

        ShiftTestBridge::LocalizationTick.BindLambda(
            [](AShiftStoreGameMode* GameMode, float Dt)
            {
                if (GameMode) FShiftLocalizationTestRunner::Tick(*GameMode, Dt);
            });

        ShiftTestBridge::LocalizationFinish.BindLambda(
            [](AShiftStoreGameMode* GameMode)
            {
                if (GameMode) FShiftLocalizationTestRunner::Finish(*GameMode);
            });
    }

    virtual void ShutdownModule() override
    {
        ShiftTestBridge::SpawnFeedbackTest.Unbind();
        ShiftTestBridge::PauseTick.Unbind();
        ShiftTestBridge::PauseFinish.Unbind();
        ShiftTestBridge::SensitivityTick.Unbind();
        ShiftTestBridge::SensitivityFinish.Unbind();
        ShiftTestBridge::LocalizationTick.Unbind();
        ShiftTestBridge::LocalizationFinish.Unbind();
    }
};

IMPLEMENT_MODULE(FShiftStoreTestsModule, ShiftStoreTests);
