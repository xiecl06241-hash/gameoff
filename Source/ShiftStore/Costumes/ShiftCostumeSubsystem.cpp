#include "ShiftStore/Costumes/ShiftCostumeSubsystem.h"

#include "ShiftStore/Costumes/ShiftCostumeDirector.h"
#include "Components/SkeletalMeshComponent.h"
#include "Dom/JsonObject.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

DEFINE_LOG_CATEGORY_STATIC(LogShiftCostume, Log, All);

UShiftCostumeSubsystem::UShiftCostumeSubsystem()
{
	DirectorClass = TSoftClassPtr<UShiftCostumeDirector>(
		FSoftObjectPath(TEXT("/Game/ShiftStore/Blueprints/BP_ShiftCostumeDirector.BP_ShiftCostumeDirector_C")));
}

FString UShiftCostumeSubsystem::HotPatchManifestPath()
{
	// 和 UnLua 的脚本热更目录保持一致：Saved/PersistentDownloadDir/Content/...
	return FPaths::Combine(FPaths::ProjectPersistentDownloadDir(), TEXT("Content/Costumes/costumes.json"));
}

FString UShiftCostumeSubsystem::ShippedManifestPath()
{
	// UFS staging 进 pak 后，FFileHelper 依然能读（PakPlatformFile 在 IFileManager 之下）
	return FPaths::Combine(FPaths::ProjectContentDir(), TEXT("ShiftStore/Costumes/costumes.json"));
}

void UShiftCostumeSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	if (UClass* Class = DirectorClass.LoadSynchronous())
	{
		Director = NewObject<UShiftCostumeDirector>(this, Class);
	}
	ReloadCatalogue();
}

void UShiftCostumeSubsystem::ReloadCatalogue()
{
	Entries.Reset();
	Lookup.Reset();
	Rotation.Reset();
	MonsterCostume = NAME_None;

	FString Text;
	const FString Hot = HotPatchManifestPath();
	if (!FFileHelper::LoadFileToString(Text, *Hot))
	{
		if (!FFileHelper::LoadFileToString(Text, *ShippedManifestPath()))
		{
			UE_LOG(LogShiftCostume, Log, TEXT("No costume manifest; keeping built-in looks."));
			return;
		}
		UE_LOG(LogShiftCostume, Log, TEXT("Costume manifest: shipped copy."));
	}
	else
	{
		UE_LOG(LogShiftCostume, Log, TEXT("Costume manifest: HOT PATCH %s"), *Hot);
	}

	TSharedPtr<FJsonObject> Root;
	const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Text);
	if (!FJsonSerializer::Deserialize(Reader, Root) || !Root.IsValid())
	{
		UE_LOG(LogShiftCostume, Warning, TEXT("Costume manifest is not valid JSON; ignored."));
		return;
	}

	const TArray<TSharedPtr<FJsonValue>>* Items = nullptr;
	if (Root->TryGetArrayField(TEXT("costumes"), Items))
	{
		for (const TSharedPtr<FJsonValue>& Value : *Items)
		{
			const TSharedPtr<FJsonObject>* Object = nullptr;
			if (!Value.IsValid() || !Value->TryGetObject(Object) || !Object) { continue; }

			FShiftCostumeEntry Entry;
			FString Id, Path;
			if ((*Object)->TryGetStringField(TEXT("id"), Id) && !Id.IsEmpty())
			{
				Entry.Id = FName(*Id);
			}
			if (Entry.Id.IsNone()) { continue; }

			if ((*Object)->TryGetStringField(TEXT("mesh"), Path) && !Path.IsEmpty())
			{
				Entry.Mesh = TSoftObjectPtr<USkeletalMesh>(FSoftObjectPath(Path));
			}
			if ((*Object)->TryGetStringField(TEXT("anim"), Path) && !Path.IsEmpty())
			{
				Entry.AnimClass = TSoftClassPtr<UAnimInstance>(FSoftObjectPath(Path));
			}
			if ((*Object)->TryGetStringField(TEXT("material"), Path) && !Path.IsEmpty())
			{
				Entry.Material = TSoftObjectPtr<UMaterialInterface>(FSoftObjectPath(Path));
			}

			const TArray<TSharedPtr<FJsonValue>>* Tint = nullptr;
			if ((*Object)->TryGetArrayField(TEXT("tint"), Tint) && Tint->Num() >= 3)
			{
				Entry.Tint = FLinearColor(
					static_cast<float>((*Tint)[0]->AsNumber()),
					static_cast<float>((*Tint)[1]->AsNumber()),
					static_cast<float>((*Tint)[2]->AsNumber()),
					Tint->Num() > 3 ? static_cast<float>((*Tint)[3]->AsNumber()) : 1.f);
			}

			FString Param;
			if ((*Object)->TryGetStringField(TEXT("tintParameter"), Param) && !Param.IsEmpty())
			{
				Entry.TintParameter = FName(*Param);
			}
			bool bMonster = true;
			(*Object)->TryGetBoolField(TEXT("allowOnMonster"), bMonster);
			Entry.bAllowOnMonster = bMonster;

			AddEntry(Entry);
		}
	}

	PostProcessRoot(Root);
	UE_LOG(LogShiftCostume, Log, TEXT("Loaded %d costumes."), Entries.Num());
}

void UShiftCostumeSubsystem::AddEntry(const FShiftCostumeEntry& Entry)
{
	if (const int32* Existing = Lookup.Find(Entry.Id))
	{
		Entries[*Existing] = Entry;   // 后定义覆盖先定义，方便热补丁打小补丁
		return;
	}
	Lookup.Add(Entry.Id, Entries.Add(Entry));
}

void UShiftCostumeSubsystem::PostProcessRoot(const TSharedPtr<FJsonObject>& Root)
{
	const TArray<TSharedPtr<FJsonValue>>* Rot = nullptr;
	if (Root->TryGetArrayField(TEXT("rotation"), Rot))
	{
		for (const TSharedPtr<FJsonValue>& Value : *Rot)
		{
			if (!Value.IsValid()) { continue; }
			const FName Id(*Value->AsString());
			if (Lookup.Contains(Id)) { Rotation.Add(Id); }
		}
	}
	FString Monster;
	if (Root->TryGetStringField(TEXT("monster"), Monster))
	{
		MonsterCostume = FName(*Monster);
	}
}

const FShiftCostumeEntry* UShiftCostumeSubsystem::Find(FName Id) const
{
	if (const int32* Index = Lookup.Find(Id))
	{
		return &Entries[*Index];
	}
	return nullptr;
}

FName UShiftCostumeSubsystem::PickFor(int32 NightIndex, int32 CustomerIndex, bool bMonster) const
{
	if (Director)
	{
		const FName FromLua = Director->ResolveCostumeId(NightIndex, CustomerIndex, bMonster);
		if (!FromLua.IsNone() && Lookup.Contains(FromLua))
		{
			return FromLua;
		}
	}
	if (bMonster && !MonsterCostume.IsNone())
	{
		return MonsterCostume;
	}
	if (Rotation.IsEmpty())
	{
		return NAME_None;
	}
	// 按到达顺序轮转（可复现，方便自动化测试）；要随机就在 JSON 里把 rotation 打乱
	return Rotation[(NightIndex * 7 + CustomerIndex) % Rotation.Num()];
}

bool UShiftCostumeSubsystem::ApplyTo(USkeletalMeshComponent* MeshComponent, const FShiftCostumeEntry& Entry)
{
	if (!MeshComponent) { return false; }

	USkeletalMesh* LoadedMesh = Entry.Mesh.LoadSynchronous();
	if (!LoadedMesh)
	{
		// 典型情况：补丁包没挂上，或路径写错——静默回落，不要崩
		UE_LOG(LogShiftCostume, Warning, TEXT("Costume '%s': mesh missing (%s)."),
			*Entry.Id.ToString(), *Entry.Mesh.ToString());
		return false;
	}
	KeepAlive.AddUnique(LoadedMesh);
	MeshComponent->SetSkeletalMesh(LoadedMesh);

	if (UClass* AnimClass = Entry.AnimClass.LoadSynchronous())
	{
		KeepAlive.AddUnique(AnimClass);
		MeshComponent->SetAnimInstanceClass(AnimClass);
	}

	UMaterialInterface* Base = Entry.Material.LoadSynchronous();
	if (Base) { KeepAlive.AddUnique(Base); }

	for (int32 Slot = 0; Slot < MeshComponent->GetNumMaterials(); ++Slot)
	{
		if (Base) { MeshComponent->SetMaterial(Slot, Base); }
		UMaterialInstanceDynamic* Mid = MeshComponent->CreateDynamicMaterialInstance(Slot);
		if (!Mid) { continue; }
		// 兼容原有材质参数命名（老材质只用其中一个）
		const FName Params[] = { Entry.TintParameter, FName(TEXT("Paint Tint")), FName(TEXT("Tint")),
		                         FName(TEXT("BaseColor")), FName(TEXT("Color")), FName(TEXT("BodyColor")) };
		for (const FName& Param : Params)
		{
			Mid->SetVectorParameterValue(Param, Entry.Tint);
		}
	}
	return true;
}