#include "SRatRaceMatchHUD.h"

#include "Styling/CoreStyle.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

namespace
{
	const FLinearColor PanelBackgroundColor(0.05f, 0.06f, 0.09f, 0.82f);
	const FLinearColor OverlayBackgroundColor(0.04f, 0.05f, 0.08f, 0.90f);
	const FLinearColor CardAliveBackgroundColor(0.08f, 0.09f, 0.13f, 0.86f);
	const FLinearColor CardEliminatedBackgroundColor(0.08f, 0.05f, 0.06f, 0.60f);
	const FLinearColor CardPlagueBackgroundColor(0.11f, 0.24f, 0.09f, 0.94f);
	const FLinearColor CardWinnerBackgroundColor(0.20f, 0.16f, 0.04f, 0.92f);
	const FLinearColor PrimaryTextColor(0.96f, 0.97f, 0.99f, 1.0f);
	const FLinearColor MutedTextColor(0.75f, 0.78f, 0.84f, 1.0f);
	const FLinearColor AliveStatusColor(0.45f, 0.92f, 0.55f, 1.0f);
	const FLinearColor PlagueStatusColor(0.45f, 1.0f, 0.28f, 1.0f);
	const FLinearColor StunnedStatusColor(1.0f, 0.80f, 0.22f, 1.0f);
	const FLinearColor EliminatedStatusColor(0.95f, 0.35f, 0.35f, 1.0f);
	const FLinearColor WinnerStatusColor(1.0f, 0.84f, 0.25f, 1.0f);
}

void SRatRaceMatchHUD::Construct(const FArguments& InArgs)
{
	const FSlateBrush* WhiteBrush = FCoreStyle::Get().GetBrush(TEXT("WhiteBrush"));

	ChildSlot
	[
		SNew(SOverlay)

		// Top bar: title, round, phase/timer, alive count, and compact rule reminder during Playing.
		+ SOverlay::Slot()
		.HAlign(HAlign_Fill)
		.VAlign(VAlign_Top)
		.Padding(FMargin(24.f, 18.f, 24.f, 0.f))
		[
			SNew(SBorder)
			.BorderImage(WhiteBrush)
			.BorderBackgroundColor(PanelBackgroundColor)
			.Padding(FMargin(18.f, 10.f))
			[
				SNew(SVerticalBox)

				+ SVerticalBox::Slot()
				.AutoHeight()
				[
					SNew(SHorizontalBox)

					+ SHorizontalBox::Slot()
					.FillWidth(1.f)
					.HAlign(HAlign_Left)
					.VAlign(VAlign_Center)
					[
						SNew(SHorizontalBox)

						+ SHorizontalBox::Slot()
						.AutoWidth()
						.VAlign(VAlign_Center)
						[
							SAssignNew(TopTitleText, STextBlock)
							.Font(FCoreStyle::GetDefaultFontStyle("Bold", 18))
							.ColorAndOpacity(PrimaryTextColor)
						]

						+ SHorizontalBox::Slot()
						.AutoWidth()
						.VAlign(VAlign_Center)
						.Padding(FMargin(14.f, 0.f, 0.f, 0.f))
						[
							SAssignNew(TopRoundText, STextBlock)
							.Font(FCoreStyle::GetDefaultFontStyle("Regular", 15))
							.ColorAndOpacity(MutedTextColor)
						]
					]

					+ SHorizontalBox::Slot()
					.AutoWidth()
					.HAlign(HAlign_Center)
					.VAlign(VAlign_Center)
					.Padding(FMargin(16.f, 0.f))
					[
						SAssignNew(TopPhaseTimerText, STextBlock)
						.Font(FCoreStyle::GetDefaultFontStyle("Bold", 20))
						.ColorAndOpacity(WinnerStatusColor)
					]

					+ SHorizontalBox::Slot()
					.FillWidth(1.f)
					.HAlign(HAlign_Right)
					.VAlign(VAlign_Center)
					[
						SAssignNew(TopAliveText, STextBlock)
						.Font(FCoreStyle::GetDefaultFontStyle("Bold", 15))
						.ColorAndOpacity(PrimaryTextColor)
					]
				]

				+ SVerticalBox::Slot()
				.AutoHeight()
				.HAlign(HAlign_Center)
				.Padding(FMargin(0.f, 4.f, 0.f, 0.f))
				[
					SAssignNew(TopCompactRulesText, STextBlock)
					.Font(FCoreStyle::GetDefaultFontStyle("Regular", 12))
					.ColorAndOpacity(MutedTextColor)
					.Justification(ETextJustify::Center)
				]
			]
		]

		// Center overlay: rules in Countdown, summary in RoundResults, winners/rematch in MatchResults; hidden in Playing.
		+ SOverlay::Slot()
		.HAlign(HAlign_Center)
		.VAlign(VAlign_Center)
		.Padding(FMargin(32.f))
		[
			SAssignNew(CenterOverlayBorder, SBorder)
			.BorderImage(WhiteBrush)
			.BorderBackgroundColor(OverlayBackgroundColor)
			.Padding(FMargin(36.f, 24.f))
			[
				SNew(SBox)
				.MinDesiredWidth(520.f)
				.MaxDesiredWidth(760.f)
				[
					SNew(SVerticalBox)

					+ SVerticalBox::Slot()
					.AutoHeight()
					.HAlign(HAlign_Center)
					.Padding(FMargin(0.f, 0.f, 0.f, 10.f))
					[
						SAssignNew(OverlayHeaderText, STextBlock)
						.Font(FCoreStyle::GetDefaultFontStyle("Bold", 28))
						.ColorAndOpacity(PrimaryTextColor)
						.Justification(ETextJustify::Center)
					]

					+ SVerticalBox::Slot()
					.AutoHeight()
					.HAlign(HAlign_Center)
					.Padding(FMargin(0.f, 0.f, 0.f, 14.f))
					[
						SAssignNew(OverlayBodyText, STextBlock)
						.Font(FCoreStyle::GetDefaultFontStyle("Regular", 16))
						.ColorAndOpacity(PrimaryTextColor)
						.WrapTextAt(680.f)
						.Justification(ETextJustify::Center)
					]

					+ SVerticalBox::Slot()
					.AutoHeight()
					.HAlign(HAlign_Center)
					.Padding(FMargin(0.f, 0.f, 0.f, 10.f))
					[
						SAssignNew(OverlaySecondaryText, STextBlock)
						.Font(FCoreStyle::GetDefaultFontStyle("Bold", 22))
						.ColorAndOpacity(WinnerStatusColor)
						.Justification(ETextJustify::Center)
					]

					+ SVerticalBox::Slot()
					.AutoHeight()
					.HAlign(HAlign_Center)
					[
						SAssignNew(OverlayHintText, STextBlock)
						.Font(FCoreStyle::GetDefaultFontStyle("Regular", 13))
						.ColorAndOpacity(MutedTextColor)
						.WrapTextAt(680.f)
						.Justification(ETextJustify::Center)
					]
				]
			]
		]

		// Bottom roster bar: 2-4 player cards with rat colors, scores, and Alive/Out/Winner status.
		+ SOverlay::Slot()
		.HAlign(HAlign_Center)
		.VAlign(VAlign_Bottom)
		.Padding(FMargin(24.f, 0.f, 24.f, 18.f))
		[
			SAssignNew(RosterBox, SHorizontalBox)
		]
	];

	SetHudState(InArgs._InitialState);
}

void SRatRaceMatchHUD::SetHudState(const FRatRaceMatchHudState& InState)
{
	HudState = InState;
	if (PlayerCards.Num() != HudState.Players.Num())
	{
		RebuildPlayerRoster(HudState.Players.Num());
	}
	RefreshWidgets();
}

EVisibility SRatRaceMatchHUD::GetCenterOverlayVisibility() const
{
	return CenterOverlayBorder.IsValid() ? CenterOverlayBorder->GetVisibility() : EVisibility::Collapsed;
}

FText SRatRaceMatchHUD::GetOverlayHintText() const
{
	return OverlayHintText.IsValid() ? OverlayHintText->GetText() : FText::GetEmpty();
}

void SRatRaceMatchHUD::RebuildPlayerRoster(int32 PlayerCount)
{
	if (!RosterBox.IsValid())
	{
		return;
	}

	RosterBox->ClearChildren();
	PlayerCards.Reset();
	PlayerCards.Reserve(PlayerCount);

	const FSlateBrush* WhiteBrush = FCoreStyle::Get().GetBrush(TEXT("WhiteBrush"));

	for (int32 Index = 0; Index < PlayerCount; ++Index)
	{
		FPlayerCardWidgets Card;

		RosterBox->AddSlot()
		.AutoWidth()
		.Padding(FMargin(6.f, 0.f))
		[
			SAssignNew(Card.CardBorder, SBorder)
			.BorderImage(WhiteBrush)
			.BorderBackgroundColor(CardAliveBackgroundColor)
			.Padding(FMargin(12.f, 8.f))
			[
				SNew(SBox)
				.MinDesiredWidth(160.f)
				[
					SNew(SHorizontalBox)

					+ SHorizontalBox::Slot()
					.AutoWidth()
					.VAlign(VAlign_Fill)
					.Padding(FMargin(0.f, 0.f, 10.f, 0.f))
					[
						SNew(SBox)
						.WidthOverride(12.f)
						.HeightOverride(44.f)
						[
							SAssignNew(Card.ColorSwatch, SBorder)
							.BorderImage(WhiteBrush)
							.BorderBackgroundColor(FLinearColor::White)
						]
					]

					+ SHorizontalBox::Slot()
					.FillWidth(1.f)
					.VAlign(VAlign_Center)
					[
						SNew(SVerticalBox)

						+ SVerticalBox::Slot()
						.AutoHeight()
						[
							SNew(SHorizontalBox)

							+ SHorizontalBox::Slot()
							.FillWidth(1.f)
							.HAlign(HAlign_Left)
							.VAlign(VAlign_Center)
							[
								SAssignNew(Card.LabelText, STextBlock)
								.Font(FCoreStyle::GetDefaultFontStyle("Bold", 15))
								.ColorAndOpacity(PrimaryTextColor)
							]

							+ SHorizontalBox::Slot()
							.AutoWidth()
							.HAlign(HAlign_Right)
							.VAlign(VAlign_Center)
							.Padding(FMargin(8.f, 0.f, 0.f, 0.f))
							[
								SAssignNew(Card.ScoreText, STextBlock)
								.Font(FCoreStyle::GetDefaultFontStyle("Bold", 15))
								.ColorAndOpacity(PrimaryTextColor)
							]
						]

						+ SVerticalBox::Slot()
						.AutoHeight()
						.Padding(FMargin(0.f, 2.f, 0.f, 0.f))
						[
							SAssignNew(Card.StatusText, STextBlock)
							.Font(FCoreStyle::GetDefaultFontStyle("Bold", 11))
							.ColorAndOpacity(AliveStatusColor)
						]
					]
				]
			]
		];

		PlayerCards.Add(MoveTemp(Card));
	}
}

void SRatRaceMatchHUD::RefreshWidgets()
{
	SetVisibility(HudState.bVisible ? EVisibility::HitTestInvisible : EVisibility::Collapsed);

	if (TopTitleText.IsValid())
	{
		const FText TitleText = HudState.MatchModeLabel.IsEmpty()
			? HudState.RoundTitle
			: FText::FromString(FString::Printf(TEXT("%s  -  %s"), *HudState.MatchModeLabel, *HudState.RoundTitle.ToString()));
		TopTitleText->SetText(TitleText);
	}

	if (TopRoundText.IsValid())
	{
		TopRoundText->SetText(FText::FromString(
			FString::Printf(TEXT("Round %d / %d"), HudState.CurrentRound, FMath::Max(1, HudState.TotalRounds))));
	}

	if (TopPhaseTimerText.IsValid())
	{
		const FString PhaseTimerString = HudState.Phase == ERatRaceMatchPhase::MatchResults
			? HudState.PhaseLabel
			: FString::Printf(TEXT("%s: %d"), *HudState.PhaseLabel, HudState.DisplaySeconds);
		TopPhaseTimerText->SetText(FText::FromString(PhaseTimerString));
	}

	if (TopAliveText.IsValid())
	{
		if (!HudState.ModeStatusText.IsEmpty())
		{
			TopAliveText->SetText(FText::FromString(HudState.ModeStatusText));
			TopAliveText->SetColorAndOpacity(HudState.Phase == ERatRaceMatchPhase::Playing
				? PlagueStatusColor
				: PrimaryTextColor);
		}
		else
		{
			TopAliveText->SetText(FText::FromString(
				FString::Printf(TEXT("Alive: %d / %d"), HudState.AlivePlayerCount, HudState.ActivePlayerCount)));
			TopAliveText->SetColorAndOpacity(PrimaryTextColor);
		}
	}

	if (TopCompactRulesText.IsValid())
	{
		const bool bShowCompactRules = HudState.Phase == ERatRaceMatchPhase::Playing && !HudState.RoundRules.IsEmpty();
		TopCompactRulesText->SetVisibility(bShowCompactRules ? EVisibility::HitTestInvisible : EVisibility::Collapsed);
		TopCompactRulesText->SetText(HudState.RoundRules);
	}

	if (CenterOverlayBorder.IsValid())
	{
		CenterOverlayBorder->SetVisibility(
			HudState.bShowCenterOverlay ? EVisibility::HitTestInvisible : EVisibility::Collapsed);
	}

	if (HudState.bShowRulesOverlay)
	{
		if (OverlayHeaderText.IsValid())
		{
			OverlayHeaderText->SetText(FText::FromString(FString::Printf(
				TEXT("%s  -  Round %d / %d"),
				*HudState.RoundTitle.ToString(),
				HudState.CurrentRound,
				FMath::Max(1, HudState.TotalRounds))));
		}
		if (OverlayBodyText.IsValid())
		{
			OverlayBodyText->SetText(HudState.RoundRules);
			OverlayBodyText->SetVisibility(HudState.RoundRules.IsEmpty() ? EVisibility::Collapsed : EVisibility::HitTestInvisible);
		}
		if (OverlaySecondaryText.IsValid())
		{
			OverlaySecondaryText->SetText(FText::FromString(
				FString::Printf(TEXT("%s %d"), *HudState.PhaseLabel, HudState.DisplaySeconds)));
			OverlaySecondaryText->SetColorAndOpacity(WinnerStatusColor);
			OverlaySecondaryText->SetVisibility(EVisibility::HitTestInvisible);
		}
		if (OverlayHintText.IsValid())
		{
			OverlayHintText->SetText(HudState.ControlsHint);
			OverlayHintText->SetVisibility(HudState.ControlsHint.IsEmpty() ? EVisibility::Collapsed : EVisibility::HitTestInvisible);
		}
	}
	else if (HudState.bShowRoundResultsOverlay)
	{
		if (OverlayHeaderText.IsValid())
		{
			OverlayHeaderText->SetText(FText::FromString(FString::Printf(
				TEXT("Round %d / %d Complete"),
				HudState.CurrentRound,
				FMath::Max(1, HudState.TotalRounds))));
		}
		if (OverlayBodyText.IsValid())
		{
			OverlayBodyText->SetText(FText::FromString(HudState.OutcomeSummary));
			OverlayBodyText->SetVisibility(HudState.OutcomeSummary.IsEmpty() ? EVisibility::Collapsed : EVisibility::HitTestInvisible);
		}
		if (OverlaySecondaryText.IsValid())
		{
			OverlaySecondaryText->SetText(FText::FromString(
				FString::Printf(TEXT("Next in %d"), HudState.DisplaySeconds)));
			OverlaySecondaryText->SetColorAndOpacity(PrimaryTextColor);
			OverlaySecondaryText->SetVisibility(EVisibility::HitTestInvisible);
		}
		if (OverlayHintText.IsValid())
		{
			OverlayHintText->SetText(FText::GetEmpty());
			OverlayHintText->SetVisibility(EVisibility::Collapsed);
		}
	}
	else if (HudState.bShowMatchResultsOverlay)
	{
		if (OverlayHeaderText.IsValid())
		{
			OverlayHeaderText->SetText(FText::FromString(HudState.MatchModeLabel.IsEmpty()
				? TEXT("Match Complete")
				: FString::Printf(TEXT("%s Complete"), *HudState.MatchModeLabel)));
		}
		if (OverlayBodyText.IsValid())
		{
			OverlayBodyText->SetText(FText::GetEmpty());
			OverlayBodyText->SetVisibility(EVisibility::Collapsed);
		}
		if (OverlaySecondaryText.IsValid())
		{
			OverlaySecondaryText->SetText(FText::FromString(HudState.OutcomeSummary));
			OverlaySecondaryText->SetColorAndOpacity(WinnerStatusColor);
			OverlaySecondaryText->SetVisibility(EVisibility::HitTestInvisible);
		}
		if (OverlayHintText.IsValid())
		{
			FString CombinedHints;
			if (!HudState.RematchHint.IsEmpty())
			{
				CombinedHints = HudState.RematchHint.ToString();
			}
			if (!HudState.ReturnToMenuHint.IsEmpty())
			{
				if (!CombinedHints.IsEmpty())
				{
					CombinedHints += TEXT("\n");
				}
				CombinedHints += HudState.ReturnToMenuHint.ToString();
			}

			OverlayHintText->SetText(FText::FromString(CombinedHints));
			OverlayHintText->SetVisibility(CombinedHints.IsEmpty() ? EVisibility::Collapsed : EVisibility::HitTestInvisible);
		}
	}

	const int32 CardCount = FMath::Min(PlayerCards.Num(), HudState.Players.Num());
	for (int32 Index = 0; Index < CardCount; ++Index)
	{
		const FRatRacePlayerHudInfo& Player = HudState.Players[Index];
		const FPlayerCardWidgets& Card = PlayerCards[Index];

		if (Card.CardBorder.IsValid())
		{
			const FLinearColor BgColor = Player.bIsMatchWinner
				? CardWinnerBackgroundColor
				: (Player.bIsEliminated
					? CardEliminatedBackgroundColor
					: (Player.bIsPlague ? CardPlagueBackgroundColor : CardAliveBackgroundColor));
			Card.CardBorder->SetBorderBackgroundColor(BgColor);
		}

		if (Card.ColorSwatch.IsValid())
		{
			FLinearColor SwatchColor = Player.Color;
			SwatchColor.A = Player.bIsEliminated && !Player.bIsMatchWinner ? 0.45f : 1.0f;
			Card.ColorSwatch->SetBorderBackgroundColor(SwatchColor);
		}

		if (Card.LabelText.IsValid())
		{
			Card.LabelText->SetText(FText::FromString(Player.Label));
			Card.LabelText->SetColorAndOpacity(Player.bIsEliminated && !Player.bIsMatchWinner ? MutedTextColor : PrimaryTextColor);
		}

		if (Card.ScoreText.IsValid())
		{
			Card.ScoreText->SetText(FText::FromString(
				FString::Printf(TEXT("%d %s"), Player.Score, Player.Score == 1 ? TEXT("pt") : TEXT("pts"))));
			Card.ScoreText->SetColorAndOpacity(Player.bIsMatchWinner ? WinnerStatusColor : PrimaryTextColor);
		}

		if (Card.StatusText.IsValid())
		{
			if (Player.bIsMatchWinner)
			{
				Card.StatusText->SetText(FText::FromString(TEXT("WINNER")));
				Card.StatusText->SetColorAndOpacity(WinnerStatusColor);
			}
			else if (Player.bIsEliminated)
			{
				Card.StatusText->SetText(FText::FromString(TEXT("OUT")));
				Card.StatusText->SetColorAndOpacity(EliminatedStatusColor);
			}
			else if (Player.bIsPlague && Player.bIsStunned)
			{
				Card.StatusText->SetText(FText::FromString(TEXT("PLAGUE (STUNNED)")));
				Card.StatusText->SetColorAndOpacity(StunnedStatusColor);
			}
			else if (Player.bIsPlague)
			{
				Card.StatusText->SetText(FText::FromString(TEXT("PLAGUE")));
				Card.StatusText->SetColorAndOpacity(PlagueStatusColor);
			}
			else if (Player.bIsStunned)
			{
				Card.StatusText->SetText(FText::FromString(TEXT("STUNNED")));
				Card.StatusText->SetColorAndOpacity(StunnedStatusColor);
			}
			else if (Player.TugPlatformSection > 0)
			{
				Card.StatusText->SetText(FText::FromString(FString::Printf(TEXT("SECTION %d"), Player.TugPlatformSection)));
				Card.StatusText->SetColorAndOpacity(AliveStatusColor);
			}
			else if (!HudState.ModeStatusText.IsEmpty())
			{
				Card.StatusText->SetText(FText::FromString(TEXT("HEALTHY")));
				Card.StatusText->SetColorAndOpacity(AliveStatusColor);
			}
			else
			{
				Card.StatusText->SetText(FText::FromString(TEXT("ALIVE")));
				Card.StatusText->SetColorAndOpacity(AliveStatusColor);
			}
		}
	}
}
