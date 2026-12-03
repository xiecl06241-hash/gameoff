#pragma once

#include "CoreMinimal.h"

class AShiftPlayerController;

class FShiftSensitivityTestRunner
{
public:
    static void Tick(AShiftPlayerController& PC, float DeltaSeconds);
    static void Finish(AShiftPlayerController& PC);
};
