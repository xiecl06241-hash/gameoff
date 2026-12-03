#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "ShiftCostumeTypes.h"
#include "ShiftCostumeSubsystem.generated.h"

class AShiftCustomer;
class USkeletalMeshComponent;
class UShiftCostumeDirector;

UCLASS()
class SHIFTSTORE_API UShiftCostumeSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	UShiftCostumeSubsystem();

	virtual void Initialize(FSubsystemCollectionBase& Collection) override;

	/** 重新读清单。运行期调用安全，用于调试热更。 */
	UFUNCTION(BlueprintCallable, Category = "Shift|Costume")
	void ReloadCatalogue();

	UFUNCTION(BlueprintCallable, Category = "Shift|Costume")
	bool HasCostume(FName Id) const { return Lookup.Contains(Id); }

	const FShiftCostumeEntry* Find(FName Id) const;

	/** 优先级：Lua > 清单 rotation > 无（回落到原有随机染色）。 */
	FName PickFor(int32 NightIndex, int32 CustomerIndex, bool bMonster) const;

	/** 把外观套到网格上；资产缺失时返回 false，调用方保持默认外观。 */
	bool ApplyTo(USkeletalMeshComponent* MeshComponent, const FShiftCostumeEntry& Entry);

	int32 Num() const { return Entries.Num(); }

	static FString HotPatchManifestPath();
	static FString ShippedManifestPath();

private:
	void AddEntry(const FShiftCostumeEntry& Entry);
	void PostProcessRoot(const TSharedPtr<class FJsonObject>& Root);

	UPROPERTY()
	TArray<FShiftCostumeEntry> Entries;

	UPROPERTY()
	TArray<TObjectPtr<UObject>> KeepAlive;   // 软加载的资产必须强引用，否则会被 GC

	UPROPERTY()
	TObjectPtr<UShiftCostumeDirector> Director;

	TSoftClassPtr<UShiftCostumeDirector> DirectorClass;
	TMap<FName, int32> Lookup;
	TArray<FName> Rotation;
	FName MonsterCostume;
};