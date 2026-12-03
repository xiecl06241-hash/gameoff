#pragma once

#include "CoreMinimal.h"

// English source strings are stable catalogue keys; SKU names and save data stay language-independent.
namespace ShiftLoc
{
	constexpr int32 LanguageCount = 4;
	SHIFTSTORE_API void Initialize();
	SHIFTSTORE_API int32 CurrentLanguage();
	SHIFTSTORE_API FString LanguageCode(int32 Index);
	SHIFTSTORE_API FString NativeName(int32 Index);
	SHIFTSTORE_API FString SettingsFile();
	SHIFTSTORE_API bool SetLanguage(int32 Index, bool bPersist = true);
	SHIFTSTORE_API FString Text(const FString& Source);
	SHIFTSTORE_API FString Format(const FString& Source, const TArray<FString>& Arguments);
	SHIFTSTORE_API bool Validate(FString& Error);
}

