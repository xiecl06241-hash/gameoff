#pragma once

#include "CoreMinimal.h"
#include "Engine/SkeletalMesh.h"
#include "Animation/AnimInstance.h"
#include "Materials/MaterialInterface.h"
#include "ShiftCostumeTypes.generated.h"

/** 一套可穿戴外观。全部用软引用，补丁包新增资产不需要重编。 */
USTRUCT(BlueprintType)
struct SHIFTSTORE_API FShiftCostumeEntry
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Costume")
	FName Id;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Costume")
	FText DisplayName;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Costume")
	TSoftObjectPtr<USkeletalMesh> Mesh;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Costume")
	TSoftClassPtr<UAnimInstance> AnimClass;

	/** 为空则沿用网格自带材质，只改参数。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Costume")
	TSoftObjectPtr<UMaterialInterface> Material;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Costume")
	FLinearColor Tint = FLinearColor(0.18f, 0.25f, 0.38f, 1.f);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Costume")
	FName TintParameter = FName(TEXT("Paint Tint"));

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Costume")
	bool bAllowOnMonster = true;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Costume")
	TArray<FName> Tags;
};