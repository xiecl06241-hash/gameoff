#include "ShiftLanguagePopup.h"

#include "../ShiftLocalization.h"
#include "../ShiftStoreGameMode.h"

#include "Blueprint/WidgetTree.h"
#include "Components/Button.h"
#include "Components/TextBlock.h"

namespace
{
	void ApplyButtonLanguageFont(UButton* Btn, int32 LangIndex)
	{
		if (!Btn) { return; }
		if (UTextBlock* Label = Cast<UTextBlock>(Btn->GetChildAt(0)))
		{
			ShiftLoc::ApplyFont(Label, LangIndex);
		}
	}
}

void UShiftLanguagePopup::NativeConstruct()
{
	Super::NativeConstruct();

	if (EnglishButton)
	{
		EnglishButton->OnClicked.AddDynamic(this, &UShiftLanguagePopup::OnEnglish);
	}
	if (JapaneseButton)
	{
		JapaneseButton->OnClicked.AddDynamic(this, &UShiftLanguagePopup::OnJapanese);
	}
	if (TraditionalChineseButton)
	{
		TraditionalChineseButton->OnClicked.AddDynamic(
			this, &UShiftLanguagePopup::OnTraditionalChinese);
	}
	if (SimplifiedChineseButton)
	{
		SimplifiedChineseButton->OnClicked.AddDynamic(
			this, &UShiftLanguagePopup::OnSimplifiedChinese);
	}

	ShiftLoc::ApplyFontToWidgetTree(WidgetTree);
	ApplyButtonLanguageFont(EnglishButton, 0);
	ApplyButtonLanguageFont(JapaneseButton, 1);
	ApplyButtonLanguageFont(TraditionalChineseButton, 2);
	ApplyButtonLanguageFont(SimplifiedChineseButton, 3);

	SetVisibility(ESlateVisibility::Collapsed);
}

void UShiftLanguagePopup::ShowPopup()
{
	ShiftLoc::ApplyFontToWidgetTree(WidgetTree);
	ApplyButtonLanguageFont(EnglishButton, 0);
	ApplyButtonLanguageFont(JapaneseButton, 1);
	ApplyButtonLanguageFont(TraditionalChineseButton, 2);
	ApplyButtonLanguageFont(SimplifiedChineseButton, 3);
	SetVisibility(ESlateVisibility::Visible);
	SetKeyboardFocus();
}

void UShiftLanguagePopup::Choose(int32 Index)
{
	if (!ShiftLoc::SetLanguage(Index, true))
	{
		return;
	}

	if (AShiftStoreGameMode* GM = GetWorld()
		? GetWorld()->GetAuthGameMode<AShiftStoreGameMode>()
		: nullptr)
	{
		GM->SelectedLanguage = Index;
	}

	SetVisibility(ESlateVisibility::Collapsed);
	OnClosed.ExecuteIfBound();
}

void UShiftLanguagePopup::OnEnglish()
{
	Choose(0);
}

void UShiftLanguagePopup::OnJapanese()
{
	Choose(1);
}

void UShiftLanguagePopup::OnTraditionalChinese()
{
	Choose(2);
}

void UShiftLanguagePopup::OnSimplifiedChinese()
{
	Choose(3);
}