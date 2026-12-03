#include "ShiftSaveSubsystem.h"
#include "../ShiftSaveGame.h"
#include "Kismet/GameplayStatics.h"

const FString& UShiftSaveSubsystem::DefaultSlotName()
{
    static const FString Name(TEXT("ShiftStoreSlot"));
    return Name;
}

bool UShiftSaveSubsystem::Save(
    const FShiftSaveSnapshot& Snapshot, const FString& SlotName)
{
    UShiftSaveGame* SG = Cast<UShiftSaveGame>(
        UGameplayStatics::CreateSaveGameObject(UShiftSaveGame::StaticClass()));

    if (!SG) return false;

    SG->SavedNightIndex = Snapshot.NightIndex;
    SG->CumulativeIncome = Snapshot.Income;
    SG->CumulativeLosses = Snapshot.Losses;
    SG->StatsVersion = 1;
    SG->bEndingStatsComplete = Snapshot.bEndingStatsComplete;
    SG->TotalMonstersWarded = Snapshot.TotalMonstersWarded;
    SG->TotalShiftsTriggered = Snapshot.TotalShiftsTriggered;
    SG->NightStartWarded = Snapshot.NightStartWarded;
    SG->NightStartShifts = Snapshot.NightStartShifts;

    return UGameplayStatics::SaveGameToSlot(SG, SlotName, 0);
}

bool UShiftSaveSubsystem::Load(
    FShiftSaveSnapshot& Out, const FString& SlotName) const
{
    if (!UGameplayStatics::DoesSaveGameExist(SlotName, 0)) return false;

    UShiftSaveGame* SG = Cast<UShiftSaveGame>(
        UGameplayStatics::LoadGameFromSlot(SlotName, 0));

    if (!SG) return false;

    Out.NightIndex = SG->SavedNightIndex;
    Out.Income = SG->CumulativeIncome;
    Out.Losses = SG->CumulativeLosses;
    Out.TotalMonstersWarded = SG->StatsVersion > 0 ? SG->NightStartWarded : 0;
    Out.TotalShiftsTriggered = SG->StatsVersion > 0 ? SG->NightStartShifts : 0;
    Out.bEndingStatsComplete = SG->StatsVersion > 0
        ? SG->bEndingStatsComplete
        : Out.NightIndex == 0;
    Out.NightStartWarded = SG->NightStartWarded;
    Out.NightStartShifts = SG->NightStartShifts;
    return true;
}

bool UShiftSaveSubsystem::HasSave(const FString& SlotName) const
{
    return UGameplayStatics::DoesSaveGameExist(SlotName, 0);
}

void UShiftSaveSubsystem::DeleteSave(const FString& SlotName)
{
    UGameplayStatics::DeleteGameInSlot(SlotName, 0);
}