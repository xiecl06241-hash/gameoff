#pragma once

#include "CoreMinimal.h"
#include "ShiftCostumeDirector.generated.h"

/**
 * 装扮决策器：蓝图子类 + Lua 覆写。
 * 返回 None 表示"交回 C++/JSON 决定"。
 */
UCLASS(Blueprintable, BlueprintType, Abstract)
class SHIFTSTORE_API UShiftCostumeDirector : public UObject
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "Shift|Costume")
	FName ResolveCostumeId(int32 NightIndex, int32 CustomerIndex, bool bMonster);

	virtual FName ResolveCostumeId_Implementation(int32 NightIndex, int32 CustomerIndex, bool bMonster)
	{
		return NAME_None;
	}
};