#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"

class SBorder;
class STextBlock;

/** Minimal modal pause menu overlay supporting mouse, keyboard, and gamepad navigation. */
class RATRACE_API SRatRacePauseMenu : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SRatRacePauseMenu)
		: _bConfirmExit(false)
	{}
		SLATE_ARGUMENT(FText, ContextSubtitle)
		SLATE_ARGUMENT(bool, bConfirmExit)
		SLATE_EVENT(FSimpleDelegate, OnResume)
		SLATE_EVENT(FSimpleDelegate, OnRequestMainMenu)
		SLATE_EVENT(FSimpleDelegate, OnConfirmMainMenu)
		SLATE_EVENT(FSimpleDelegate, OnCancelMainMenu)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	void SetState(const FText& InContextSubtitle, bool bInConfirmExit);
	bool IsInConfirmExitMode() const { return bConfirmExit; }
	int32 GetSelectedOptionIndex() const { return SelectedOptionIndex; }

	virtual bool SupportsKeyboardFocus() const override { return true; }
	virtual FReply OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent) override;
	virtual FReply OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;

	FReply TriggerPrimaryOption();
	FReply TriggerSecondaryOption();

private:
	void RefreshVisuals();
	FSlateColor GetOptionBackgroundColor(int32 OptionIndex) const;
	FSlateColor GetOptionBorderColor(int32 OptionIndex) const;

	FSimpleDelegate OnResumeDelegate;
	FSimpleDelegate OnRequestMainMenuDelegate;
	FSimpleDelegate OnConfirmMainMenuDelegate;
	FSimpleDelegate OnCancelMainMenuDelegate;

	TSharedPtr<STextBlock> HeaderText;
	TSharedPtr<STextBlock> SubtitleText;
	TSharedPtr<STextBlock> PrimaryButtonText;
	TSharedPtr<STextBlock> SecondaryButtonText;
	TSharedPtr<STextBlock> HintText;
	TSharedPtr<SBorder> PrimaryButtonFrame;
	TSharedPtr<SBorder> SecondaryButtonFrame;

	FText ContextSubtitle;
	bool bConfirmExit = false;
	int32 SelectedOptionIndex = 0;
};
