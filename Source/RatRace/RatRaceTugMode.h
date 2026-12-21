#pragma once

#include "InputCoreTypes.h"
#include "RatRaceGameMode.h"
#include "RatRaceTugMode.generated.h"

class ARatRaceTugArena;

UCLASS()
class RATRACE_API ARatRaceTugMode : public ARatRaceGameMode
{
	GENERATED_BODY()

public:
	ARatRaceTugMode();
	virtual void Tick(float DeltaSeconds) override;
	virtual FName GetMiniGameId() const override;
	virtual bool CanPlayerUseTailGrab(const AController*) const override { return false; }
	virtual bool CanPlayerMoveOrJump(const AController*) const override { return false; }

	static constexpr int32 CueCount = 3;
	static const FKey& GetCueKey(int32 PlayerIndex, int32 CueIndex);
	bool SubmitCue(APlayerController* Source, int32 KeyboardPlayerIndex, int32 CueIndex);

protected:
	virtual bool BeginRoundGameplay() override;
	virtual void EndRoundGameplay() override;
	virtual void OnMatchReset() override;
	virtual void ResetPlayersForRound() override;
	virtual FTransform GetSpawnTransform(int32 PlayerIndex) const override;
	virtual void PopulateModeHudState(FRatRaceMatchHudState& State) const override;
	virtual FString BuildRoundResultsSummary() const override;

	UPROPERTY(EditDefaultsOnly, Category = "Tug of War", meta = (ClampMin = "0.1"))
	float CueWindowSeconds = 1.35f;

	UPROPERTY(EditDefaultsOnly, Category = "Tug of War", meta = (ClampMin = "0.1"))
	float CueGapSeconds = 0.5f;

	UPROPERTY(EditDefaultsOnly, Category = "Tug of War", meta = (ClampMin = "0.01"))
	float SuccessStep = 0.34f;

	UPROPERTY(EditDefaultsOnly, Category = "Tug of War", meta = (ClampMin = "0.01"))
	float FailureStep = 0.40f;

	UPROPERTY(EditDefaultsOnly, Category = "Tug of War", meta = (ClampMin = "0.1"))
	float FirstDropSeconds = 10.f;

	UPROPERTY(EditDefaultsOnly, Category = "Tug of War", meta = (ClampMin = "0.2"))
	float SecondDropSeconds = 20.f;

private:
	enum class ECueResult : uint8 { Pending, Correct, Wrong, Missed };
	struct FParticipant
	{
		TWeakObjectPtr<APlayerController> Controller;
		float Progress = 0.f;
		float SpawnZ = 0.f;
		double FellAt = -1.0;
		int32 Cue = INDEX_NONE;
		FString CueLabel;
		ECueResult Result = ECueResult::Pending;
		bool bSavedOrientRotation = false;
		bool bOriginalOrientRotationToMovement = true;
	};

	void AdvanceTimeline(double Elapsed);
	void ResolveCue(FParticipant& Player, ECueResult Result);
	int32 DropUnsupportedPlayers(double Elapsed);
	void UpdateArena(double Elapsed, float DeltaSeconds);
	void RestoreAllParticipantOrientations();

	TWeakObjectPtr<ARatRaceTugArena> TugArena;
	TArray<FParticipant> Participants;
	double StartedAt = 0.0;
	double DropTimes[2] = {};
	double NextCueEvent = 0.0;
	int32 DroppedSections = 0;
	int32 LastDropLosses = 0;
	bool bRoundActive = false;
	bool bCueWindowOpen = false;
};
