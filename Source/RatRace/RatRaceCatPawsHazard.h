#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RatRaceCatPawsHazard.generated.h"

class UBoxComponent;
class UMaterialInstanceDynamic;
class UStaticMesh;
class UStaticMeshComponent;
class ARatRaceGameMode;

USTRUCT(BlueprintType)
struct RATRACE_API FRatRaceCatPawsStage
{
	GENERATED_BODY()

	/** Inclusive normalized round progress [0, 1] at which this difficulty tier starts. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Cat Paws|Difficulty", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float MinProgress = 0.f;

	/** Number of cat paws spawned together in each wave during this tier. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Cat Paws|Difficulty", meta = (ClampMin = "1", ClampMax = "8"))
	int32 PawsPerWave = 1;

	/** Seconds between wave starts during this tier. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Cat Paws|Difficulty", meta = (ClampMin = "0.2"))
	float WaveInterval = 2.5f;
};

UENUM()
enum class ERatRaceCatPawState : uint8
{
	Idle,
	Telegraph,
	Striking
};

USTRUCT()
struct FRatRaceCatPawSlot
{
	GENERATED_BODY()

	UPROPERTY(Transient)
	TObjectPtr<UStaticMeshComponent> WarningMesh = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<UStaticMeshComponent> ImpactMesh = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<UBoxComponent> Hitbox = nullptr;

	FTimerHandle StateTimerHandle;
	FVector2D Center = FVector2D::ZeroVector;
	FVector2D HalfExtent = FVector2D::ZeroVector;
	ERatRaceCatPawState State = ERatRaceCatPawState::Idle;
};

UCLASS()
class RATRACE_API ARatRaceCatPawsHazard : public AActor
{
	GENERATED_BODY()

public:
	ARatRaceCatPawsHazard();

	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	bool StartHazards(
		const FVector& InArenaCenter,
		const FVector& InFloorSize,
		float InMaxSurfaceHeight,
		float InRoundDuration = 60.f);
	void StopHazards();

	bool IsRunning() const { return bRunning; }
	bool IsStrikeActive() const;
	int32 GetAttackCount() const { return AttackCount; }
	int32 GetWaveCount() const { return WaveCount; }
	int32 GetLastWaveSpawnedCount() const { return LastWaveSpawnedCount; }
	int32 GetActivePawCount() const;
	int32 GetTelegraphingPawCount() const;
	int32 GetStrikingPawCount() const;
	int32 GetMaxSimultaneousPaws() const { return MaxSimultaneousPaws; }
	int32 GetPawSlotCount() const { return PawSlots.Num(); }

	float GetFirstAttackDelay() const { return FirstAttackDelay; }
	float GetTelegraphDuration() const { return TelegraphDuration; }
	float GetActiveDuration() const { return ActiveDuration; }
	float GetInitialAttackInterval() const;
	float GetMinimumAttackInterval() const;
	float GetMinStrikeWidth() const { return MinStrikeWidth; }
	float GetMinSafeAreaFraction() const { return MinSafeAreaFraction; }
	float GetRoundProgress() const;
	FRatRaceCatPawsStage GetStageForProgress(float NormalizedProgress) const;
	int32 GetCurrentWavePawCount() const;
	float GetCurrentWaveInterval() const;
	float GetWaveTimerRemaining() const;
	float GetAttackTimerRemaining() const;
	bool IsAttackTimerActive() const;

	bool IsPawSlotTelegraphing(int32 SlotIndex) const;
	bool IsPawSlotStriking(int32 SlotIndex) const;
	UStaticMeshComponent* GetPawWarningMesh(int32 SlotIndex) const;
	UStaticMeshComponent* GetPawImpactMesh(int32 SlotIndex) const;
	UBoxComponent* GetPawHitbox(int32 SlotIndex) const;
	FVector GetPawCenter(int32 SlotIndex) const;

	UStaticMeshComponent* GetWarningMesh() const { return WarningMesh; }
	UStaticMeshComponent* GetImpactMesh() const { return ImpactMesh; }
	UBoxComponent* GetHitbox() const { return Hitbox; }

	/** Computes the fraction of interior arena sample points outside all currently active paw zones. */
	float ComputeCurrentSafeAreaFraction() const;

	/** Test helper to jump round progress forward/backward without waiting real time. */
	void SetRoundElapsedTimeForTesting(float ElapsedSeconds);

protected:
	UPROPERTY(EditDefaultsOnly, Category = "Cat Paws|Timing", meta = (ClampMin = "0.1"))
	float FirstAttackDelay = 1.5f;

	UPROPERTY(EditDefaultsOnly, Category = "Cat Paws|Timing", meta = (ClampMin = "0.1"))
	float TelegraphDuration = 1.f;

	UPROPERTY(EditDefaultsOnly, Category = "Cat Paws|Timing", meta = (ClampMin = "0.1"))
	float ActiveDuration = 0.65f;

	/** Round-progress difficulty tiers (sorted ascending by MinProgress). */
	UPROPERTY(EditDefaultsOnly, Category = "Cat Paws|Difficulty")
	TArray<FRatRaceCatPawsStage> DifficultyStages;

	/** Hard cap on simultaneously active (telegraphing + striking) hazard zones. */
	UPROPERTY(EditDefaultsOnly, Category = "Cat Paws|Difficulty", meta = (ClampMin = "1", ClampMax = "8"))
	int32 MaxSimultaneousPaws = 6;

	/** Minimum fraction of arena sample points that must stay clear across all active zones. */
	UPROPERTY(EditDefaultsOnly, Category = "Cat Paws|Difficulty", meta = (ClampMin = "0.1", ClampMax = "0.9"))
	float MinSafeAreaFraction = 0.35f;

	/** Minimum fraction of arena sample points that must stay clear across paws spawned in the same wave. */
	UPROPERTY(EditDefaultsOnly, Category = "Cat Paws|Difficulty", meta = (ClampMin = "0.1", ClampMax = "0.9"))
	float MinWaveSafeAreaFraction = 0.50f;

	UPROPERTY(EditDefaultsOnly, Category = "Cat Paws|Shape", meta = (ClampMin = "100"))
	float MinStrikeLength = 750.f;

	UPROPERTY(EditDefaultsOnly, Category = "Cat Paws|Shape", meta = (ClampMin = "100"))
	float MaxStrikeLength = 1200.f;

	UPROPERTY(EditDefaultsOnly, Category = "Cat Paws|Shape", meta = (ClampMin = "100"))
	float MinStrikeWidth = 500.f;

	UPROPERTY(EditDefaultsOnly, Category = "Cat Paws|Shape", meta = (ClampMin = "100"))
	float MaxStrikeWidth = 750.f;

private:
	void EnsurePawPool(int32 DesiredCount);
	void ScheduleNextWave(float Delay);
	void SpawnWave();
	void ActivatePawStrike(int32 SlotIndex);
	void EndPawStrike(int32 SlotIndex);
	bool TryPlacePawSlot(int32 SlotIndex, const TArray<int32>& WaveSlots);
	void ApplySlotGeometry(FRatRaceCatPawSlot& Slot, const FVector2D& Center, const FVector2D& HalfExtent) const;
	float EvaluateSafeAreaFraction(
		const FVector2D& CandidateCenter,
		const FVector2D& CandidateHalfExtent,
		const TArray<int32>* OnlySlots) const;
	int32 FindIdleSlotIndex() const;
	int32 FindSlotIndexByHitbox(const UPrimitiveComponent* Component) const;

	UFUNCTION()
	void HandleHitboxOverlap(
		UPrimitiveComponent* OverlappedComponent,
		AActor* OtherActor,
		UPrimitiveComponent* OtherComponent,
		int32 OtherBodyIndex,
		bool bFromSweep,
		const FHitResult& SweepResult);

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<USceneComponent> SceneRoot;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UStaticMeshComponent> WarningMesh;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UStaticMeshComponent> ImpactMesh;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UBoxComponent> Hitbox;

	UPROPERTY()
	TObjectPtr<UStaticMesh> CachedCubeMesh;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> SharedWarningMaterial;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> SharedImpactMaterial;

	UPROPERTY(Transient)
	TArray<FRatRaceCatPawSlot> PawSlots;

	TWeakObjectPtr<ARatRaceGameMode> GameMode;
	FVector ArenaCenter = FVector::ZeroVector;
	FVector2D ArenaHalfSize = FVector2D(1000.f, 1500.f);
	float VisualHeight = 0.f;
	float ConfiguredRoundDuration = 60.f;
	double RoundStartTime = 0.0;
	FTimerHandle WaveTimerHandle;
	int32 AttackCount = 0;
	int32 WaveCount = 0;
	int32 LastWaveSpawnedCount = 0;
	bool bRunning = false;
};
