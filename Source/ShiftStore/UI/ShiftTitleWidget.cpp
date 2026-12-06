#include "ShiftTitleWidget.h"

#include "../ShiftLocalization.h"
#include "../ShiftStoreGameMode.h"
#include "ShiftLanguagePopup.h"
#include "ShiftSettingsWidget.h"

#include "Blueprint/WidgetTree.h"
#include "Components/Button.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "InputCoreTypes.h"

void UShiftTitleWidget::NativeConstruct()
{
	Super::NativeConstruct();
	SetIsFocusable(true);

	if (StartButton)
	{
		StartButton->OnClicked.AddDynamic(this, &UShiftTitleWidget::OnStart);
	}
	if (SettingsButton)
	{
		SettingsButton->OnClicked.AddDynamic(this, &UShiftTitleWidget::OnSettings);
	}
	if (LanguageButton)
	{
		LanguageButton->OnClicked.AddDynamic(this, &UShiftTitleWidget::OnLanguage);
	}

	if (SettingsPanel)
	{
		SettingsPanel->SetVisibility(ESlateVisibility::Collapsed);
		SettingsPanel->OnClosed.BindUObject(this, &UShiftTitleWidget::CloseSettings);
	}

	if (LanguagePopup)
	{
		LanguagePopup->SetVisibility(ESlateVisibility::Collapsed);
		LanguagePopup->OnClosed.BindUObject(this, &UShiftTitleWidget::OnLanguageChanged);
	}

	RefreshTexts();
}

void UShiftTitleWidget::RefreshTexts()
{
	ShiftLoc::ApplyFontToWidgetTree(WidgetTree);
	if (StartLabel)
	{
		StartLabel->SetText(FText::FromString(ShiftLoc::Text(TEXT("START GAME"))));
	}
	if (SettingsLabel)
	{
		SettingsLabel->SetText(FText::FromString(ShiftLoc::Text(TEXT("SETTINGS"))));
	}
	if (LanguageLabel)
	{
		LanguageLabel->SetText(FText::FromString(ShiftLoc::Text(TEXT("LANGUAGE"))));
	}
}

void UShiftTitleWidget::FocusMainButton()
{
	FocusMainButtonIndex(FocusedMainIndex);
}

UButton* UShiftTitleWidget::MainButtonAt(int32 Index) const
{
	switch (Index)
	{
	case 0: return StartButton.Get();
	case 1: return SettingsButton.Get();
	case 2: return LanguageButton.Get();
	default: return nullptr;
	}
}

void UShiftTitleWidget::SyncFocusedMainButton()
{
	for (int32 Index = 0; Index < MainButtonCount; ++Index)
	{
		if (UButton* Btn = MainButtonAt(Index))
		{
			if (Btn->HasKeyboardFocus())
			{
				FocusedMainIndex = Index;
				return;
			}
		}
	}
}

void UShiftTitleWidget::FocusMainButtonIndex(int32 Index)
{
	FocusedMainIndex = (Index % MainButtonCount + MainButtonCount) % MainButtonCount;
	if (UButton* Btn = MainButtonAt(FocusedMainIndex))
	{
		Btn->SetKeyboardFocus();
		return;
	}
	SetKeyboardFocus();
}

FReply UShiftTitleWidget::HandleTitleKey(const FKeyEvent& InKeyEvent)
{
	if ((LanguagePopup && LanguagePopup->IsVisible())
		|| (SettingsPanel && SettingsPanel->IsVisible())
		|| (MainPanel && !MainPanel->IsVisible()))
	{
		return FReply::Unhandled();
	}

	const FKey Key = InKeyEvent.GetKey();
	const bool bRepeat = InKeyEvent.IsRepeat();

	if (Key == EKeys::Up || Key == EKeys::W)
	{
		SyncFocusedMainButton();
		FocusMainButtonIndex(FocusedMainIndex - 1);
		return FReply::Handled();
	}
	if (Key == EKeys::Down || Key == EKeys::S)
	{
		SyncFocusedMainButton();
		FocusMainButtonIndex(FocusedMainIndex + 1);
		return FReply::Handled();
	}

	if (Key == EKeys::Enter || Key == EKeys::SpaceBar)
	{
		if (!bRepeat)
		{
			SyncFocusedMainButton();
			switch (FocusedMainIndex)
			{
			case 0: OnStart(); break;
			case 1: OnSettings(); break;
			case 2: OnLanguage(); break;
			default: break;
			}
		}
		return FReply::Handled();
	}

	if (Key == EKeys::L)
	{
		if (!bRepeat)
		{
			OnLanguage();
		}
		return FReply::Handled();
	}

	if (Key == EKeys::C)
	{
		if (!bRepeat)
		{
			if (AShiftStoreGameMode* GM = GetWorld()
				? GetWorld()->GetAuthGameMode<AShiftStoreGameMode>()
				: nullptr)
			{
				if (GM->Phase == EShiftPhase::Title && GM->bHasSavedProgress)
				{
					GM->ContinueSavedGame();
				}
			}
		}
		return FReply::Handled();
	}

	return FReply::Unhandled();
}

FReply UShiftTitleWidget::NativeOnPreviewKeyDown(
	const FGeometry& InGeometry, const FKeyEvent& InKeyEvent)
{
	const FReply Reply = HandleTitleKey(InKeyEvent);
	if (Reply.IsEventHandled())
	{
		return Reply;
	}
	return Super::NativeOnPreviewKeyDown(InGeometry, InKeyEvent);
}

FReply UShiftTitleWidget::NativeOnKeyDown(
	const FGeometry& InGeometry, const FKeyEvent& InKeyEvent)
{
	const FReply Reply = HandleTitleKey(InKeyEvent);
	if (Reply.IsEventHandled())
	{
		return Reply;
	}
	return Super::NativeOnKeyDown(InGeometry, InKeyEvent);
}

void UShiftTitleWidget::ShowLanguagePopupOnce()
{
	if (bLanguagePromptShown)
	{
		return;
	}
	bLanguagePromptShown = true;

	if (LanguagePopup)
	{
		LanguagePopup->ShowPopup();
	}
}

void UShiftTitleWidget::OnStart()
{
	if (AShiftStoreGameMode* GM = GetWorld()
		? GetWorld()->GetAuthGameMode<AShiftStoreGameMode>()
		: nullptr)
	{
		if (GM->Phase == EShiftPhase::Title)
		{
			GM->OnAdvanceScreenKey();
		}
	}
}

void UShiftTitleWidget::OnSettings()
{
	if (MainPanel)
	{
		MainPanel->SetVisibility(ESlateVisibility::Collapsed);
	}
	if (SettingsPanel)
	{
		SettingsPanel->RefreshLabels();
		SettingsPanel->SetVisibility(ESlateVisibility::Visible);
		SettingsPanel->FocusSlider();
	}
}

void UShiftTitleWidget::CloseSettings()
{
	if (MainPanel)
	{
		MainPanel->SetVisibility(ESlateVisibility::Visible);
	}
	if (SettingsPanel)
	{
		SettingsPanel->SetVisibility(ESlateVisibility::Collapsed);
	}
	FocusMainButtonIndex(FocusedMainIndex);
}

void UShiftTitleWidget::OnLanguage()
{
	if (LanguagePopup)
	{
		LanguagePopup->ShowPopup();
	}
}

void UShiftTitleWidget::OnLanguageChanged()
{
	RefreshTexts();
	FocusMainButtonIndex(FocusedMainIndex);
}