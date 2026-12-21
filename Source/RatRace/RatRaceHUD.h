#pragma once

#include "CoreMinimal.h"
#include "GameFramework/HUD.h"
#include "RatRaceGameMode.h"
#include "RatRaceHUD.generated.h"

class SRatRaceMatchHUD;
class SRatRacePauseMenu;
class UGameViewportClient;

/** Shared-screen match HUD. Mounts a single Slate overlay for local player 0 and unmounts cleanly on EndPlay. */
UCLASS()
class RATRACE_API ARatRaceHUD : public AHUD
{
	GENERATED_BODY()

public:
	ARatRaceHUD();

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void DrawHUD() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	UFUNCTION(BlueprintCallable, Category = "RatRace|HUD")
	void RefreshHudState();

	/** Immediately unmounts the match HUD, clears cached state, and suppresses remounting until destruction. */
	UFUNCTION(BlueprintCallable, Category = "RatRace|HUD")
	void PrepareForMainMenuReturn();

	UFUNCTION(BlueprintPure, Category = "RatRace|HUD")
	const FRatRaceMatchHudState& GetCachedHudState() const { return CachedHudState; }

	UFUNCTION(BlueprintPure, Category = "RatRace|HUD")
	bool IsHudWidgetMounted() const { return bIsHudWidgetMounted; }

	UFUNCTION(BlueprintPure, Category = "RatRace|HUD")
	bool IsPauseMenuMounted() const { return bIsPauseMenuMounted; }

	TSharedPtr<SRatRaceMatchHUD> GetHudWidget() const { return MatchHudWidget; }
	TSharedPtr<SRatRacePauseMenu> GetPauseMenuWidget() const { return PauseMenuWidget; }

private:
	bool IsPrimaryLocalPlayerHUD() const;
	void TryMountHudWidget();
	void UnmountHudWidget();
	void SyncPauseMenu();
	void UnmountPauseMenu();

	UPROPERTY(Transient)
	FRatRaceMatchHudState CachedHudState;

	TSharedPtr<SRatRaceMatchHUD> MatchHudWidget;
	TSharedPtr<SRatRacePauseMenu> PauseMenuWidget;
	TWeakObjectPtr<UGameViewportClient> MountedViewport;
	bool bIsHudWidgetMounted = false;
	bool bIsPauseMenuMounted = false;
	bool bSuppressHudMount = false;
};
