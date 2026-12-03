#pragma once

#include "CoreMinimal.h"

class AShiftStoreGameMode;

class FShiftLocalizationTestRunner
{
public:
    static void Check(AShiftStoreGameMode& GM, const FString& Name, bool bPassed);
    static void Tick(AShiftStoreGameMode& GM, float DeltaSeconds);
    static void Finish(AShiftStoreGameMode& GM);
};
