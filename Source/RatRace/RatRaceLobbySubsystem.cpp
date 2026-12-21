#include "RatRaceLobbySubsystem.h"

#include "Blueprint/UserWidget.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/ScrollBox.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Components/WidgetSwitcher.h"
#include "Components/WrapBox.h"
#include "CoopGameInstance.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "Framework/Application/IInputProcessor.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/PlayerController.h"
#include "InputCoreTypes.h"
#include "Misc/PackageName.h"
#include "RatRaceGameMode.h"
#include "RatRaceRotation.h"
#include "Styling/CoreStyle.h"
#include "UObject/UObjectIterator.h"
#include "UObject/UnrealType.h"
#include "Widgets/SViewport.h"

namespace RatRaceLobbyUI
{
	constexpr int32 MainPageIndex = 0;
	constexpr int32 LevelsPageIndex = 1;
	constexpr int32 MaxLobbySlots = 4;

	const FLinearColor PanelBackgroundColor(0.11f, 0.08f, 0.05f, 0.90f);
	const FLinearColor SlotJoinedBgColor(0.16f, 0.12f, 0.08f, 0.92f);
	const FLinearColor SlotReadyBgColor(0.12f, 0.22f, 0.12f, 0.94f);
	const FLinearColor SlotEmptyBgColor(0.08f, 0.06f, 0.04f, 0.62f);

	const FLinearColor PrimaryTextColor(0.98f, 0.95f, 0.88f, 1.0f);
	const FLinearColor AccentGoldColor(0.98f, 0.76f, 0.24f, 1.0f);
	const FLinearColor MutedTextColor(0.74f, 0.69f, 0.60f, 1.0f);
	const FLinearColor ReadyStatusColor(0.42f, 0.92f, 0.52f, 1.0f);
	const FLinearColor WaitingStatusColor(0.98f, 0.72f, 0.25f, 1.0f);
	const FLinearColor ErrorStatusColor(0.95f, 0.42f, 0.35f, 1.0f);

	const FLinearColor SelectedCardTint(1.0f, 0.94f, 0.74f, 1.0f);
	const FLinearColor UnselectedCardTint(0.88f, 0.88f, 0.88f, 1.0f);
	const FLinearColor UnavailableCardTint(0.55f, 0.55f, 0.55f, 0.72f);

	const FLinearColor StartEnabledTint(0.98f, 0.74f, 0.22f, 1.0f);
	const FLinearColor StartDisabledTint(0.38f, 0.35f, 0.30f, 0.70f);
	const FLinearColor ActionButtonTint(0.92f, 0.78f, 0.48f, 1.0f);
	const FLinearColor LeaveButtonTint(0.85f, 0.36f, 0.32f, 1.0f);

	bool ResolveKnownMiniGameInfo(const FString& LevelMapPath, FText& OutTitle, FText& OutRules)
	{
		if (const FRatRaceMiniGameDef* Def = RatRaceMiniGames::FindByMapPath(RatRaceMiniGames::GetCatalog(), LevelMapPath))
		{
			OutTitle = Def->Title;
			OutRules = Def->LobbyRules;
			return true;
		}

		return false;
	}

	FText DeriveCardTitle(UUserWidget* CardWidget, const FString& LevelMapPath, int32 CardIndex)
	{
		FText KnownTitle;
		FText KnownRules;
		if (ResolveKnownMiniGameInfo(LevelMapPath, KnownTitle, KnownRules))
		{
			return KnownTitle;
		}

		if (CardWidget && CardWidget->WidgetTree)
		{
			if (const UTextBlock* CardTitleBlock = Cast<UTextBlock>(CardWidget->WidgetTree->FindWidget(TEXT("CardTitle"))))
			{
				const FText Candidate = CardTitleBlock->GetText();
				if (!Candidate.IsEmpty())
				{
					return Candidate;
				}
			}

			TArray<UWidget*> ChildWidgets;
			CardWidget->WidgetTree->GetAllWidgets(ChildWidgets);
			for (UWidget* Child : ChildWidgets)
			{
				if (const UTextBlock* TextBlock = Cast<UTextBlock>(Child))
				{
					const FText Candidate = TextBlock->GetText();
					if (!Candidate.IsEmpty())
					{
						return Candidate;
					}
				}
			}
		}

		if (!LevelMapPath.IsEmpty())
		{
			return FText::FromString(FPackageName::GetShortName(LevelMapPath));
		}

		return FText::FromString(FString::Printf(TEXT("Mini-Game %d"), CardIndex + 1));
	}
}

class FRatRaceLobbyInputProcessor : public IInputProcessor
{
public:
	explicit FRatRaceLobbyInputProcessor(URatRaceLobbySubsystem* InOwner)
		: Owner(InOwner)
	{
	}

	virtual void Tick(const float DeltaTime, FSlateApplication& SlateApp, TSharedRef<ICursor> Cursor) override {}

	virtual bool HandleKeyDownEvent(FSlateApplication& SlateApp, const FKeyEvent& InKeyEvent) override
	{
		if (InKeyEvent.IsRepeat())
		{
			return false;
		}

		URatRaceLobbySubsystem* Subsystem = Owner.Get();
		if (!Subsystem || !Subsystem->IsAttachedToMainMenu())
		{
			return false;
		}

		// Only intercept while the game viewport has focus so editor shortcuts remain untouched.
		const TSharedPtr<SViewport> GameViewport = SlateApp.GetGameViewport();
		if (GameViewport.IsValid() && !GameViewport->HasAnyUserFocusOrFocusedDescendants())
		{
			return false;
		}

		return Subsystem->HandleLobbyKeyInput(InKeyEvent.GetKey(), InKeyEvent.GetInputDeviceId());
	}

	virtual const TCHAR* GetDebugName() const override { return TEXT("RatRaceLobbyInputProcessor"); }

private:
	TWeakObjectPtr<URatRaceLobbySubsystem> Owner;
};

void URatRaceLobbyActionRelay::Initialize(
	URatRaceLobbySubsystem* InOwner,
	ERatRaceLobbyButtonAction InAction,
	int32 InIndex)
{
	Owner = InOwner;
	Action = InAction;
	Index = InIndex;
}

void URatRaceLobbyActionRelay::HandleClicked()
{
	if (URatRaceLobbySubsystem* Subsystem = Owner.Get())
	{
		Subsystem->HandleButtonAction(Action, Index);
	}
}

bool URatRaceLobbySubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* World = Cast<UWorld>(Outer);
	return World && World->IsGameWorld();
}

void URatRaceLobbySubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
}

void URatRaceLobbySubsystem::Deinitialize()
{
	DetachFromMainMenu();
	Super::Deinitialize();
}

void URatRaceLobbySubsystem::DetachFromMainMenu()
{
	UnregisterInputProcessor();

	if (LobbyStateChangedHandle.IsValid())
	{
		if (UCoopGameInstance* CoopGI = GetCoopGameInstance())
		{
			CoopGI->OnLobbyStateChanged.Remove(LobbyStateChangedHandle);
		}
		LobbyStateChangedHandle.Reset();
	}

	ActionRelays.Reset();
	MiniGameCards.Reset();
	LobbySlots.Reset();
	MainMenuWidget.Reset();
	PageSwitcher.Reset();
	OpenLevelsButton.Reset();
	PageLevelsCanvas.Reset();
	BackLevelsButton.Reset();
	LevelScrollBox.Reset();
	LevelCardWrapBox.Reset();
	LobbyPanelRoot.Reset();
	LobbyHeaderText.Reset();
	SelectedMiniGameText.Reset();
	SelectedMiniGameRulesText.Reset();
	LobbyStatusText.Reset();
	JoinPlayerButton.Reset();
	JoinPlayerButtonLabel.Reset();
	StartMatchButton.Reset();
	StartMatchButtonLabel.Reset();
	RandomMatchButton.Reset();
	RandomMatchButtonLabel.Reset();
	TransientNoticeText = FText::GetEmpty();
	SelectedCardIndex = INDEX_NONE;
	LastObservedPageIndex = INDEX_NONE;
	bAttachedToMenu = false;
}

void URatRaceLobbySubsystem::Tick(float DeltaTime)
{
	if (!bAttachedToMenu)
	{
		UWorld* World = GetWorld();
		if (!World || World->GetAuthGameMode<ARatRaceGameMode>() != nullptr)
		{
			return;
		}

		if (UUserWidget* LiveMenu = FindLiveMainMenuWidget())
		{
			AttachToMainMenu(LiveMenu);
		}
		return;
	}

	if (!MainMenuWidget.IsValid())
	{
		DetachFromMainMenu();
		return;
	}

	if (UWidgetSwitcher* Switcher = PageSwitcher.Get())
	{
		const int32 ActivePage = Switcher->GetActiveWidgetIndex();
		if (ActivePage != LastObservedPageIndex)
		{
			LastObservedPageIndex = ActivePage;
			if (ActivePage == RatRaceLobbyUI::LevelsPageIndex)
			{
				TransientNoticeText = FText::GetEmpty();
				RefreshLobbyUI();
			}
			FocusActivePageDefaultWidget();
		}
	}
}

TStatId URatRaceLobbySubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(URatRaceLobbySubsystem, STATGROUP_Tickables);
}

UCoopGameInstance* URatRaceLobbySubsystem::GetCoopGameInstance() const
{
	const UWorld* World = GetWorld();
	return World ? Cast<UCoopGameInstance>(World->GetGameInstance()) : nullptr;
}

UUserWidget* URatRaceLobbySubsystem::FindLiveMainMenuWidget() const
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return nullptr;
	}

	for (TObjectIterator<UUserWidget> It; It; ++It)
	{
		UUserWidget* Widget = *It;
		if (!IsValid(Widget)
			|| Widget->HasAnyFlags(RF_ClassDefaultObject)
			|| Widget->GetWorld() != World
			|| !Widget->IsInViewport())
		{
			continue;
		}

		if (Widget->GetClass() && Widget->GetClass()->GetName().StartsWith(TEXT("WBP_MainMenu")))
		{
			return Widget;
		}
	}

	return nullptr;
}

bool URatRaceLobbySubsystem::AttachToMainMenu(UUserWidget* InMenuWidget)
{
	if (!IsValid(InMenuWidget) || !InMenuWidget->WidgetTree)
	{
		return false;
	}

	if (bAttachedToMenu && MainMenuWidget.Get() == InMenuWidget)
	{
		RefreshLobbyUI();
		FocusActivePageDefaultWidget();
		return true;
	}

	UCanvasPanel* CandidatePageLevelsCanvas = Cast<UCanvasPanel>(InMenuWidget->WidgetTree->FindWidget(TEXT("Page_Levels")));
	if (!CandidatePageLevelsCanvas)
	{
		return false;
	}

	DetachFromMainMenu();

	MainMenuWidget = InMenuWidget;
	PageSwitcher = Cast<UWidgetSwitcher>(InMenuWidget->WidgetTree->FindWidget(TEXT("PageSwitcher")));
	OpenLevelsButton = Cast<UButton>(InMenuWidget->WidgetTree->FindWidget(TEXT("Btn_OpenLevels")));
	PageLevelsCanvas = CandidatePageLevelsCanvas;
	BackLevelsButton = Cast<UButton>(InMenuWidget->WidgetTree->FindWidget(TEXT("Btn_Back_Levels")));
	LevelScrollBox = Cast<UScrollBox>(InMenuWidget->WidgetTree->FindWidget(TEXT("LevelScroll")));
	LevelCardWrapBox = Cast<UWrapBox>(InMenuWidget->WidgetTree->FindWidget(TEXT("LevelCardWrap")));

	if (UCoopGameInstance* CoopGI = GetCoopGameInstance())
	{
		CoopGI->ResetLobbyReadiness();
		CoopGI->AssignGamepadsToLocalPlayers(false);

		if (LobbyStateChangedHandle.IsValid())
		{
			CoopGI->OnLobbyStateChanged.Remove(LobbyStateChangedHandle);
		}
		LobbyStateChangedHandle = CoopGI->OnLobbyStateChanged.AddUObject(this, &URatRaceLobbySubsystem::RefreshLobbyUI);
	}

	BindMiniGameCards();
	BuildLobbyPanel();

	bAttachedToMenu = true;
	LastObservedPageIndex = PageSwitcher.IsValid() ? PageSwitcher->GetActiveWidgetIndex() : INDEX_NONE;

	RegisterInputProcessor();
	RefreshLobbyUI();
	FocusActivePageDefaultWidget();
	return true;
}

bool URatRaceLobbySubsystem::IsOnLobbyPage() const
{
	return bAttachedToMenu
		&& PageSwitcher.IsValid()
		&& PageSwitcher->GetActiveWidgetIndex() == RatRaceLobbyUI::LevelsPageIndex;
}

void URatRaceLobbySubsystem::BindMiniGameCards()
{
	MiniGameCards.Reset();
	SelectedCardIndex = INDEX_NONE;

	TArray<UUserWidget*> CandidateCards;
	if (UWrapBox* Wrap = LevelCardWrapBox.Get())
	{
		const int32 ChildCount = Wrap->GetChildrenCount();
		for (int32 Index = 0; Index < ChildCount; ++Index)
		{
			if (UUserWidget* Card = Cast<UUserWidget>(Wrap->GetChildAt(Index)))
			{
				CandidateCards.Add(Card);
			}
		}
	}
	else if (UUserWidget* Menu = MainMenuWidget.Get())
	{
		for (int32 Index = 1; Index <= 5; ++Index)
		{
			const FName CardName(*FString::Printf(TEXT("Card_MiniGame%02d"), Index));
			if (UUserWidget* Card = Cast<UUserWidget>(Menu->WidgetTree->FindWidget(CardName)))
			{
				CandidateCards.Add(Card);
			}
		}
	}

	int32 FirstValidCardIndex = INDEX_NONE;
	for (int32 Index = 0; Index < CandidateCards.Num(); ++Index)
	{
		UUserWidget* CardWidget = CandidateCards[Index];
		if (!CardWidget)
		{
			continue;
		}

		FMiniGameCardBinding Binding;
		Binding.CardWidget = CardWidget;

		FStrProperty* LevelMapProp = FindFProperty<FStrProperty>(CardWidget->GetClass(), TEXT("LevelMapPath"));
		if (LevelMapProp)
		{
			Binding.LevelMapPath = LevelMapProp->GetPropertyValue_InContainer(CardWidget).TrimStartAndEnd();
		}
		if (CardWidget->GetFName() == TEXT("Card_MiniGame03"))
		{
			const FRatRaceMiniGameDef* TugOfWar = RatRaceMiniGames::FindById(RatRaceMiniGames::GetCatalog(), RatRaceMiniGames::TugOfWarId());
			if (TugOfWar && TugOfWar->bEnabled && UCoopGameInstance::IsValidMapPackagePath(TugOfWar->MapPath))
			{
				Binding.LevelMapPath = TugOfWar->MapPath;
				if (LevelMapProp)
				{
					LevelMapProp->SetPropertyValue_InContainer(CardWidget, Binding.LevelMapPath);
				}
			}
		}

		Binding.DisplayTitle = RatRaceLobbyUI::DeriveCardTitle(CardWidget, Binding.LevelMapPath, Index);
		FText KnownTitle;
		FText KnownRules;
		if (RatRaceLobbyUI::ResolveKnownMiniGameInfo(Binding.LevelMapPath, KnownTitle, KnownRules))
		{
			Binding.DisplayTitle = KnownTitle;
			Binding.RulesSummary = KnownRules;
		}

		if (CardWidget->WidgetTree)
		{
			Binding.CardTitleText = Cast<UTextBlock>(CardWidget->WidgetTree->FindWidget(TEXT("CardTitle")));
			if (UTextBlock* TitleBlock = Binding.CardTitleText.Get())
			{
				if (!Binding.LevelMapPath.IsEmpty())
				{
					TitleBlock->SetText(Binding.DisplayTitle);
				}
			}

			Binding.CardButton = Cast<UButton>(CardWidget->WidgetTree->FindWidget(TEXT("CardButton")));
			if (UButton* Button = Binding.CardButton.Get())
			{
				Button->SetIsEnabled(!Binding.LevelMapPath.IsEmpty());
				// Replace raw immediate OpenLevel with lobby selection so match start respects lobby readiness.
				Button->OnClicked.Clear();
				URatRaceLobbyActionRelay* Relay = CreateRelay(ERatRaceLobbyButtonAction::SelectMiniGameCard, MiniGameCards.Num());
				Button->OnClicked.AddDynamic(Relay, &URatRaceLobbyActionRelay::HandleClicked);
			}
		}

		if (FirstValidCardIndex == INDEX_NONE && !Binding.LevelMapPath.IsEmpty())
		{
			FirstValidCardIndex = MiniGameCards.Num();
		}

		MiniGameCards.Add(MoveTemp(Binding));
	}

	if (FirstValidCardIndex != INDEX_NONE)
	{
		SelectMiniGameCard(FirstValidCardIndex);
	}
}

void URatRaceLobbySubsystem::BuildLobbyPanel()
{
	UUserWidget* Menu = MainMenuWidget.Get();
	UCanvasPanel* PageCanvas = PageLevelsCanvas.Get();
	if (!Menu || !Menu->WidgetTree || !PageCanvas)
	{
		return;
	}

	if (UBorder* ExistingPanel = Cast<UBorder>(Menu->WidgetTree->FindWidget(TEXT("RatRaceLobbyPanel"))))
	{
		UWidgetTree* Tree = Menu->WidgetTree;
		LobbyPanelRoot = ExistingPanel;
		LobbyHeaderText = Cast<UTextBlock>(Tree->FindWidget(TEXT("Text_LobbyHeader")));
		SelectedMiniGameText = Cast<UTextBlock>(Tree->FindWidget(TEXT("Text_SelectedMiniGame")));
		SelectedMiniGameRulesText = Cast<UTextBlock>(Tree->FindWidget(TEXT("Text_SelectedMiniGameRules")));
		LobbyStatusText = Cast<UTextBlock>(Tree->FindWidget(TEXT("Text_LobbyStatus")));
		JoinPlayerButton = Cast<UButton>(Tree->FindWidget(TEXT("Btn_LobbyJoinPlayer")));
		JoinPlayerButtonLabel = Cast<UTextBlock>(Tree->FindWidget(TEXT("Label_LobbyJoinPlayer")));
		StartMatchButton = Cast<UButton>(Tree->FindWidget(TEXT("Btn_LobbyStartMatch")));
		StartMatchButtonLabel = Cast<UTextBlock>(Tree->FindWidget(TEXT("Label_LobbyStartMatch")));
		RandomMatchButton = Cast<UButton>(Tree->FindWidget(TEXT("Btn_LobbyRandomMatch")));
		RandomMatchButtonLabel = Cast<UTextBlock>(Tree->FindWidget(TEXT("Label_LobbyRandomMatch")));

		if (UButton* JoinBtn = JoinPlayerButton.Get())
		{
			JoinBtn->OnClicked.Clear();
			URatRaceLobbyActionRelay* JoinRelay = CreateRelay(ERatRaceLobbyButtonAction::JoinNextPlayer, INDEX_NONE);
			JoinBtn->OnClicked.AddDynamic(JoinRelay, &URatRaceLobbyActionRelay::HandleClicked);
		}

		if (UButton* StartBtn = StartMatchButton.Get())
		{
			StartBtn->OnClicked.Clear();
			URatRaceLobbyActionRelay* StartRelay = CreateRelay(ERatRaceLobbyButtonAction::StartMatch, INDEX_NONE);
			StartBtn->OnClicked.AddDynamic(StartRelay, &URatRaceLobbyActionRelay::HandleClicked);
		}

		if (UButton* RandomBtn = RandomMatchButton.Get())
		{
			RandomBtn->OnClicked.Clear();
			URatRaceLobbyActionRelay* RandomRelay = CreateRelay(ERatRaceLobbyButtonAction::SelectRandomMatch, INDEX_NONE);
			RandomBtn->OnClicked.AddDynamic(RandomRelay, &URatRaceLobbyActionRelay::HandleClicked);
		}

		LobbySlots.Reset();
		LobbySlots.Reserve(RatRaceLobbyUI::MaxLobbySlots);
		for (int32 SlotIndex = 0; SlotIndex < RatRaceLobbyUI::MaxLobbySlots; ++SlotIndex)
		{
			FLobbySlotWidgets SlotWidgets;
			SlotWidgets.CardBorder = Cast<UBorder>(Tree->FindWidget(*FString::Printf(TEXT("LobbySlotBorder_%d"), SlotIndex)));
			SlotWidgets.ColorSwatch = Cast<UBorder>(Tree->FindWidget(*FString::Printf(TEXT("LobbySlotColor_%d"), SlotIndex)));
			SlotWidgets.PlayerNameText = Cast<UTextBlock>(Tree->FindWidget(*FString::Printf(TEXT("Text_LobbyPlayerName_%d"), SlotIndex)));
			SlotWidgets.DeviceText = Cast<UTextBlock>(Tree->FindWidget(*FString::Printf(TEXT("Text_LobbyPlayerDevice_%d"), SlotIndex)));
			SlotWidgets.StatusText = Cast<UTextBlock>(Tree->FindWidget(*FString::Printf(TEXT("Text_LobbyPlayerStatus_%d"), SlotIndex)));
			SlotWidgets.ReadyButton = Cast<UButton>(Tree->FindWidget(*FString::Printf(TEXT("Btn_LobbyReady_%d"), SlotIndex)));
			SlotWidgets.ReadyButtonLabel = Cast<UTextBlock>(Tree->FindWidget(*FString::Printf(TEXT("Label_LobbyReady_%d"), SlotIndex)));
			SlotWidgets.LeaveButton = Cast<UButton>(Tree->FindWidget(*FString::Printf(TEXT("Btn_LobbyLeave_%d"), SlotIndex)));

			if (UButton* ReadyBtn = SlotWidgets.ReadyButton.Get())
			{
				ReadyBtn->OnClicked.Clear();
				URatRaceLobbyActionRelay* ReadyRelay = CreateRelay(ERatRaceLobbyButtonAction::TogglePlayerReady, SlotIndex);
				ReadyBtn->OnClicked.AddDynamic(ReadyRelay, &URatRaceLobbyActionRelay::HandleClicked);
			}

			if (UButton* LeaveBtn = SlotWidgets.LeaveButton.Get())
			{
				LeaveBtn->OnClicked.Clear();
				URatRaceLobbyActionRelay* LeaveRelay = CreateRelay(ERatRaceLobbyButtonAction::LeavePlayer, SlotIndex);
				LeaveBtn->OnClicked.AddDynamic(LeaveRelay, &URatRaceLobbyActionRelay::HandleClicked);
			}

			LobbySlots.Add(MoveTemp(SlotWidgets));
		}

		return;
	}

	// Sample styling from the existing authored WBP_MainMenu widgets so palette & fonts stay consistent.
	FButtonStyle AuthoredButtonStyle;
	bool bHasAuthoredButtonStyle = false;
	if (UButton* SampleBtn = BackLevelsButton.IsValid() ? BackLevelsButton.Get() : OpenLevelsButton.Get())
	{
		AuthoredButtonStyle = SampleBtn->GetStyle();
		bHasAuthoredButtonStyle = true;
	}

	FSlateFontInfo TitleFont = FCoreStyle::GetDefaultFontStyle("Bold", 18);
	if (const UTextBlock* LevelsTitle = Cast<UTextBlock>(Menu->WidgetTree->FindWidget(TEXT("LevelsTitle"))))
	{
		TitleFont = LevelsTitle->GetFont();
		TitleFont.Size = FMath::Clamp(TitleFont.Size * 0.55f, 16.f, 22.f);
	}

	FSlateFontInfo ButtonFont = FCoreStyle::GetDefaultFontStyle("Bold", 13);
	if (const UTextBlock* BackLabel = Cast<UTextBlock>(Menu->WidgetTree->FindWidget(TEXT("Label_Back_Levels"))))
	{
		ButtonFont = BackLabel->GetFont();
		ButtonFont.Size = FMath::Clamp(ButtonFont.Size * 0.72f, 12.f, 15.f);
	}
	else if (const UTextBlock* PlayLabel = Cast<UTextBlock>(Menu->WidgetTree->FindWidget(TEXT("Label_Btn_OpenLevels"))))
	{
		ButtonFont = PlayLabel->GetFont();
		ButtonFont.Size = FMath::Clamp(ButtonFont.Size * 0.68f, 12.f, 15.f);
	}

	FSlateFontInfo SlotNameFont = ButtonFont;
	SlotNameFont.Size = FMath::Clamp(ButtonFont.Size + 2.f, 14.f, 17.f);

	FSlateFontInfo BodyFont = ButtonFont;
	BodyFont.Size = FMath::Clamp(ButtonFont.Size - 1.f, 11.f, 13.f);

	FSlateFontInfo StatusFont = ButtonFont;
	StatusFont.Size = FMath::Clamp(ButtonFont.Size, 12.f, 14.f);

	// Detect whether Btn_Back_Levels sits near the bottom of Page_Levels so the lobby never overlaps it.
	bool bBackButtonAtBottom = false;
	if (UButton* BackBtn = BackLevelsButton.Get())
	{
		if (const UCanvasPanelSlot* BackSlot = Cast<UCanvasPanelSlot>(BackBtn->Slot))
		{
			const FAnchors Anchors = BackSlot->GetAnchors();
			const FMargin Offsets = BackSlot->GetOffsets();
			bBackButtonAtBottom = (Anchors.Minimum.Y >= 0.65f) || (Anchors.Minimum.Y < 0.1f && Offsets.Top >= 600.f);
		}
	}

	const float ScrollTop = bBackButtonAtBottom ? 0.14f : 0.16f;
	const float ScrollBottom = bBackButtonAtBottom ? 0.49f : 0.53f;
	const float LobbyTop = bBackButtonAtBottom ? 0.51f : 0.55f;
	const float LobbyBottom = bBackButtonAtBottom ? 0.87f : 0.95f;

	if (UScrollBox* Scroll = LevelScrollBox.Get())
	{
		if (UCanvasPanelSlot* ScrollSlot = Cast<UCanvasPanelSlot>(Scroll->Slot))
		{
			ScrollSlot->SetAnchors(FAnchors(0.05f, ScrollTop, 0.95f, ScrollBottom));
			ScrollSlot->SetOffsets(FMargin(0.f, 0.f, 0.f, 0.f));
			ScrollSlot->SetAlignment(FVector2D(0.f, 0.f));
			ScrollSlot->SetAutoSize(false);
		}
	}

	UWidgetTree* Tree = Menu->WidgetTree;
	UBorder* PanelRoot = Tree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("RatRaceLobbyPanel"));
	PanelRoot->SetBrushColor(RatRaceLobbyUI::PanelBackgroundColor);
	PanelRoot->SetPadding(FMargin(20.f, 14.f, 20.f, 14.f));

	if (UCanvasPanelSlot* PanelSlot = PageCanvas->AddChildToCanvas(PanelRoot))
	{
		PanelSlot->SetAnchors(FAnchors(0.05f, LobbyTop, 0.95f, LobbyBottom));
		PanelSlot->SetOffsets(FMargin(0.f, 0.f, 0.f, 0.f));
		PanelSlot->SetAlignment(FVector2D(0.f, 0.f));
		PanelSlot->SetAutoSize(false);
		PanelSlot->SetZOrder(5);
	}
	LobbyPanelRoot = PanelRoot;

	UVerticalBox* RootVBox = Tree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("LobbyRootVBox"));
	PanelRoot->SetContent(RootVBox);

	// Header row: Lobby title + selected mini-game.
	UHorizontalBox* HeaderRow = Tree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("LobbyHeaderRow"));
	if (UVerticalBoxSlot* HeaderSlot = RootVBox->AddChildToVerticalBox(HeaderRow))
	{
		HeaderSlot->SetPadding(FMargin(0.f, 0.f, 0.f, 10.f));
		HeaderSlot->SetSize(FSlateChildSize(ESlateSizeRule::Automatic));
	}

	UTextBlock* HeaderText = Tree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("Text_LobbyHeader"));
	HeaderText->SetFont(TitleFont);
	HeaderText->SetColorAndOpacity(FSlateColor(RatRaceLobbyUI::PrimaryTextColor));
	if (UHorizontalBoxSlot* HSlot = HeaderRow->AddChildToHorizontalBox(HeaderText))
	{
		HSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		HSlot->SetHorizontalAlignment(HAlign_Left);
		HSlot->SetVerticalAlignment(VAlign_Center);
	}
	LobbyHeaderText = HeaderText;

	UButton* RandomBtn = Tree->ConstructWidget<UButton>(UButton::StaticClass(), TEXT("Btn_LobbyRandomMatch"));
	if (bHasAuthoredButtonStyle)
	{
		RandomBtn->SetStyle(AuthoredButtonStyle);
	}
	RandomBtn->SetBackgroundColor(RatRaceLobbyUI::ActionButtonTint);
	URatRaceLobbyActionRelay* RandomRelay = CreateRelay(ERatRaceLobbyButtonAction::SelectRandomMatch, INDEX_NONE);
	RandomBtn->OnClicked.AddDynamic(RandomRelay, &URatRaceLobbyActionRelay::HandleClicked);

	UTextBlock* RandomLabel = Tree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("Label_LobbyRandomMatch"));
	RandomLabel->SetFont(ButtonFont);
	RandomLabel->SetColorAndOpacity(FSlateColor(RatRaceLobbyUI::PrimaryTextColor));
	RandomLabel->SetText(FText::FromString(TEXT("Random Match (M)")));
	RandomBtn->SetContent(RandomLabel);
	if (UHorizontalBoxSlot* RandomSlot = HeaderRow->AddChildToHorizontalBox(RandomBtn))
	{
		RandomSlot->SetSize(FSlateChildSize(ESlateSizeRule::Automatic));
		RandomSlot->SetVerticalAlignment(VAlign_Center);
		RandomSlot->SetPadding(FMargin(0.f, 0.f, 14.f, 0.f));
	}
	RandomMatchButton = RandomBtn;
	RandomMatchButtonLabel = RandomLabel;

	UTextBlock* SelectedText = Tree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("Text_SelectedMiniGame"));
	SelectedText->SetFont(TitleFont);
	SelectedText->SetColorAndOpacity(FSlateColor(RatRaceLobbyUI::AccentGoldColor));
	if (UHorizontalBoxSlot* SSlot = HeaderRow->AddChildToHorizontalBox(SelectedText))
	{
		SSlot->SetSize(FSlateChildSize(ESlateSizeRule::Automatic));
		SSlot->SetHorizontalAlignment(HAlign_Right);
		SSlot->SetVerticalAlignment(VAlign_Center);
	}
	SelectedMiniGameText = SelectedText;

	UTextBlock* RulesText = Tree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("Text_SelectedMiniGameRules"));
	RulesText->SetFont(BodyFont);
	RulesText->SetColorAndOpacity(FSlateColor(RatRaceLobbyUI::MutedTextColor));
	RulesText->SetAutoWrapText(true);
	if (UVerticalBoxSlot* RulesSlot = RootVBox->AddChildToVerticalBox(RulesText))
	{
		RulesSlot->SetPadding(FMargin(0.f, 0.f, 0.f, 8.f));
		RulesSlot->SetSize(FSlateChildSize(ESlateSizeRule::Automatic));
	}
	SelectedMiniGameRulesText = RulesText;

	// Player slots row (4 slots side-by-side).
	UHorizontalBox* SlotsRow = Tree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("LobbySlotsRow"));
	if (UVerticalBoxSlot* SlotsRowSlot = RootVBox->AddChildToVerticalBox(SlotsRow))
	{
		SlotsRowSlot->SetPadding(FMargin(0.f, 0.f, 0.f, 12.f));
		SlotsRowSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	}

	LobbySlots.Reset();
	LobbySlots.Reserve(RatRaceLobbyUI::MaxLobbySlots);

	for (int32 SlotIndex = 0; SlotIndex < RatRaceLobbyUI::MaxLobbySlots; ++SlotIndex)
	{
		FLobbySlotWidgets SlotWidgets;

		UBorder* CardBorder = Tree->ConstructWidget<UBorder>(
			UBorder::StaticClass(),
			*FString::Printf(TEXT("LobbySlotBorder_%d"), SlotIndex));
		CardBorder->SetBrushColor(RatRaceLobbyUI::SlotEmptyBgColor);
		CardBorder->SetPadding(FMargin(10.f, 8.f, 10.f, 8.f));

		if (UHorizontalBoxSlot* CardSlot = SlotsRow->AddChildToHorizontalBox(CardBorder))
		{
			CardSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
			const float LeftPad = SlotIndex == 0 ? 0.f : 6.f;
			const float RightPad = SlotIndex == (RatRaceLobbyUI::MaxLobbySlots - 1) ? 0.f : 6.f;
			CardSlot->SetPadding(FMargin(LeftPad, 0.f, RightPad, 0.f));
		}

		UHorizontalBox* CardContentHBox = Tree->ConstructWidget<UHorizontalBox>(
			UHorizontalBox::StaticClass(),
			*FString::Printf(TEXT("LobbySlotHBox_%d"), SlotIndex));
		CardBorder->SetContent(CardContentHBox);

		USizeBox* SwatchSizeBox = Tree->ConstructWidget<USizeBox>(
			USizeBox::StaticClass(),
			*FString::Printf(TEXT("LobbySlotSwatchBox_%d"), SlotIndex));
		SwatchSizeBox->SetWidthOverride(12.f);
		if (UHorizontalBoxSlot* SwatchBoxSlot = CardContentHBox->AddChildToHorizontalBox(SwatchSizeBox))
		{
			SwatchBoxSlot->SetPadding(FMargin(0.f, 0.f, 10.f, 0.f));
			SwatchBoxSlot->SetVerticalAlignment(VAlign_Fill);
		}

		UBorder* SwatchBorder = Tree->ConstructWidget<UBorder>(
			UBorder::StaticClass(),
			*FString::Printf(TEXT("LobbySlotColor_%d"), SlotIndex));
		SwatchBorder->SetBrushColor(UCoopGameInstance::GetDefaultPlayerColor(SlotIndex));
		SwatchSizeBox->SetContent(SwatchBorder);

		UVerticalBox* InfoVBox = Tree->ConstructWidget<UVerticalBox>(
			UVerticalBox::StaticClass(),
			*FString::Printf(TEXT("LobbySlotInfo_%d"), SlotIndex));
		if (UHorizontalBoxSlot* InfoSlot = CardContentHBox->AddChildToHorizontalBox(InfoVBox))
		{
			InfoSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
			InfoSlot->SetVerticalAlignment(VAlign_Center);
		}

		UTextBlock* NameText = Tree->ConstructWidget<UTextBlock>(
			UTextBlock::StaticClass(),
			*FString::Printf(TEXT("Text_LobbyPlayerName_%d"), SlotIndex));
		NameText->SetFont(SlotNameFont);
		NameText->SetColorAndOpacity(FSlateColor(RatRaceLobbyUI::PrimaryTextColor));
		if (UVerticalBoxSlot* NameSlot = InfoVBox->AddChildToVerticalBox(NameText))
		{
			NameSlot->SetPadding(FMargin(0.f, 0.f, 0.f, 2.f));
		}

		UTextBlock* DeviceText = Tree->ConstructWidget<UTextBlock>(
			UTextBlock::StaticClass(),
			*FString::Printf(TEXT("Text_LobbyPlayerDevice_%d"), SlotIndex));
		DeviceText->SetFont(BodyFont);
		DeviceText->SetColorAndOpacity(FSlateColor(RatRaceLobbyUI::MutedTextColor));
		if (UVerticalBoxSlot* DevSlot = InfoVBox->AddChildToVerticalBox(DeviceText))
		{
			DevSlot->SetPadding(FMargin(0.f, 0.f, 0.f, 4.f));
		}

		UTextBlock* StatusText = Tree->ConstructWidget<UTextBlock>(
			UTextBlock::StaticClass(),
			*FString::Printf(TEXT("Text_LobbyPlayerStatus_%d"), SlotIndex));
		StatusText->SetFont(StatusFont);
		StatusText->SetColorAndOpacity(FSlateColor(RatRaceLobbyUI::WaitingStatusColor));
		if (UVerticalBoxSlot* StatSlot = InfoVBox->AddChildToVerticalBox(StatusText))
		{
			StatSlot->SetPadding(FMargin(0.f, 0.f, 0.f, 8.f));
		}

		UHorizontalBox* SlotButtonsRow = Tree->ConstructWidget<UHorizontalBox>(
			UHorizontalBox::StaticClass(),
			*FString::Printf(TEXT("LobbySlotActions_%d"), SlotIndex));
		InfoVBox->AddChildToVerticalBox(SlotButtonsRow);

		UButton* ReadyBtn = Tree->ConstructWidget<UButton>(
			UButton::StaticClass(),
			*FString::Printf(TEXT("Btn_LobbyReady_%d"), SlotIndex));
		if (bHasAuthoredButtonStyle)
		{
			ReadyBtn->SetStyle(AuthoredButtonStyle);
		}
		ReadyBtn->SetBackgroundColor(RatRaceLobbyUI::ActionButtonTint);
		URatRaceLobbyActionRelay* ReadyRelay = CreateRelay(ERatRaceLobbyButtonAction::TogglePlayerReady, SlotIndex);
		ReadyBtn->OnClicked.AddDynamic(ReadyRelay, &URatRaceLobbyActionRelay::HandleClicked);

		UTextBlock* ReadyLabel = Tree->ConstructWidget<UTextBlock>(
			UTextBlock::StaticClass(),
			*FString::Printf(TEXT("Label_LobbyReady_%d"), SlotIndex));
		ReadyLabel->SetFont(ButtonFont);
		ReadyLabel->SetColorAndOpacity(FSlateColor(RatRaceLobbyUI::PrimaryTextColor));
		ReadyLabel->SetText(FText::FromString(TEXT("Ready")));
		ReadyBtn->SetContent(ReadyLabel);

		if (UHorizontalBoxSlot* ReadySlot = SlotButtonsRow->AddChildToHorizontalBox(ReadyBtn))
		{
			ReadySlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
			ReadySlot->SetPadding(FMargin(0.f, 0.f, SlotIndex > 0 ? 6.f : 0.f, 0.f));
		}

		UButton* LeaveBtn = nullptr;
		if (SlotIndex > 0)
		{
			LeaveBtn = Tree->ConstructWidget<UButton>(
				UButton::StaticClass(),
				*FString::Printf(TEXT("Btn_LobbyLeave_%d"), SlotIndex));
			if (bHasAuthoredButtonStyle)
			{
				LeaveBtn->SetStyle(AuthoredButtonStyle);
			}
			LeaveBtn->SetBackgroundColor(RatRaceLobbyUI::LeaveButtonTint);
			URatRaceLobbyActionRelay* LeaveRelay = CreateRelay(ERatRaceLobbyButtonAction::LeavePlayer, SlotIndex);
			LeaveBtn->OnClicked.AddDynamic(LeaveRelay, &URatRaceLobbyActionRelay::HandleClicked);

			UTextBlock* LeaveLabel = Tree->ConstructWidget<UTextBlock>(
				UTextBlock::StaticClass(),
				*FString::Printf(TEXT("Label_LobbyLeave_%d"), SlotIndex));
			LeaveLabel->SetFont(ButtonFont);
			LeaveLabel->SetColorAndOpacity(FSlateColor(RatRaceLobbyUI::PrimaryTextColor));
			LeaveLabel->SetText(FText::FromString(TEXT("Leave")));
			LeaveBtn->SetContent(LeaveLabel);

			if (UHorizontalBoxSlot* LeaveSlot = SlotButtonsRow->AddChildToHorizontalBox(LeaveBtn))
			{
				LeaveSlot->SetSize(FSlateChildSize(ESlateSizeRule::Automatic));
			}
		}

		SlotWidgets.CardBorder = CardBorder;
		SlotWidgets.ColorSwatch = SwatchBorder;
		SlotWidgets.PlayerNameText = NameText;
		SlotWidgets.DeviceText = DeviceText;
		SlotWidgets.StatusText = StatusText;
		SlotWidgets.ReadyButton = ReadyBtn;
		SlotWidgets.ReadyButtonLabel = ReadyLabel;
		SlotWidgets.LeaveButton = LeaveBtn;
		LobbySlots.Add(MoveTemp(SlotWidgets));
	}

	// Bottom action & status row: Join button | Status + Controls Hint | Start Match button.
	UHorizontalBox* FooterRow = Tree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("LobbyFooterRow"));
	if (UVerticalBoxSlot* FooterSlot = RootVBox->AddChildToVerticalBox(FooterRow))
	{
		FooterSlot->SetSize(FSlateChildSize(ESlateSizeRule::Automatic));
	}

	UButton* JoinBtn = Tree->ConstructWidget<UButton>(UButton::StaticClass(), TEXT("Btn_LobbyJoinPlayer"));
	if (bHasAuthoredButtonStyle)
	{
		JoinBtn->SetStyle(AuthoredButtonStyle);
	}
	JoinBtn->SetBackgroundColor(RatRaceLobbyUI::ActionButtonTint);
	URatRaceLobbyActionRelay* JoinRelay = CreateRelay(ERatRaceLobbyButtonAction::JoinNextPlayer, INDEX_NONE);
	JoinBtn->OnClicked.AddDynamic(JoinRelay, &URatRaceLobbyActionRelay::HandleClicked);

	UTextBlock* JoinLabel = Tree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("Label_LobbyJoinPlayer"));
	JoinLabel->SetFont(ButtonFont);
	JoinLabel->SetColorAndOpacity(FSlateColor(RatRaceLobbyUI::PrimaryTextColor));
	JoinLabel->SetText(FText::FromString(TEXT("+ Join Player (J)")));
	JoinBtn->SetContent(JoinLabel);
	if (UHorizontalBoxSlot* JoinSlot = FooterRow->AddChildToHorizontalBox(JoinBtn))
	{
		JoinSlot->SetSize(FSlateChildSize(ESlateSizeRule::Automatic));
		JoinSlot->SetVerticalAlignment(VAlign_Center);
		JoinSlot->SetPadding(FMargin(0.f, 0.f, 16.f, 0.f));
	}
	JoinPlayerButton = JoinBtn;
	JoinPlayerButtonLabel = JoinLabel;

	UVerticalBox* StatusVBox = Tree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("LobbyStatusVBox"));
	if (UHorizontalBoxSlot* StatusBoxSlot = FooterRow->AddChildToHorizontalBox(StatusVBox))
	{
		StatusBoxSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		StatusBoxSlot->SetVerticalAlignment(VAlign_Center);
		StatusBoxSlot->SetPadding(FMargin(8.f, 0.f, 16.f, 0.f));
	}

	UTextBlock* StatusBlock = Tree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("Text_LobbyStatus"));
	StatusBlock->SetFont(StatusFont);
	StatusBlock->SetColorAndOpacity(FSlateColor(RatRaceLobbyUI::AccentGoldColor));
	StatusBlock->SetJustification(ETextJustify::Center);
	StatusVBox->AddChildToVerticalBox(StatusBlock);
	LobbyStatusText = StatusBlock;

	UTextBlock* ControlsHintBlock = Tree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("Text_LobbyControlsHint"));
	ControlsHintBlock->SetFont(BodyFont);
	ControlsHintBlock->SetColorAndOpacity(FSlateColor(RatRaceLobbyUI::MutedTextColor));
	ControlsHintBlock->SetJustification(ETextJustify::Center);
	ControlsHintBlock->SetText(FText::FromString(
		TEXT("Keyboard: [J] Join | [1-4] Ready | [M] Random Match | [Backspace] Leave | [Esc] Back   |   Gamepad: [A] Join [Y] Ready [B] Cancel/Leave [Start] Play")));
	if (UVerticalBoxSlot* HintSlot = StatusVBox->AddChildToVerticalBox(ControlsHintBlock))
	{
		HintSlot->SetPadding(FMargin(0.f, 2.f, 0.f, 0.f));
	}

	UButton* StartBtn = Tree->ConstructWidget<UButton>(UButton::StaticClass(), TEXT("Btn_LobbyStartMatch"));
	if (bHasAuthoredButtonStyle)
	{
		StartBtn->SetStyle(AuthoredButtonStyle);
	}
	StartBtn->SetBackgroundColor(RatRaceLobbyUI::StartDisabledTint);
	URatRaceLobbyActionRelay* StartRelay = CreateRelay(ERatRaceLobbyButtonAction::StartMatch, INDEX_NONE);
	StartBtn->OnClicked.AddDynamic(StartRelay, &URatRaceLobbyActionRelay::HandleClicked);

	UTextBlock* StartLabel = Tree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("Label_LobbyStartMatch"));
	StartLabel->SetFont(SlotNameFont);
	StartLabel->SetColorAndOpacity(FSlateColor(RatRaceLobbyUI::PrimaryTextColor));
	StartLabel->SetText(FText::FromString(TEXT("START MATCH")));
	StartBtn->SetContent(StartLabel);
	if (UHorizontalBoxSlot* StartSlot = FooterRow->AddChildToHorizontalBox(StartBtn))
	{
		StartSlot->SetSize(FSlateChildSize(ESlateSizeRule::Automatic));
		StartSlot->SetVerticalAlignment(VAlign_Center);
	}
	StartMatchButton = StartBtn;
	StartMatchButtonLabel = StartLabel;
}

void URatRaceLobbySubsystem::RefreshLobbyUI()
{
	UCoopGameInstance* CoopGI = GetCoopGameInstance();
	const int32 JoinedCount = CoopGI ? CoopGI->GetJoinedPlayerCount() : 0;
	const int32 MaxPlayers = CoopGI ? FMath::Clamp(CoopGI->MaxPlayers, 2, RatRaceLobbyUI::MaxLobbySlots) : RatRaceLobbyUI::MaxLobbySlots;
	const bool bCanLaunch = CoopGI && CoopGI->CanLaunchSelectedMiniGame();

	if (UTextBlock* Header = LobbyHeaderText.Get())
	{
		Header->SetText(FText::FromString(FString::Printf(
			TEXT("LOCAL LOBBY  (%d / %d Players)"),
			JoinedCount,
			MaxPlayers)));
	}

	const bool bRandomMatchSelected = CoopGI && CoopGI->IsRandomMatchModeSelected();

	if (UTextBlock* SelectedText = SelectedMiniGameText.Get())
	{
		if (bRandomMatchSelected)
		{
			SelectedText->SetText(FText::FromString(FString::Printf(
				TEXT("Mode: Random Match (%d Rounds)"),
				FMath::Max(1, CoopGI->RandomMatchRounds))));
		}
		else if (CoopGI && CoopGI->HasValidSelectedMiniGame())
		{
			SelectedText->SetText(FText::FromString(FString::Printf(
				TEXT("Mini-Game: %s"),
				*CoopGI->GetSelectedMiniGameTitle().ToString())));
		}
		else
		{
			SelectedText->SetText(FText::FromString(TEXT("Mini-Game: None selected")));
		}
	}

	if (UTextBlock* RulesBlock = SelectedMiniGameRulesText.Get())
	{
		FText RulesToShow;
		if (bRandomMatchSelected)
		{
			RulesToShow = FText::FromString(TEXT("Rules: Draw a random mini-game each round. Each available game plays once before repeats. Scores carry across all rounds."));
		}
		else if (MiniGameCards.IsValidIndex(SelectedCardIndex) && !MiniGameCards[SelectedCardIndex].RulesSummary.IsEmpty())
		{
			RulesToShow = MiniGameCards[SelectedCardIndex].RulesSummary;
		}
		else if (CoopGI && CoopGI->HasValidSelectedMiniGame())
		{
			FText KnownTitle;
			RatRaceLobbyUI::ResolveKnownMiniGameInfo(CoopGI->GetSelectedLevelMapPath(), KnownTitle, RulesToShow);
		}
		RulesBlock->SetText(RulesToShow);
		RulesBlock->SetVisibility(RulesToShow.IsEmpty() ? ESlateVisibility::Collapsed : ESlateVisibility::Visible);
	}

	if (UButton* RandomBtn = RandomMatchButton.Get())
	{
		RandomBtn->SetBackgroundColor(bRandomMatchSelected ? RatRaceLobbyUI::StartEnabledTint : RatRaceLobbyUI::ActionButtonTint);
	}
	if (UTextBlock* RandomLabel = RandomMatchButtonLabel.Get())
	{
		RandomLabel->SetText(FText::FromString(bRandomMatchSelected ? TEXT("Random Match: ON (M)") : TEXT("Random Match (M)")));
	}

	for (int32 SlotIndex = 0; SlotIndex < LobbySlots.Num(); ++SlotIndex)
	{
		const FLobbySlotWidgets& Slot = LobbySlots[SlotIndex];
		const bool bJoined = SlotIndex < JoinedCount;
		const bool bReady = bJoined && CoopGI && CoopGI->IsPlayerReady(SlotIndex);

		if (UBorder* CardBorder = Slot.CardBorder.Get())
		{
			const FLinearColor BgColor = !bJoined
				? RatRaceLobbyUI::SlotEmptyBgColor
				: (bReady ? RatRaceLobbyUI::SlotReadyBgColor : RatRaceLobbyUI::SlotJoinedBgColor);
			CardBorder->SetBrushColor(BgColor);
		}

		if (UBorder* Swatch = Slot.ColorSwatch.Get())
		{
			FLinearColor Color = UCoopGameInstance::GetDefaultPlayerColor(SlotIndex);
			Color.A = bJoined ? 1.0f : 0.25f;
			Swatch->SetBrushColor(Color);
		}

		if (UTextBlock* NameText = Slot.PlayerNameText.Get())
		{
			const FString Label = SlotIndex == 0
				? TEXT("Player 1 (Host)")
				: FString::Printf(TEXT("Player %d"), SlotIndex + 1);
			NameText->SetText(FText::FromString(Label));
			NameText->SetColorAndOpacity(FSlateColor(bJoined ? RatRaceLobbyUI::PrimaryTextColor : RatRaceLobbyUI::MutedTextColor));
		}

		if (UTextBlock* DeviceText = Slot.DeviceText.Get())
		{
			if (!bJoined)
			{
				DeviceText->SetText(FText::FromString(TEXT("Open Slot")));
			}
			else if (SlotIndex == 0)
			{
				DeviceText->SetText(FText::FromString(TEXT("Keyboard / Gamepad 1")));
			}
			else
			{
				const int32 ControllerId = CoopGI ? CoopGI->GetPlayerControllerId(SlotIndex) : SlotIndex;
				DeviceText->SetText(FText::FromString(FString::Printf(TEXT("Local Slot %d (Pad %d)"), SlotIndex + 1, ControllerId + 1)));
			}
		}

		if (UTextBlock* StatusText = Slot.StatusText.Get())
		{
			if (!bJoined)
			{
				StatusText->SetText(FText::FromString(TEXT("Press Join / A")));
				StatusText->SetColorAndOpacity(FSlateColor(RatRaceLobbyUI::MutedTextColor));
			}
			else if (bReady)
			{
				StatusText->SetText(FText::FromString(TEXT("READY")));
				StatusText->SetColorAndOpacity(FSlateColor(RatRaceLobbyUI::ReadyStatusColor));
			}
			else
			{
				StatusText->SetText(FText::FromString(TEXT("NOT READY")));
				StatusText->SetColorAndOpacity(FSlateColor(RatRaceLobbyUI::WaitingStatusColor));
			}
		}

		if (UButton* ReadyBtn = Slot.ReadyButton.Get())
		{
			ReadyBtn->SetVisibility(bJoined ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
			ReadyBtn->SetIsEnabled(bJoined);
		}

		if (UTextBlock* ReadyLabel = Slot.ReadyButtonLabel.Get())
		{
			ReadyLabel->SetText(FText::FromString(bReady ? TEXT("Cancel") : TEXT("Ready")));
		}

		if (UButton* LeaveBtn = Slot.LeaveButton.Get())
		{
			const bool bCanLeave = CoopGI && CoopGI->CanPlayerLeave(SlotIndex);
			LeaveBtn->SetVisibility(bCanLeave ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
			LeaveBtn->SetIsEnabled(bCanLeave);
		}
	}

	if (UButton* JoinBtn = JoinPlayerButton.Get())
	{
		const bool bCanJoinMore = JoinedCount < MaxPlayers;
		JoinBtn->SetIsEnabled(bCanJoinMore);
		if (UTextBlock* JoinLabel = JoinPlayerButtonLabel.Get())
		{
			JoinLabel->SetText(FText::FromString(bCanJoinMore ? TEXT("+ Join Player (J)") : TEXT("Lobby Full (4/4)")));
		}
	}

	if (UButton* StartBtn = StartMatchButton.Get())
	{
		StartBtn->SetIsEnabled(bCanLaunch);
		StartBtn->SetBackgroundColor(bCanLaunch ? RatRaceLobbyUI::StartEnabledTint : RatRaceLobbyUI::StartDisabledTint);
	}
	if (UTextBlock* StartLabel = StartMatchButtonLabel.Get())
	{
		StartLabel->SetText(FText::FromString(bRandomMatchSelected ? TEXT("START RANDOM MATCH") : TEXT("START MATCH")));
	}

	if (UTextBlock* StatusText = LobbyStatusText.Get())
	{
		if (!TransientNoticeText.IsEmpty())
		{
			StatusText->SetText(TransientNoticeText);
			StatusText->SetColorAndOpacity(FSlateColor(RatRaceLobbyUI::ErrorStatusColor));
		}
		else if (CoopGI)
		{
			StatusText->SetText(CoopGI->GetLobbyStartBlockedReason());
			StatusText->SetColorAndOpacity(FSlateColor(
				bCanLaunch ? RatRaceLobbyUI::ReadyStatusColor : RatRaceLobbyUI::AccentGoldColor));
		}
	}

	RefreshMiniGameCardVisuals();
}

void URatRaceLobbySubsystem::RefreshMiniGameCardVisuals()
{
	for (int32 Index = 0; Index < MiniGameCards.Num(); ++Index)
	{
		const FMiniGameCardBinding& Binding = MiniGameCards[Index];
		const bool bAvailable = !Binding.LevelMapPath.IsEmpty();
		const bool bSelected = (Index == SelectedCardIndex);

		if (UUserWidget* CardWidget = Binding.CardWidget.Get())
		{
			const FLinearColor Tint = !bAvailable
				? RatRaceLobbyUI::UnavailableCardTint
				: (bSelected ? RatRaceLobbyUI::SelectedCardTint : RatRaceLobbyUI::UnselectedCardTint);
			CardWidget->SetColorAndOpacity(Tint);
		}

		if (UButton* Button = Binding.CardButton.Get())
		{
			Button->SetIsEnabled(bAvailable);
		}

		if (UTextBlock* TitleBlock = Binding.CardTitleText.Get())
		{
			if (bAvailable && !Binding.DisplayTitle.IsEmpty())
			{
				TitleBlock->SetText(Binding.DisplayTitle);
			}
		}
	}
}

void URatRaceLobbySubsystem::RestoreMenuInputMode(UWidget* FocusTarget)
{
	UWorld* World = GetWorld();
	APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	if (PC)
	{
		PC->ResetIgnoreMoveInput();
		PC->SetShowMouseCursor(true);

		FInputModeUIOnly UIOnlyMode;
		UIOnlyMode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
		if (FocusTarget)
		{
			UIOnlyMode.SetWidgetToFocus(FocusTarget->TakeWidget());
		}
		PC->SetInputMode(UIOnlyMode);
	}

	if (UGameViewportClient* Viewport = World ? World->GetGameViewport() : nullptr)
	{
		Viewport->SetIgnoreInput(true);
		Viewport->SetMouseLockMode(EMouseLockMode::DoNotLock);
		Viewport->SetMouseCaptureMode(EMouseCaptureMode::NoCapture);
	}

	if (FocusTarget)
	{
		FocusTarget->SetKeyboardFocus();
	}
}

void URatRaceLobbySubsystem::FocusActivePageDefaultWidget()
{
	UWidget* FocusTarget = nullptr;

	const int32 ActivePage = PageSwitcher.IsValid() ? PageSwitcher->GetActiveWidgetIndex() : RatRaceLobbyUI::MainPageIndex;
	if (ActivePage == RatRaceLobbyUI::MainPageIndex)
	{
		FocusTarget = OpenLevelsButton.Get();
	}
	else if (ActivePage == RatRaceLobbyUI::LevelsPageIndex)
	{
		if (StartMatchButton.IsValid() && StartMatchButton->GetIsEnabled())
		{
			FocusTarget = StartMatchButton.Get();
		}
		else if (JoinPlayerButton.IsValid() && JoinPlayerButton->GetIsEnabled())
		{
			FocusTarget = JoinPlayerButton.Get();
		}
		else if (LobbySlots.IsValidIndex(0) && LobbySlots[0].ReadyButton.IsValid())
		{
			FocusTarget = LobbySlots[0].ReadyButton.Get();
		}
		else if (BackLevelsButton.IsValid())
		{
			FocusTarget = BackLevelsButton.Get();
		}
	}

	RestoreMenuInputMode(FocusTarget);
}

bool URatRaceLobbySubsystem::SelectMiniGameCard(int32 CardIndex)
{
	if (!MiniGameCards.IsValidIndex(CardIndex))
	{
		return false;
	}

	const FMiniGameCardBinding& Binding = MiniGameCards[CardIndex];
	UCoopGameInstance* CoopGI = GetCoopGameInstance();
	if (!CoopGI)
	{
		return false;
	}

	if (Binding.LevelMapPath.IsEmpty() || !CoopGI->SetSelectedMiniGame(Binding.LevelMapPath, Binding.DisplayTitle))
	{
		TransientNoticeText = FText::FromString(TEXT("This mini-game is not available yet — select Cat Paws, Plague Rat, or Tug of War"));
		RefreshLobbyUI();
		return false;
	}

	SelectedCardIndex = CardIndex;
	TransientNoticeText = FText::GetEmpty();
	RefreshLobbyUI();
	return true;
}

bool URatRaceLobbySubsystem::SelectRandomMatchMode()
{
	UCoopGameInstance* CoopGI = GetCoopGameInstance();
	if (!CoopGI)
	{
		return false;
	}

	CoopGI->SetRandomMatchMode(true);
	SelectedCardIndex = INDEX_NONE;
	TransientNoticeText = FText::GetEmpty();
	RefreshLobbyUI();
	return true;
}

bool URatRaceLobbySubsystem::IsRandomMatchModeSelected() const
{
	const UCoopGameInstance* CoopGI = GetCoopGameInstance();
	return CoopGI && CoopGI->IsRandomMatchModeSelected();
}

bool URatRaceLobbySubsystem::HandleJoinNextPlayer()
{
	TransientNoticeText = FText::GetEmpty();
	UCoopGameInstance* CoopGI = GetCoopGameInstance();
	if (!CoopGI)
	{
		return false;
	}

	const bool bJoined = CoopGI->TryJoinNextPlayer();
	RefreshLobbyUI();
	return bJoined;
}

bool URatRaceLobbySubsystem::HandleLeavePlayer(int32 PlayerIndex)
{
	TransientNoticeText = FText::GetEmpty();
	UCoopGameInstance* CoopGI = GetCoopGameInstance();
	if (!CoopGI)
	{
		return false;
	}

	const bool bLeft = CoopGI->TryLeavePlayer(PlayerIndex);
	RefreshLobbyUI();
	return bLeft;
}

bool URatRaceLobbySubsystem::HandleLeaveLastPlayer()
{
	TransientNoticeText = FText::GetEmpty();
	UCoopGameInstance* CoopGI = GetCoopGameInstance();
	if (!CoopGI)
	{
		return false;
	}

	const bool bLeft = CoopGI->TryLeaveLastPlayer();
	RefreshLobbyUI();
	return bLeft;
}

bool URatRaceLobbySubsystem::HandleTogglePlayerReady(int32 PlayerIndex)
{
	TransientNoticeText = FText::GetEmpty();
	UCoopGameInstance* CoopGI = GetCoopGameInstance();
	if (!CoopGI)
	{
		return false;
	}

	const bool bToggled = CoopGI->TogglePlayerReady(PlayerIndex);
	RefreshLobbyUI();
	return bToggled;
}

bool URatRaceLobbySubsystem::HandleStartMatch()
{
	TransientNoticeText = FText::GetEmpty();
	UCoopGameInstance* CoopGI = GetCoopGameInstance();
	if (!CoopGI)
	{
		return false;
	}

	if (!CoopGI->CanLaunchSelectedMiniGame())
	{
		RefreshLobbyUI();
		return false;
	}

	return CoopGI->LaunchSelectedMiniGame(this);
}

void URatRaceLobbySubsystem::ReturnToMainPage()
{
	if (UWidgetSwitcher* Switcher = PageSwitcher.Get())
	{
		Switcher->SetActiveWidgetIndex(RatRaceLobbyUI::MainPageIndex);
		LastObservedPageIndex = RatRaceLobbyUI::MainPageIndex;
		TransientNoticeText = FText::GetEmpty();
		FocusActivePageDefaultWidget();
	}
}

bool URatRaceLobbySubsystem::HandleLobbyKeyInput(const FKey& Key, FInputDeviceId DeviceId)
{
	if (!PageSwitcher.IsValid())
	{
		return false;
	}

	const int32 ActivePage = PageSwitcher->GetActiveWidgetIndex();
	if (ActivePage != RatRaceLobbyUI::LevelsPageIndex)
	{
		// Escape / Gamepad B on Settings or Instructions returns cleanly to Main page.
		if (ActivePage != RatRaceLobbyUI::MainPageIndex
			&& (Key == EKeys::Escape || Key == EKeys::Gamepad_FaceButton_Right))
		{
			ReturnToMainPage();
			return true;
		}
		return false;
	}

	// Keyboard shortcuts on the Lobby/Levels page.
	if (Key == EKeys::J)
	{
		HandleJoinNextPlayer();
		return true;
	}
	if (Key == EKeys::BackSpace || Key == EKeys::Delete)
	{
		HandleLeaveLastPlayer();
		return true;
	}
	if (Key == EKeys::One || Key == EKeys::NumPadOne || Key == EKeys::R)
	{
		HandleTogglePlayerReady(0);
		return true;
	}
	if (Key == EKeys::Two || Key == EKeys::NumPadTwo)
	{
		HandleTogglePlayerReady(1);
		return true;
	}
	if (Key == EKeys::Three || Key == EKeys::NumPadThree)
	{
		HandleTogglePlayerReady(2);
		return true;
	}
	if (Key == EKeys::Four || Key == EKeys::NumPadFour)
	{
		HandleTogglePlayerReady(3);
		return true;
	}
	if (Key == EKeys::M)
	{
		if (IsRandomMatchModeSelected())
		{
			if (!SelectMiniGameCard(0))
			{
				if (UCoopGameInstance* CoopGI = GetCoopGameInstance())
				{
					CoopGI->SetRandomMatchMode(false);
					RefreshLobbyUI();
				}
			}
		}
		else
		{
			SelectRandomMatchMode();
		}
		return true;
	}
	if (Key == EKeys::Escape)
	{
		ReturnToMainPage();
		return true;
	}

	// Gamepad lobby controls (multi-pad join, ready, cancel/leave, start).
	if (Key.IsGamepadKey())
	{
		UCoopGameInstance* CoopGI = GetCoopGameInstance();
		if (!CoopGI)
		{
			return false;
		}

		const int32 PlayerIndex = CoopGI->FindJoinedPlayerIndexForInputDevice(DeviceId);
		if (PlayerIndex == INDEX_NONE)
		{
			if (Key == EKeys::Gamepad_FaceButton_Bottom || Key == EKeys::Gamepad_Special_Right)
			{
				CoopGI->TryJoinOrResolvePlayerForInputDevice(DeviceId);
				RefreshLobbyUI();
				return true;
			}
			return false;
		}

		if (Key == EKeys::Gamepad_FaceButton_Top)
		{
			HandleTogglePlayerReady(PlayerIndex);
			return true;
		}

		if (Key == EKeys::Gamepad_FaceButton_Right)
		{
			if (CoopGI->IsPlayerReady(PlayerIndex))
			{
				CoopGI->SetPlayerReady(PlayerIndex, false);
				RefreshLobbyUI();
				return true;
			}
			if (CoopGI->CanPlayerLeave(PlayerIndex))
			{
				HandleLeavePlayer(PlayerIndex);
				return true;
			}
			if (PlayerIndex == 0)
			{
				ReturnToMainPage();
				return true;
			}
		}

		if (Key == EKeys::Gamepad_Special_Right && CoopGI->CanLaunchSelectedMiniGame())
		{
			HandleStartMatch();
			return true;
		}
	}

	return false;
}

UButton* URatRaceLobbySubsystem::GetReadyButton(int32 SlotIndex) const
{
	return LobbySlots.IsValidIndex(SlotIndex) ? LobbySlots[SlotIndex].ReadyButton.Get() : nullptr;
}

UButton* URatRaceLobbySubsystem::GetLeaveButton(int32 SlotIndex) const
{
	return LobbySlots.IsValidIndex(SlotIndex) ? LobbySlots[SlotIndex].LeaveButton.Get() : nullptr;
}

UButton* URatRaceLobbySubsystem::GetMiniGameCardButton(int32 CardIndex) const
{
	return MiniGameCards.IsValidIndex(CardIndex) ? MiniGameCards[CardIndex].CardButton.Get() : nullptr;
}

UTextBlock* URatRaceLobbySubsystem::GetMiniGameCardTitleTextBlock(int32 CardIndex) const
{
	return MiniGameCards.IsValidIndex(CardIndex) ? MiniGameCards[CardIndex].CardTitleText.Get() : nullptr;
}

FText URatRaceLobbySubsystem::GetMiniGameCardTitle(int32 CardIndex) const
{
	return MiniGameCards.IsValidIndex(CardIndex) ? MiniGameCards[CardIndex].DisplayTitle : FText::GetEmpty();
}

FText URatRaceLobbySubsystem::GetMiniGameCardRules(int32 CardIndex) const
{
	return MiniGameCards.IsValidIndex(CardIndex) ? MiniGameCards[CardIndex].RulesSummary : FText::GetEmpty();
}

FString URatRaceLobbySubsystem::GetMiniGameCardMapPath(int32 CardIndex) const
{
	return MiniGameCards.IsValidIndex(CardIndex) ? MiniGameCards[CardIndex].LevelMapPath : FString();
}

void URatRaceLobbySubsystem::HandleButtonAction(ERatRaceLobbyButtonAction Action, int32 Index)
{
	switch (Action)
	{
	case ERatRaceLobbyButtonAction::SelectMiniGameCard:
		SelectMiniGameCard(Index);
		break;
	case ERatRaceLobbyButtonAction::TogglePlayerReady:
		HandleTogglePlayerReady(Index);
		break;
	case ERatRaceLobbyButtonAction::LeavePlayer:
		HandleLeavePlayer(Index);
		break;
	case ERatRaceLobbyButtonAction::JoinNextPlayer:
		HandleJoinNextPlayer();
		break;
	case ERatRaceLobbyButtonAction::StartMatch:
		HandleStartMatch();
		break;
	case ERatRaceLobbyButtonAction::SelectRandomMatch:
		SelectRandomMatchMode();
		break;
	default:
		break;
	}
}

void URatRaceLobbySubsystem::RegisterInputProcessor()
{
	if (InputProcessor.IsValid() || !FSlateApplication::IsInitialized())
	{
		return;
	}

	InputProcessor = MakeShared<FRatRaceLobbyInputProcessor>(this);
	FSlateApplication::Get().RegisterInputPreProcessor(InputProcessor, 0);
}

void URatRaceLobbySubsystem::UnregisterInputProcessor()
{
	if (InputProcessor.IsValid() && FSlateApplication::IsInitialized())
	{
		FSlateApplication::Get().UnregisterInputPreProcessor(InputProcessor);
	}
	InputProcessor.Reset();
}

URatRaceLobbyActionRelay* URatRaceLobbySubsystem::CreateRelay(ERatRaceLobbyButtonAction Action, int32 Index)
{
	URatRaceLobbyActionRelay* Relay = NewObject<URatRaceLobbyActionRelay>(this);
	Relay->Initialize(this, Action, Index);
	ActionRelays.Add(Relay);
	return Relay;
}
