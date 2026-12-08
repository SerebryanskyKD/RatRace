#pragma once

#include "CoreMinimal.h"
#include "RatRaceGameMode.h"
#include "Widgets/SCompoundWidget.h"

class SBorder;
class SHorizontalBox;
class STextBlock;

/** Slate HUD showing round title/rules, phase timer, player roster with colors/scores, and phase overlays. */
class RATRACE_API SRatRaceMatchHUD : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SRatRaceMatchHUD) {}
		SLATE_ARGUMENT(FRatRaceMatchHudState, InitialState)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	void SetHudState(const FRatRaceMatchHudState& InState);

	const FRatRaceMatchHudState& GetHudState() const { return HudState; }
	EVisibility GetCenterOverlayVisibility() const;
	FText GetOverlayHintText() const;

private:
	struct FPlayerCardWidgets
	{
		TSharedPtr<SBorder> CardBorder;
		TSharedPtr<SBorder> ColorSwatch;
		TSharedPtr<STextBlock> LabelText;
		TSharedPtr<STextBlock> ScoreText;
		TSharedPtr<STextBlock> StatusText;
	};

	void RebuildPlayerRoster(int32 PlayerCount);
	void RefreshWidgets();

	FRatRaceMatchHudState HudState;

	TSharedPtr<STextBlock> TopTitleText;
	TSharedPtr<STextBlock> TopRoundText;
	TSharedPtr<STextBlock> TopPhaseTimerText;
	TSharedPtr<STextBlock> TopAliveText;
	TSharedPtr<STextBlock> TopCompactRulesText;

	TSharedPtr<SBorder> CenterOverlayBorder;
	TSharedPtr<STextBlock> OverlayHeaderText;
	TSharedPtr<STextBlock> OverlayBodyText;
	TSharedPtr<STextBlock> OverlaySecondaryText;
	TSharedPtr<STextBlock> OverlayHintText;

	TSharedPtr<SHorizontalBox> RosterBox;
	TArray<FPlayerCardWidgets> PlayerCards;
};
