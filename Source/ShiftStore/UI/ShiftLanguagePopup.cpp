#include "ShiftLanguagePopup.h"

#include "../ShiftLocalization.h"
#include "../ShiftStoreGameMode.h"

#include "Blueprint/WidgetTree.h"
#include "Components/Button.h"
#include "Components/TextBlock.h"
#include "InputCoreTypes.h"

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
	SetIsFocusable(true);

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
	FocusedLanguage = FMath::Clamp(
		ShiftLoc::CurrentLanguage(), 0, ShiftLoc::LanguageCount - 1);
	SetVisibility(ESlateVisibility::Visible);
	FocusLanguageButton(FocusedLanguage);
}

UButton* UShiftLanguagePopup::ButtonForLanguage(int32 Index) const
{
	switch (Index)
	{
	case 0: return EnglishButton.Get();
	case 1: return JapaneseButton.Get();
	case 2: return TraditionalChineseButton.Get();
	case 3: return SimplifiedChineseButton.Get();
	default: return nullptr;
	}
}

void UShiftLanguagePopup::SyncFocusedLanguageFromButtons()
{
	for (int32 Index = 0; Index < ShiftLoc::LanguageCount; ++Index)
	{
		if (UButton* Btn = ButtonForLanguage(Index))
		{
			if (Btn->HasKeyboardFocus())
			{
				FocusedLanguage = Index;
				return;
			}
		}
	}
}

void UShiftLanguagePopup::FocusLanguageButton(int32 Index)
{
	FocusedLanguage = (Index % ShiftLoc::LanguageCount + ShiftLoc::LanguageCount)
		% ShiftLoc::LanguageCount;
	if (UButton* Btn = ButtonForLanguage(FocusedLanguage))
	{
		Btn->SetKeyboardFocus();
		return;
	}
	SetKeyboardFocus();
}

void UShiftLanguagePopup::CloseWithoutChanging()
{
	SetVisibility(ESlateVisibility::Collapsed);
	OnClosed.ExecuteIfBound();
}

FReply UShiftLanguagePopup::HandleLanguageKey(const FKeyEvent& InKeyEvent)
{
	if (GetVisibility() != ESlateVisibility::Visible)
	{
		return FReply::Unhandled();
	}

	const FKey Key = InKeyEvent.GetKey();
	const bool bRepeat = InKeyEvent.IsRepeat();

	const FKey PrimaryNums[] = { EKeys::One, EKeys::Two, EKeys::Three, EKeys::Four };
	const FKey NumPadNums[] = {
		EKeys::NumPadOne, EKeys::NumPadTwo, EKeys::NumPadThree, EKeys::NumPadFour
	};
	for (int32 Index = 0; Index < ShiftLoc::LanguageCount; ++Index)
	{
		if (Key == PrimaryNums[Index] || Key == NumPadNums[Index])
		{
			if (!bRepeat)
			{
				Choose(Index);
			}
			return FReply::Handled();
		}
	}

	if (Key == EKeys::Up || Key == EKeys::W)
	{
		SyncFocusedLanguageFromButtons();
		FocusLanguageButton(FocusedLanguage - 1);
		return FReply::Handled();
	}
	if (Key == EKeys::Down || Key == EKeys::S)
	{
		SyncFocusedLanguageFromButtons();
		FocusLanguageButton(FocusedLanguage + 1);
		return FReply::Handled();
	}

	if (Key == EKeys::Enter || Key == EKeys::SpaceBar)
	{
		if (!bRepeat)
		{
			SyncFocusedLanguageFromButtons();
			Choose(FocusedLanguage);
		}
		return FReply::Handled();
	}

	if (Key == EKeys::Escape)
	{
		if (!bRepeat)
		{
			CloseWithoutChanging();
		}
		return FReply::Handled();
	}

	return FReply::Unhandled();
}

FReply UShiftLanguagePopup::NativeOnPreviewKeyDown(
	const FGeometry& InGeometry, const FKeyEvent& InKeyEvent)
{
	const FReply Reply = HandleLanguageKey(InKeyEvent);
	if (Reply.IsEventHandled())
	{
		return Reply;
	}
	return Super::NativeOnPreviewKeyDown(InGeometry, InKeyEvent);
}

FReply UShiftLanguagePopup::NativeOnKeyDown(
	const FGeometry& InGeometry, const FKeyEvent& InKeyEvent)
{
	const FReply Reply = HandleLanguageKey(InKeyEvent);
	if (Reply.IsEventHandled())
	{
		return Reply;
	}
	return Super::NativeOnKeyDown(InGeometry, InKeyEvent);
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