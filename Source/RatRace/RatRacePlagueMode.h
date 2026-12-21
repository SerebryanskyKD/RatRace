#pragma once

#include "CoreMinimal.h"
#include "RatRaceGameMode.h"
#include "RatRacePlagueMode.generated.h"

/**
 * "Plague Rat" mini-game specialization of ARatRaceGameMode.
 * One random rat starts plagued and passes the plague by biting another rat (E / RT),
 * stunning the victim briefly so the former plague rat can escape. When the timer ends,
 * the plagued rat dies and all healthy rats earn 1 point.
 */
UCLASS()
class RATRACE_API ARatRacePlagueMode : public ARatRaceGameMode
{
	GENERATED_BODY()

public:
	ARatRacePlagueMode();

	virtual void Tick(float DeltaSeconds) override;
	virtual FName GetMiniGameId() const override;

	/** Attempts to bite the closest valid healthy rat within BiteRadius and transfer the plague. */
	UFUNCTION(BlueprintCallable, Category = "Plague Rat")
	bool TryPlagueBite(AController* AttackerController);

	virtual bool HandleInteractActionStarted(ARatRacePlayerController* Controller) override;
	virtual bool CanPlayerUseTailGrab(const AController* Controller) const override;
	virtual bool CanPlayerMoveOrJump(const AController* Controller) const override;

	UFUNCTION(BlueprintPure, Category = "Plague Rat")
	AController* GetPlagueController() const { return PlagueController.Get(); }

	UFUNCTION(BlueprintPure, Category = "Plague Rat")
	int32 GetPlaguePlayerIndex() const;

	UFUNCTION(BlueprintPure, Category = "Plague Rat")
	bool IsPlaguePlayer(const AController* Controller) const;

	UFUNCTION(BlueprintPure, Category = "Plague Rat")
	bool IsPlayerIndexPlague(int32 PlayerIndex) const;

	UFUNCTION(BlueprintPure, Category = "Plague Rat")
	AController* GetStunnedController() const { return StunnedController.Get(); }

	UFUNCTION(BlueprintPure, Category = "Plague Rat")
	bool IsPlayerStunned(const AController* Controller) const;

	UFUNCTION(BlueprintPure, Category = "Plague Rat")
	bool IsPlayerIndexStunned(int32 PlayerIndex) const;

	UFUNCTION(BlueprintPure, Category = "Plague Rat")
	float GetStunTimeRemaining() const;

	UFUNCTION(BlueprintPure, Category = "Plague Rat")
	bool IsBiteOnCooldown() const;

	UFUNCTION(BlueprintPure, Category = "Plague Rat")
	float GetBiteCooldownRemaining() const;

	UFUNCTION(BlueprintPure, Category = "Plague Rat")
	int32 GetTransferCount() const { return TransferCount; }

	UFUNCTION(BlueprintPure, Category = "Plague Rat")
	int32 GetLastRoundLoserPlayerIndex() const { return LastRoundLoserPlayerIndex; }

	UFUNCTION(BlueprintPure, Category = "Plague Rat|Balance")
	float GetBiteRadius() const { return BiteRadius; }

	UFUNCTION(BlueprintPure, Category = "Plague Rat|Balance")
	float GetBiteStunDuration() const { return BiteStunDuration; }

	UFUNCTION(BlueprintPure, Category = "Plague Rat|Balance")
	float GetBiteCooldownDuration() const { return BiteCooldownDuration; }

	UFUNCTION(BlueprintPure, Category = "Plague Rat|Balance")
	float GetPlagueSpeedMultiplier() const { return PlagueSpeedMultiplier; }

	/** Optional deterministic hook for automation tests; resets to INDEX_NONE (random) once consumed. */
	void SetNextRoundForcedPlaguePlayerIndex(int32 PlayerIndex) { ForcedNextRoundPlaguePlayerIndex = PlayerIndex; }

protected:
	virtual void ConfigureArenaBuilder(ARatRaceArenaBuilder* Builder) const override;
	virtual bool BeginRoundGameplay() override;
	virtual void EndRoundGameplay() override;
	virtual void OnBeforeAwardRoundPoints() override;
	virtual void OnMatchReset() override;
	virtual void ResetPlayersForRound() override;
	virtual FTransform GetSpawnTransform(int32 PlayerIndex) const override;
	virtual FString BuildRoundResultsSummary() const override;
	virtual void PopulateModeHudState(FRatRaceMatchHudState& State) const override;

	/** Maximum 3D center-to-center distance (uu) at which the plague rat can bite another rat. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Plague Rat|Balance", meta = (ClampMin = "80"))
	float BiteRadius = 175.f;

	/** Duration (seconds) the bitten rat is stunned so the former plague rat can escape (GDD: ~1 s). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Plague Rat|Balance", meta = (ClampMin = "0"))
	float BiteStunDuration = 1.0f;

	/** Cooldown (seconds) after plague transfer before the new plague rat can bite again. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Plague Rat|Balance", meta = (ClampMin = "0"))
	float BiteCooldownDuration = 1.25f;

	/** Movement speed multiplier applied to the current plague rat (+20% over base walk speed). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Plague Rat|Balance", meta = (ClampMin = "0.5", ClampMax = "2.0"))
	float PlagueSpeedMultiplier = 1.20f;

	/** Duration (seconds) of the visual ring burst effect on plague transfer. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Plague Rat|Visual", meta = (ClampMin = "0"))
	float TransferFlashDuration = 0.45f;

private:
	void ShuffleSpawnOrder();
	void ClearAllPlagueAndStunState(bool bClearLastLoser);
	void ClearStunState();
	void HandleBiteCooldownFinished();
	void ApplyPlagueToController(AController* NewPlagueController, bool bApplyStunAndCooldown);

	TWeakObjectPtr<AController> PlagueController;
	TWeakObjectPtr<AController> StunnedController;
	TArray<int32> RoundSpawnOrder;

	FTimerHandle StunTimerHandle;
	FTimerHandle BiteCooldownTimerHandle;

	float TransferFlashRemaining = 0.f;
	int32 TransferCount = 0;
	int32 LastRoundLoserPlayerIndex = INDEX_NONE;
	int32 ForcedNextRoundPlaguePlayerIndex = INDEX_NONE;
};
