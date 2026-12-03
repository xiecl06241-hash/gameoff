#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "ShiftSaveSubsystem.generated.h"

USTRUCT()
struct FShiftSaveSnapshot
{
    GENERATED_BODY()

    UPROPERTY() int32 NightIndex = 0;
    UPROPERTY() int32 TotalMonstersWarded = 0;
    UPROPERTY() int32 TotalShiftsTriggered = 0;
    UPROPERTY() float Income = 0.f;
    UPROPERTY() float Losses = 0.f;
    UPROPERTY() bool bEndingStatsComplete = true;
    UPROPERTY() int32 NightStartWarded = 0;
    UPROPERTY() int32 NightStartShifts = 0;
};

UCLASS()
class SHIFTSTORE_API UShiftSaveSubsystem : public UGameInstanceSubsystem
{
    GENERATED_BODY()

public:
    bool Save(const FShiftSaveSnapshot& Snapshot, const FString& SlotName);
    bool Load(FShiftSaveSnapshot& OutSnapshot, const FString& SlotName) const;
    bool HasSave(const FString& SlotName) const;
    void DeleteSave(const FString& SlotName);

    static const FString& DefaultSlotName();
};