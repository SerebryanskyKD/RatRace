#include "RatRaceHUD.h"

#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/PlayerController.h"
#include "Slate/SGameLayerManager.h"
#include "SRatRaceMatchHUD.h"
#include "SRatRacePauseMenu.h"
#include "Widgets/SWindow.h"

namespace
{
	bool HasViewportOverlay(UGameViewportClient* Viewport)
	{
		return Viewport && (Viewport->GetGameLayerManager().IsValid() || Viewport->GetWindow().IsValid());
	}
}

ARatRaceHUD::ARatRaceHUD()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bTickEvenWhenPaused = true;
}

void ARatRaceHUD::BeginPlay()
{
	Super::BeginPlay();
	RefreshHudState();
	TryMountHudWidget();
}

void ARatRaceHUD::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const UWorld* World = GetWorld();
	const ARatRaceGameMode* GameMode = World ? World->GetAuthGameMode<ARatRaceGameMode>() : nullptr;
	if (bSuppressHudMount || !GameMode || GameMode->IsReturningToMainMenu())
	{
		UnmountHudWidget();
		return;
	}

	RefreshHudState();
	if (!bIsHudWidgetMounted)
	{
		TryMountHudWidget();
	}
}

void ARatRaceHUD::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	bSuppressHudMount = true;
	UnmountPauseMenu();
	UnmountHudWidget();
	Super::EndPlay(EndPlayReason);
}

void ARatRaceHUD::PrepareForMainMenuReturn()
{
	bSuppressHudMount = true;
	UnmountPauseMenu();
	UnmountHudWidget();
}

void ARatRaceHUD::RefreshHudState()
{
	const UWorld* World = GetWorld();
	const ARatRaceGameMode* GameMode = World ? World->GetAuthGameMode<ARatRaceGameMode>() : nullptr;
	if (!bSuppressHudMount && GameMode && !GameMode->IsReturningToMainMenu())
	{
		CachedHudState = GameMode->BuildMatchHudState();
	}
	else
	{
		CachedHudState = FRatRaceMatchHudState();
		CachedHudState.bVisible = false;
	}

	if (MatchHudWidget.IsValid())
	{
		MatchHudWidget->SetHudState(CachedHudState);
	}

	SyncPauseMenu();
}

bool ARatRaceHUD::IsPrimaryLocalPlayerHUD() const
{
	const APlayerController* OwningPC = GetOwningPlayerController();
	const ULocalPlayer* LocalPlayer = OwningPC ? OwningPC->GetLocalPlayer() : nullptr;
	return LocalPlayer && LocalPlayer->GetLocalPlayerIndex() == 0;
}

void ARatRaceHUD::TryMountHudWidget()
{
	if (bSuppressHudMount || bIsHudWidgetMounted || !IsPrimaryLocalPlayerHUD() || !FSlateApplication::IsInitialized())
	{
		return;
	}

	UWorld* World = GetWorld();
	const ARatRaceGameMode* GameMode = World ? World->GetAuthGameMode<ARatRaceGameMode>() : nullptr;
	if (!GameMode || GameMode->IsReturningToMainMenu())
	{
		return;
	}

	UGameViewportClient* Viewport = World->GetGameViewport();
	if (!HasViewportOverlay(Viewport))
	{
		return;
	}

	MatchHudWidget = SNew(SRatRaceMatchHUD)
		.InitialState(CachedHudState);

	Viewport->AddViewportWidgetContent(MatchHudWidget.ToSharedRef(), 10);
	MountedViewport = Viewport;
	bIsHudWidgetMounted = true;
}

void ARatRaceHUD::UnmountHudWidget()
{
	UnmountPauseMenu();

	if (MatchHudWidget.IsValid())
	{
		if (UGameViewportClient* Viewport = MountedViewport.Get())
		{
			if (HasViewportOverlay(Viewport))
			{
				Viewport->RemoveViewportWidgetContent(MatchHudWidget.ToSharedRef());
			}
		}
		MatchHudWidget.Reset();
	}

	MountedViewport.Reset();
	bIsHudWidgetMounted = false;
	CachedHudState = FRatRaceMatchHudState();
	CachedHudState.bVisible = false;
}

void ARatRaceHUD::SyncPauseMenu()
{
	UWorld* World = GetWorld();
	ARatRaceGameMode* GameMode = World ? World->GetAuthGameMode<ARatRaceGameMode>() : nullptr;
	const bool bShouldShowPause = !bSuppressHudMount
		&& GameMode
		&& !GameMode->IsReturningToMainMenu()
		&& GameMode->IsMatchPaused()
		&& IsPrimaryLocalPlayerHUD()
		&& FSlateApplication::IsInitialized();

	if (!bShouldShowPause)
	{
		UnmountPauseMenu();
		return;
	}

	const FText ContextSubtitle = FText::FromString(FString::Printf(
		TEXT("%s  -  Round %d / %d"),
		*GameMode->GetRoundTitle().ToString(),
		GameMode->GetCurrentRound(),
		GameMode->GetTotalRounds()));
	const bool bConfirmExit = GameMode->IsPauseExitConfirmationOpen();

	if (!bIsPauseMenuMounted)
	{
		UGameViewportClient* Viewport = World->GetGameViewport();
		if (!HasViewportOverlay(Viewport))
		{
			return;
		}

		TWeakObjectPtr<ARatRaceGameMode> WeakMode(GameMode);
		PauseMenuWidget = SNew(SRatRacePauseMenu)
			.ContextSubtitle(ContextSubtitle)
			.bConfirmExit(bConfirmExit)
			.OnResume_Lambda([WeakMode]()
			{
				if (ARatRaceGameMode* Mode = WeakMode.Get())
				{
					Mode->ResumeMatch();
				}
			})
			.OnRequestMainMenu_Lambda([WeakMode]()
			{
				if (ARatRaceGameMode* Mode = WeakMode.Get())
				{
					Mode->RequestExitToMainMenuConfirmation();
				}
			})
			.OnConfirmMainMenu_Lambda([WeakMode]()
			{
				if (ARatRaceGameMode* Mode = WeakMode.Get())
				{
					Mode->ConfirmExitMatchToMainMenu();
				}
			})
			.OnCancelMainMenu_Lambda([WeakMode]()
			{
				if (ARatRaceGameMode* Mode = WeakMode.Get())
				{
					Mode->CancelExitToMainMenuConfirmation();
				}
			});

		Viewport->AddViewportWidgetContent(PauseMenuWidget.ToSharedRef(), 20);
		MountedViewport = Viewport;
		bIsPauseMenuMounted = true;
	}
	else if (PauseMenuWidget.IsValid())
	{
		PauseMenuWidget->SetState(ContextSubtitle, bConfirmExit);
	}
}

void ARatRaceHUD::UnmountPauseMenu()
{
	if (PauseMenuWidget.IsValid())
	{
		if (UGameViewportClient* Viewport = MountedViewport.Get())
		{
			if (HasViewportOverlay(Viewport))
			{
				Viewport->RemoveViewportWidgetContent(PauseMenuWidget.ToSharedRef());
			}
		}
		PauseMenuWidget.Reset();
	}
	bIsPauseMenuMounted = false;
}
