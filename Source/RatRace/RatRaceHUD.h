#pragma once

#include "CoreMinimal.h"
#include "GameFramework/HUD.h"
#include "RatRaceGameMode.h"
#include "RatRaceHUD.generated.h"

class SRatRaceMatchHUD;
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

	TSharedPtr<SRatRaceMatchHUD> GetHudWidget() const { return MatchHudWidget; }

private:
	bool IsPrimaryLocalPlayerHUD() const;
	void TryMountHudWidget();
	void UnmountHudWidget();

	UPROPERTY(Transient)
	FRatRaceMatchHudState CachedHudState;

	TSharedPtr<SRatRaceMatchHUD> MatchHudWidget;
	TWeakObjectPtr<UGameViewportClient> MountedViewport;
	bool bIsHudWidgetMounted = false;
	bool bSuppressHudMount = false;
};
