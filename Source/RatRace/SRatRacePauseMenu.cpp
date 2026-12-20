#include "SRatRacePauseMenu.h"

#include "InputCoreTypes.h"
#include "Styling/CoreStyle.h"
#include "Styling/SlateTypes.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

namespace RatRacePauseUI
{
	const FLinearColor BackdropColor(0.03f, 0.02f, 0.01f, 0.58f);
	const FLinearColor CardBackgroundColor(0.11f, 0.08f, 0.05f, 0.95f);
	const FLinearColor CardOutlineColor(0.98f, 0.76f, 0.24f, 0.85f);

	const FLinearColor PrimaryTextColor(0.98f, 0.95f, 0.88f, 1.0f);
	const FLinearColor AccentGoldColor(0.98f, 0.76f, 0.24f, 1.0f);
	const FLinearColor MutedTextColor(0.76f, 0.71f, 0.62f, 1.0f);

	const FLinearColor NormalButtonBg(0.20f, 0.15f, 0.10f, 0.94f);
	const FLinearColor SelectedButtonBg(0.32f, 0.24f, 0.12f, 0.98f);
	const FLinearColor DangerButtonBg(0.50f, 0.17f, 0.15f, 0.96f);
	const FLinearColor DangerSelectedButtonBg(0.72f, 0.24f, 0.20f, 1.0f);

	const FLinearColor UnselectedBorderColor(0.36f, 0.28f, 0.18f, 0.80f);
	const FLinearColor SelectedBorderColor(0.98f, 0.76f, 0.24f, 1.0f);

	const FButtonStyle& GetFlatButtonStyle()
	{
		static FButtonStyle Style;
		static bool bInitialized = false;
		if (!bInitialized)
		{
			FSlateBrush TransparentBrush;
			TransparentBrush.DrawAs = ESlateBrushDrawType::NoDrawType;
			Style.SetNormal(TransparentBrush);
			Style.SetHovered(TransparentBrush);
			Style.SetPressed(TransparentBrush);
			Style.SetDisabled(TransparentBrush);
			Style.SetNormalPadding(FMargin(0.f));
			Style.SetPressedPadding(FMargin(0.f));
			bInitialized = true;
		}
		return Style;
	}
}

void SRatRacePauseMenu::Construct(const FArguments& InArgs)
{
	OnResumeDelegate = InArgs._OnResume;
	OnRequestMainMenuDelegate = InArgs._OnRequestMainMenu;
	OnConfirmMainMenuDelegate = InArgs._OnConfirmMainMenu;
	OnCancelMainMenuDelegate = InArgs._OnCancelMainMenu;
	ContextSubtitle = InArgs._ContextSubtitle;
	bConfirmExit = InArgs._bConfirmExit;
	SelectedOptionIndex = 0;

	const FSlateBrush* WhiteBrush = FCoreStyle::Get().GetBrush(TEXT("WhiteBrush"));
	const FButtonStyle& FlatStyle = RatRacePauseUI::GetFlatButtonStyle();

	ChildSlot
	[
		SNew(SBorder)
		.BorderImage(WhiteBrush)
		.BorderBackgroundColor(RatRacePauseUI::BackdropColor)
		.HAlign(HAlign_Center)
		.VAlign(VAlign_Center)
		[
			SNew(SBorder)
			.BorderImage(WhiteBrush)
			.BorderBackgroundColor(RatRacePauseUI::CardOutlineColor)
			.Padding(FMargin(2.f))
			[
				SNew(SBorder)
				.BorderImage(WhiteBrush)
				.BorderBackgroundColor(RatRacePauseUI::CardBackgroundColor)
				.Padding(FMargin(36.f, 28.f))
				[
					SNew(SBox)
					.MinDesiredWidth(420.f)
					.MaxDesiredWidth(520.f)
					[
						SNew(SVerticalBox)

						+ SVerticalBox::Slot()
						.AutoHeight()
						.HAlign(HAlign_Center)
						.Padding(FMargin(0.f, 0.f, 0.f, 6.f))
						[
							SAssignNew(HeaderText, STextBlock)
							.Font(FCoreStyle::GetDefaultFontStyle("Bold", 26))
							.ColorAndOpacity(RatRacePauseUI::AccentGoldColor)
							.Justification(ETextJustify::Center)
						]

						+ SVerticalBox::Slot()
						.AutoHeight()
						.HAlign(HAlign_Center)
						.Padding(FMargin(0.f, 0.f, 0.f, 22.f))
						[
							SAssignNew(SubtitleText, STextBlock)
							.Font(FCoreStyle::GetDefaultFontStyle("Regular", 14))
							.ColorAndOpacity(RatRacePauseUI::MutedTextColor)
							.WrapTextAt(440.f)
							.Justification(ETextJustify::Center)
						]

						// Primary button: Resume (main view) / Confirm Exit (confirmation view)
						+ SVerticalBox::Slot()
						.AutoHeight()
						.Padding(FMargin(0.f, 0.f, 0.f, 12.f))
						[
							SAssignNew(PrimaryButtonFrame, SBorder)
							.BorderImage(WhiteBrush)
							.BorderBackgroundColor(this, &SRatRacePauseMenu::GetOptionBorderColor, 0)
							.Padding(FMargin(2.f))
							[
								SNew(SButton)
								.ButtonStyle(&FlatStyle)
								.IsFocusable(false)
								.OnClicked(this, &SRatRacePauseMenu::TriggerPrimaryOption)
								.OnHovered_Lambda([this]()
								{
									SelectedOptionIndex = 0;
								})
								[
									SNew(SBorder)
									.BorderImage(WhiteBrush)
									.BorderBackgroundColor(this, &SRatRacePauseMenu::GetOptionBackgroundColor, 0)
									.Padding(FMargin(18.f, 12.f))
									.HAlign(HAlign_Center)
									[
										SAssignNew(PrimaryButtonText, STextBlock)
										.Font(FCoreStyle::GetDefaultFontStyle("Bold", 16))
										.ColorAndOpacity(RatRacePauseUI::PrimaryTextColor)
										.Justification(ETextJustify::Center)
									]
								]
							]
						]

						// Secondary button: Main Menu (main view) / Cancel (confirmation view)
						+ SVerticalBox::Slot()
						.AutoHeight()
						.Padding(FMargin(0.f, 0.f, 0.f, 18.f))
						[
							SAssignNew(SecondaryButtonFrame, SBorder)
							.BorderImage(WhiteBrush)
							.BorderBackgroundColor(this, &SRatRacePauseMenu::GetOptionBorderColor, 1)
							.Padding(FMargin(2.f))
							[
								SNew(SButton)
								.ButtonStyle(&FlatStyle)
								.IsFocusable(false)
								.OnClicked(this, &SRatRacePauseMenu::TriggerSecondaryOption)
								.OnHovered_Lambda([this]()
								{
									SelectedOptionIndex = 1;
								})
								[
									SNew(SBorder)
									.BorderImage(WhiteBrush)
									.BorderBackgroundColor(this, &SRatRacePauseMenu::GetOptionBackgroundColor, 1)
									.Padding(FMargin(18.f, 12.f))
									.HAlign(HAlign_Center)
									[
										SAssignNew(SecondaryButtonText, STextBlock)
										.Font(FCoreStyle::GetDefaultFontStyle("Bold", 16))
										.ColorAndOpacity(RatRacePauseUI::PrimaryTextColor)
										.Justification(ETextJustify::Center)
									]
								]
							]
						]

						+ SVerticalBox::Slot()
						.AutoHeight()
						.HAlign(HAlign_Center)
						[
							SAssignNew(HintText, STextBlock)
							.Font(FCoreStyle::GetDefaultFontStyle("Regular", 12))
							.ColorAndOpacity(RatRacePauseUI::MutedTextColor)
							.WrapTextAt(440.f)
							.Justification(ETextJustify::Center)
						]
					]
				]
			]
		]
	];

	RefreshVisuals();
}

void SRatRacePauseMenu::SetState(const FText& InContextSubtitle, bool bInConfirmExit)
{
	ContextSubtitle = InContextSubtitle;
	if (bConfirmExit != bInConfirmExit)
	{
		bConfirmExit = bInConfirmExit;
		// Default to Cancel (index 1) when opening exit confirmation to avoid accidental quits; Resume (index 0) on main view.
		SelectedOptionIndex = bConfirmExit ? 1 : 0;
	}
	RefreshVisuals();
}

FReply SRatRacePauseMenu::OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent)
{
	if (InKeyEvent.IsRepeat())
	{
		return FReply::Handled();
	}

	const FKey Key = InKeyEvent.GetKey();

	if (Key == EKeys::Escape || Key == EKeys::Gamepad_Special_Right || Key == EKeys::Gamepad_FaceButton_Right)
	{
		if (bConfirmExit)
		{
			return TriggerSecondaryOption();
		}
		return TriggerPrimaryOption();
	}

	if (Key == EKeys::Up || Key == EKeys::Down || Key == EKeys::W || Key == EKeys::S || Key == EKeys::Tab
		|| Key == EKeys::Gamepad_DPad_Up || Key == EKeys::Gamepad_DPad_Down
		|| Key == EKeys::Gamepad_LeftStick_Up || Key == EKeys::Gamepad_LeftStick_Down)
	{
		SelectedOptionIndex = (SelectedOptionIndex == 0) ? 1 : 0;
		return FReply::Handled();
	}

	if (Key == EKeys::Enter || Key == EKeys::SpaceBar || Key == EKeys::Gamepad_FaceButton_Bottom)
	{
		return SelectedOptionIndex == 0 ? TriggerPrimaryOption() : TriggerSecondaryOption();
	}

	return FReply::Handled();
}

FReply SRatRacePauseMenu::OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	return FReply::Handled().SetUserFocus(AsShared(), EFocusCause::Mouse);
}

FReply SRatRacePauseMenu::TriggerPrimaryOption()
{
	if (bConfirmExit)
	{
		OnConfirmMainMenuDelegate.ExecuteIfBound();
	}
	else
	{
		OnResumeDelegate.ExecuteIfBound();
	}
	return FReply::Handled();
}

FReply SRatRacePauseMenu::TriggerSecondaryOption()
{
	if (bConfirmExit)
	{
		OnCancelMainMenuDelegate.ExecuteIfBound();
	}
	else
	{
		OnRequestMainMenuDelegate.ExecuteIfBound();
	}
	return FReply::Handled();
}

void SRatRacePauseMenu::RefreshVisuals()
{
	if (bConfirmExit)
	{
		if (HeaderText.IsValid())
		{
			HeaderText->SetText(FText::FromString(TEXT("EXIT TO MAIN MENU?")));
		}
		if (SubtitleText.IsValid())
		{
			SubtitleText->SetText(FText::FromString(TEXT("Current match progress will be lost.")));
		}
		if (PrimaryButtonText.IsValid())
		{
			PrimaryButtonText->SetText(FText::FromString(TEXT("Confirm Exit")));
		}
		if (SecondaryButtonText.IsValid())
		{
			SecondaryButtonText->SetText(FText::FromString(TEXT("Cancel")));
		}
		if (HintText.IsValid())
		{
			HintText->SetText(FText::FromString(TEXT("Enter / A: Select   |   Esc / B: Cancel")));
		}
	}
	else
	{
		if (HeaderText.IsValid())
		{
			HeaderText->SetText(FText::FromString(TEXT("PAUSED")));
		}
		if (SubtitleText.IsValid())
		{
			SubtitleText->SetText(ContextSubtitle);
		}
		if (PrimaryButtonText.IsValid())
		{
			PrimaryButtonText->SetText(FText::FromString(TEXT("Resume")));
		}
		if (SecondaryButtonText.IsValid())
		{
			SecondaryButtonText->SetText(FText::FromString(TEXT("Main Menu")));
		}
		if (HintText.IsValid())
		{
			HintText->SetText(FText::FromString(TEXT("Esc / Start: Resume   |   Up / Down + Enter / A: Select")));
		}
	}
}

FSlateColor SRatRacePauseMenu::GetOptionBackgroundColor(int32 OptionIndex) const
{
	const bool bSelected = (SelectedOptionIndex == OptionIndex);
	if (bConfirmExit && OptionIndex == 0)
	{
		return bSelected ? RatRacePauseUI::DangerSelectedButtonBg : RatRacePauseUI::DangerButtonBg;
	}
	return bSelected ? RatRacePauseUI::SelectedButtonBg : RatRacePauseUI::NormalButtonBg;
}

FSlateColor SRatRacePauseMenu::GetOptionBorderColor(int32 OptionIndex) const
{
	return (SelectedOptionIndex == OptionIndex)
		? RatRacePauseUI::SelectedBorderColor
		: RatRacePauseUI::UnselectedBorderColor;
}
