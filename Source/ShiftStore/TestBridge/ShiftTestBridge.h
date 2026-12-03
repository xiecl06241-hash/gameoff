#pragma once

#include "CoreMinimal.h"

class AShiftStoreGameMode;
class AShiftPlayerController;

DECLARE_DELEGATE_OneParam(
    FShiftSpawnFeedbackTestDelegate, AShiftStoreGameMode*);

DECLARE_DELEGATE_TwoParams(
    FShiftPauseTickDelegate, AShiftPlayerController*, float);

DECLARE_DELEGATE_OneParam(
    FShiftPauseFinishDelegate, AShiftPlayerController*);

DECLARE_DELEGATE_TwoParams(
    FShiftSensitivityTickDelegate, AShiftPlayerController*, float);

DECLARE_DELEGATE_OneParam(
    FShiftSensitivityFinishDelegate, AShiftPlayerController*);

DECLARE_DELEGATE_TwoParams(
    FShiftLocalizationTickDelegate, AShiftStoreGameMode*, float);

DECLARE_DELEGATE_OneParam(
    FShiftLocalizationFinishDelegate, AShiftStoreGameMode*);

DECLARE_DELEGATE_RetVal_OneParam(
    bool, FShiftSelfTestStartDelegate, AShiftStoreGameMode*);

DECLARE_DELEGATE_TwoParams(
    FShiftSelfTestTickDelegate, AShiftStoreGameMode*, float);

DECLARE_DELEGATE_ThreeParams(
    FShiftSelfTestFinishDelegate,
    AShiftStoreGameMode*, bool, const FString&);

namespace ShiftTestBridge
{
    extern SHIFTSTORE_API FShiftSpawnFeedbackTestDelegate SpawnFeedbackTest;
    extern SHIFTSTORE_API FShiftPauseTickDelegate PauseTick;
    extern SHIFTSTORE_API FShiftPauseFinishDelegate PauseFinish;
    extern SHIFTSTORE_API FShiftSensitivityTickDelegate SensitivityTick;
    extern SHIFTSTORE_API FShiftSensitivityFinishDelegate SensitivityFinish;
    extern SHIFTSTORE_API FShiftLocalizationTickDelegate LocalizationTick;
    extern SHIFTSTORE_API FShiftLocalizationFinishDelegate LocalizationFinish;
    extern SHIFTSTORE_API FShiftSelfTestStartDelegate SelfTestStart;
    extern SHIFTSTORE_API FShiftSelfTestTickDelegate SelfTestTick;
    extern SHIFTSTORE_API FShiftSelfTestFinishDelegate SelfTestFinish;
}
