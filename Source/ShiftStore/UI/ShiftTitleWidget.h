#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Input/Reply.h"
#include "ShiftTitleWidget.generated.h"

class UButton;
class UTextBlock;
class UVerticalBox;
class UShiftSettingsWidget;
class UShiftLanguagePopup;

UCLASS()
class SHIFTSTORE_API UShiftTitleWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	virtual void NativeConstruct() override;
	virtual FReply NativeOnPreviewKeyDown(
		const FGeometry& InGeometry, const FKeyEvent& InKeyEvent) override;
	virtual FReply NativeOnKeyDown(
		const FGeometry& InGeometry, const FKeyEvent& InKeyEvent) override;

	void ShowLanguagePopupOnce();
	void RefreshTexts();
	void FocusMainButton();

private:
	static constexpr int32 MainButtonCount = 3;

	UPROPERTY(meta=(BindWidget))
	TObjectPtr<UVerticalBox> MainPanel;

	UPROPERTY(meta=(BindWidget))
	TObjectPtr<UButton> StartButton;

	UPROPERTY(meta=(BindWidget))
	TObjectPtr<UButton> SettingsButton;

	UPROPERTY(meta=(BindWidget))
	TObjectPtr<UButton> LanguageButton;

	UPROPERTY(meta=(BindWidget))
	TObjectPtr<UTextBlock> StartLabel;

	UPROPERTY(meta=(BindWidget))
	TObjectPtr<UTextBlock> SettingsLabel;

	UPROPERTY(meta=(BindWidget))
	TObjectPtr<UTextBlock> LanguageLabel;

	UPROPERTY(meta=(BindWidget))
	TObjectPtr<UShiftSettingsWidget> SettingsPanel;

	UPROPERTY(meta=(BindWidget))
	TObjectPtr<UShiftLanguagePopup> LanguagePopup;

	UFUNCTION()
	void OnStart();

	UFUNCTION()
	void OnSettings();

	UFUNCTION()
	void OnLanguage();

	void CloseSettings();
	void OnLanguageChanged();

	UButton* MainButtonAt(int32 Index) const;
	void SyncFocusedMainButton();
	void FocusMainButtonIndex(int32 Index);
	FReply HandleTitleKey(const FKeyEvent& InKeyEvent);

	int32 FocusedMainIndex = 0;
	bool bLanguagePromptShown = false;
};