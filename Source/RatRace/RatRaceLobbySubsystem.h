#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "RatRaceLobbySubsystem.generated.h"

class UBorder;
class UButton;
class UCanvasPanel;
class UScrollBox;
class UTextBlock;
class UUserWidget;
class UWidget;
class UWidgetSwitcher;
class UWrapBox;
class UCoopGameInstance;
class FRatRaceLobbyInputProcessor;
class URatRaceLobbySubsystem;

UENUM()
enum class ERatRaceLobbyButtonAction : uint8
{
	SelectMiniGameCard,
	TogglePlayerReady,
	LeavePlayer,
	JoinNextPlayer,
	StartMatch,
	SelectRandomMatch
};

UCLASS()
class URatRaceLobbyActionRelay : public UObject
{
	GENERATED_BODY()

public:
	void Initialize(URatRaceLobbySubsystem* InOwner, ERatRaceLobbyButtonAction InAction, int32 InIndex);

	UFUNCTION()
	void HandleClicked();

private:
	UPROPERTY(Transient)
	TWeakObjectPtr<URatRaceLobbySubsystem> Owner;

	ERatRaceLobbyButtonAction Action = ERatRaceLobbyButtonAction::JoinNextPlayer;
	int32 Index = INDEX_NONE;
};

/**
 * Integrates UCoopGameInstance's 2-4 player local lobby into the authored WBP_MainMenu at runtime.
 * Handles mini-game card selection, player join/leave/ready state, start gating, and keyboard/gamepad navigation.
 */
UCLASS()
class RATRACE_API URatRaceLobbySubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	/** Attaches lobby UI and input hooks to an authored WBP_MainMenu instance. */
	bool AttachToMainMenu(UUserWidget* InMenuWidget);

	/** Detaches from any current WBP_MainMenu, unsubscribing delegates, Slate input processor, and clearing cached refs. */
	void DetachFromMainMenu();

	/** Unconditionally restores UIOnly cursor/viewport input flags for the menu, optionally focusing a widget. */
	void RestoreMenuInputMode(UWidget* FocusTarget = nullptr);

	bool IsAttachedToMainMenu() const { return bAttachedToMenu && MainMenuWidget.IsValid(); }
	bool HasRegisteredInputProcessor() const { return InputProcessor.IsValid(); }
	bool HasLobbyStateChangedBinding() const { return LobbyStateChangedHandle.IsValid(); }
	const FText& GetTransientNoticeText() const { return TransientNoticeText; }
	int32 GetActionRelayCount() const { return ActionRelays.Num(); }
	bool IsOnLobbyPage() const;
	int32 GetDiscoveredMiniGameCardCount() const { return MiniGameCards.Num(); }
	int32 GetSelectedMiniGameCardIndex() const { return SelectedCardIndex; }

	bool SelectMiniGameCard(int32 CardIndex);
	bool SelectRandomMatchMode();
	bool IsRandomMatchModeSelected() const;
	bool HandleJoinNextPlayer();
	bool HandleLeavePlayer(int32 PlayerIndex);
	bool HandleLeaveLastPlayer();
	bool HandleTogglePlayerReady(int32 PlayerIndex);
	bool HandleStartMatch();
	void ReturnToMainPage();

	/** Exposed for input processor and automation tests. */
	bool HandleLobbyKeyInput(const FKey& Key, FInputDeviceId DeviceId);

	/** Widget accessors for automation verification. */
	UButton* GetJoinButton() const { return JoinPlayerButton.Get(); }
	UButton* GetStartMatchButton() const { return StartMatchButton.Get(); }
	UButton* GetRandomMatchButton() const { return RandomMatchButton.Get(); }
	UButton* GetReadyButton(int32 SlotIndex) const;
	UButton* GetLeaveButton(int32 SlotIndex) const;
	UTextBlock* GetStatusTextBlock() const { return LobbyStatusText.Get(); }
	UTextBlock* GetSelectedMiniGameTextBlock() const { return SelectedMiniGameText.Get(); }
	UTextBlock* GetSelectedMiniGameRulesTextBlock() const { return SelectedMiniGameRulesText.Get(); }
	UButton* GetMiniGameCardButton(int32 CardIndex) const;
	UTextBlock* GetMiniGameCardTitleTextBlock(int32 CardIndex) const;
	FText GetMiniGameCardTitle(int32 CardIndex) const;
	FText GetMiniGameCardRules(int32 CardIndex) const;
	FString GetMiniGameCardMapPath(int32 CardIndex) const;
	UBorder* GetLobbyPanelRoot() const { return LobbyPanelRoot.Get(); }

	void HandleButtonAction(ERatRaceLobbyButtonAction Action, int32 Index);

private:
	struct FMiniGameCardBinding
	{
		TWeakObjectPtr<UUserWidget> CardWidget;
		TWeakObjectPtr<UButton> CardButton;
		TWeakObjectPtr<UTextBlock> CardTitleText;
		FString LevelMapPath;
		FText DisplayTitle;
		FText RulesSummary;
	};

	struct FLobbySlotWidgets
	{
		TWeakObjectPtr<UBorder> CardBorder;
		TWeakObjectPtr<UBorder> ColorSwatch;
		TWeakObjectPtr<UTextBlock> PlayerNameText;
		TWeakObjectPtr<UTextBlock> DeviceText;
		TWeakObjectPtr<UTextBlock> StatusText;
		TWeakObjectPtr<UButton> ReadyButton;
		TWeakObjectPtr<UTextBlock> ReadyButtonLabel;
		TWeakObjectPtr<UButton> LeaveButton;
	};

	UCoopGameInstance* GetCoopGameInstance() const;
	UUserWidget* FindLiveMainMenuWidget() const;
	void BindMiniGameCards();
	void BuildLobbyPanel();
	void RefreshLobbyUI();
	void RefreshMiniGameCardVisuals();
	void FocusActivePageDefaultWidget();
	void RegisterInputProcessor();
	void UnregisterInputProcessor();
	URatRaceLobbyActionRelay* CreateRelay(ERatRaceLobbyButtonAction Action, int32 Index);

	UPROPERTY(Transient)
	TArray<TObjectPtr<URatRaceLobbyActionRelay>> ActionRelays;

	TWeakObjectPtr<UUserWidget> MainMenuWidget;
	TWeakObjectPtr<UWidgetSwitcher> PageSwitcher;
	TWeakObjectPtr<UButton> OpenLevelsButton;
	TWeakObjectPtr<UCanvasPanel> PageLevelsCanvas;
	TWeakObjectPtr<UButton> BackLevelsButton;
	TWeakObjectPtr<UScrollBox> LevelScrollBox;
	TWeakObjectPtr<UWrapBox> LevelCardWrapBox;

	TWeakObjectPtr<UBorder> LobbyPanelRoot;
	TWeakObjectPtr<UTextBlock> LobbyHeaderText;
	TWeakObjectPtr<UTextBlock> SelectedMiniGameText;
	TWeakObjectPtr<UTextBlock> SelectedMiniGameRulesText;
	TWeakObjectPtr<UTextBlock> LobbyStatusText;
	TWeakObjectPtr<UButton> JoinPlayerButton;
	TWeakObjectPtr<UTextBlock> JoinPlayerButtonLabel;
	TWeakObjectPtr<UButton> StartMatchButton;
	TWeakObjectPtr<UTextBlock> StartMatchButtonLabel;
	TWeakObjectPtr<UButton> RandomMatchButton;
	TWeakObjectPtr<UTextBlock> RandomMatchButtonLabel;

	TArray<FMiniGameCardBinding> MiniGameCards;
	TArray<FLobbySlotWidgets> LobbySlots;

	FDelegateHandle LobbyStateChangedHandle;
	TSharedPtr<FRatRaceLobbyInputProcessor> InputProcessor;

	FText TransientNoticeText;
	int32 SelectedCardIndex = INDEX_NONE;
	int32 LastObservedPageIndex = INDEX_NONE;
	bool bAttachedToMenu = false;
};
