#include "RatRaceCatPawsHazard.h"

#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "RatRaceCharacter.h"
#include "RatRaceGameMode.h"
#include "TimerManager.h"
#include "UObject/ConstructorHelpers.h"

namespace RatRaceCatPaws
{
	constexpr float BasicShapeSize = 100.f;
	constexpr float MeshHeightScale = 0.08f;
	constexpr float MeshHeightOffset = 5.f;
	constexpr float HitboxCenterHeight = 400.f;
	constexpr float HitboxHalfHeight = 400.f;
	constexpr int32 PlacementMaxAttempts = 24;
	constexpr int32 PlacementEvaluateBestOf = 6;
	constexpr int32 SafeGridSamplesX = 5;
	constexpr int32 SafeGridSamplesY = 7;
	constexpr float MaxSameWaveOverlapRatio = 0.25f;
	const FName ColorParam(TEXT("Color"));
	const FLinearColor WarningColor(1.f, 0.72f, 0.05f);
	const FLinearColor ImpactColor(0.9f, 0.04f, 0.02f);

	float ComputeRectOverlapArea(
		const FVector2D& CenterA,
		const FVector2D& HalfA,
		const FVector2D& CenterB,
		const FVector2D& HalfB)
	{
		const float OverlapX = FMath::Min(CenterA.X + HalfA.X, CenterB.X + HalfB.X)
			- FMath::Max(CenterA.X - HalfA.X, CenterB.X - HalfB.X);
		const float OverlapY = FMath::Min(CenterA.Y + HalfA.Y, CenterB.Y + HalfB.Y)
			- FMath::Max(CenterA.Y - HalfA.Y, CenterB.Y - HalfB.Y);
		return (OverlapX > 0.f && OverlapY > 0.f) ? (OverlapX * OverlapY) : 0.f;
	}

	bool IsPointInsideRect(const FVector2D& Point, const FVector2D& Center, const FVector2D& Half)
	{
		return FMath::Abs(Point.X - Center.X) <= Half.X && FMath::Abs(Point.Y - Center.Y) <= Half.Y;
	}

	FRatRaceCatPawsStage MakeStage(float InMinProgress, int32 InPawsPerWave, float InWaveInterval)
	{
		FRatRaceCatPawsStage Stage;
		Stage.MinProgress = InMinProgress;
		Stage.PawsPerWave = InPawsPerWave;
		Stage.WaveInterval = InWaveInterval;
		return Stage;
	}

#if !UE_BUILD_SHIPPING
	// Development-only benchmark hook: when in [0, 1], locks Cat Paws to that normalized round progress.
	static TAutoConsoleVariable<float> CVarCatPawsForceProgress(
		TEXT("ratrace.CatPawsForceProgress"),
		-1.f,
		TEXT("If >= 0, forces Cat Paws normalized round progress [0..1] for repeatable difficulty benchmarking."));
#endif
}

ARatRaceCatPawsHazard::ARatRaceCatPawsHazard()
{
	PrimaryActorTick.bCanEverTick = false;

	DifficultyStages = {
		RatRaceCatPaws::MakeStage(0.00f, 1, 2.5f),
		RatRaceCatPaws::MakeStage(0.25f, 2, 2.0f),
		RatRaceCatPaws::MakeStage(0.50f, 2, 1.5f),
		RatRaceCatPaws::MakeStage(0.75f, 3, 1.0f),
	};

	SceneRoot = CreateDefaultSubobject<USceneComponent>(TEXT("SceneRoot"));
	SetRootComponent(SceneRoot);

	WarningMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("WarningMesh"));
	WarningMesh->SetupAttachment(SceneRoot);
	WarningMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	WarningMesh->SetCastShadow(false);
	WarningMesh->SetVisibility(false);

	ImpactMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("ImpactMesh"));
	ImpactMesh->SetupAttachment(SceneRoot);
	ImpactMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	ImpactMesh->SetCastShadow(false);
	ImpactMesh->SetVisibility(false);

	Hitbox = CreateDefaultSubobject<UBoxComponent>(TEXT("Hitbox"));
	Hitbox->SetupAttachment(SceneRoot);
	Hitbox->SetCollisionObjectType(ECC_WorldDynamic);
	Hitbox->SetCollisionResponseToAllChannels(ECR_Ignore);
	Hitbox->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);
	Hitbox->SetGenerateOverlapEvents(true);
	Hitbox->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Hitbox->OnComponentBeginOverlap.AddDynamic(this, &ARatRaceCatPawsHazard::HandleHitboxOverlap);

	static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeMesh(
		TEXT("/Engine/BasicShapes/Cube.Cube"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> ShapeMaterial(
		TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));

	if (CubeMesh.Succeeded())
	{
		CachedCubeMesh = CubeMesh.Object;
		WarningMesh->SetStaticMesh(CachedCubeMesh);
		ImpactMesh->SetStaticMesh(CachedCubeMesh);
	}

	if (ShapeMaterial.Succeeded())
	{
		SharedWarningMaterial = WarningMesh->CreateDynamicMaterialInstance(0, ShapeMaterial.Object);
		if (SharedWarningMaterial)
		{
			SharedWarningMaterial->SetVectorParameterValue(RatRaceCatPaws::ColorParam, RatRaceCatPaws::WarningColor);
		}
		SharedImpactMaterial = ImpactMesh->CreateDynamicMaterialInstance(0, ShapeMaterial.Object);
		if (SharedImpactMaterial)
		{
			SharedImpactMaterial->SetVectorParameterValue(RatRaceCatPaws::ColorParam, RatRaceCatPaws::ImpactColor);
		}
	}

	FRatRaceCatPawSlot Slot0;
	Slot0.WarningMesh = WarningMesh;
	Slot0.ImpactMesh = ImpactMesh;
	Slot0.Hitbox = Hitbox;
	PawSlots.Add(Slot0);
}

void ARatRaceCatPawsHazard::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	StopHazards();
	Super::EndPlay(EndPlayReason);
}

bool ARatRaceCatPawsHazard::StartHazards(
	const FVector& InArenaCenter,
	const FVector& InFloorSize,
	float InMaxSurfaceHeight,
	float InRoundDuration)
{
	StopHazards();

	if (!WarningMesh->GetStaticMesh() || !ImpactMesh->GetStaticMesh())
	{
		UE_LOG(LogTemp, Error, TEXT("Cat Paws: warning and impact meshes must be assigned."));
		return false;
	}

	UWorld* World = GetWorld();
	GameMode = World ? Cast<ARatRaceGameMode>(World->GetAuthGameMode()) : nullptr;
	if (!World || !GameMode.IsValid())
	{
		UE_LOG(LogTemp, Error, TEXT("Cat Paws: could not find the active RatRace game mode."));
		return false;
	}

	ArenaCenter = InArenaCenter;
	VisualHeight = FMath::Max(
		InMaxSurfaceHeight + RatRaceCatPaws::MeshHeightOffset,
		ArenaCenter.Z + RatRaceCatPaws::MeshHeightOffset);
	ArenaHalfSize = FVector2D(FMath::Abs(InFloorSize.X) * 0.5f, FMath::Abs(InFloorSize.Y) * 0.5f);
	const float SmallestWidth = FMath::Min(MinStrikeWidth, MaxStrikeWidth);
	if (ArenaHalfSize.X * 2.f < SmallestWidth || ArenaHalfSize.Y * 2.f < SmallestWidth)
	{
		UE_LOG(LogTemp, Error, TEXT("Cat Paws: arena floor is too small for the configured strike width."));
		return false;
	}

	SetActorLocation(ArenaCenter);
	EnsurePawPool(FMath::Clamp(MaxSimultaneousPaws, 1, 8));

	ConfiguredRoundDuration = FMath::Max(1.f, InRoundDuration);
	RoundStartTime = World->GetTimeSeconds();
	AttackCount = 0;
	WaveCount = 0;
	LastWaveSpawnedCount = 0;
	bRunning = true;
	ScheduleNextWave(FirstAttackDelay);
	return true;
}

void ARatRaceCatPawsHazard::StopHazards()
{
	bRunning = false;
	UWorld* World = GetWorld();
	if (World)
	{
		World->GetTimerManager().ClearTimer(WaveTimerHandle);
	}

	for (FRatRaceCatPawSlot& Slot : PawSlots)
	{
		if (World)
		{
			World->GetTimerManager().ClearTimer(Slot.StateTimerHandle);
		}
		Slot.State = ERatRaceCatPawState::Idle;
		if (Slot.Hitbox)
		{
			Slot.Hitbox->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		}
		if (Slot.WarningMesh)
		{
			Slot.WarningMesh->SetVisibility(false);
		}
		if (Slot.ImpactMesh)
		{
			Slot.ImpactMesh->SetVisibility(false);
		}
	}
}

bool ARatRaceCatPawsHazard::IsStrikeActive() const
{
	for (const FRatRaceCatPawSlot& Slot : PawSlots)
	{
		if (Slot.State == ERatRaceCatPawState::Striking)
		{
			return true;
		}
	}
	return false;
}

int32 ARatRaceCatPawsHazard::GetActivePawCount() const
{
	int32 Count = 0;
	for (const FRatRaceCatPawSlot& Slot : PawSlots)
	{
		if (Slot.State != ERatRaceCatPawState::Idle)
		{
			++Count;
		}
	}
	return Count;
}

int32 ARatRaceCatPawsHazard::GetTelegraphingPawCount() const
{
	int32 Count = 0;
	for (const FRatRaceCatPawSlot& Slot : PawSlots)
	{
		if (Slot.State == ERatRaceCatPawState::Telegraph)
		{
			++Count;
		}
	}
	return Count;
}

int32 ARatRaceCatPawsHazard::GetStrikingPawCount() const
{
	int32 Count = 0;
	for (const FRatRaceCatPawSlot& Slot : PawSlots)
	{
		if (Slot.State == ERatRaceCatPawState::Striking)
		{
			++Count;
		}
	}
	return Count;
}

float ARatRaceCatPawsHazard::GetInitialAttackInterval() const
{
	return DifficultyStages.IsEmpty() ? 2.5f : DifficultyStages[0].WaveInterval;
}

float ARatRaceCatPawsHazard::GetMinimumAttackInterval() const
{
	if (DifficultyStages.IsEmpty())
	{
		return 1.f;
	}

	float MinInterval = DifficultyStages[0].WaveInterval;
	for (const FRatRaceCatPawsStage& Stage : DifficultyStages)
	{
		MinInterval = FMath::Min(MinInterval, Stage.WaveInterval);
	}
	return MinInterval;
}

float ARatRaceCatPawsHazard::GetRoundProgress() const
{
#if !UE_BUILD_SHIPPING
	const float ForcedProgress = RatRaceCatPaws::CVarCatPawsForceProgress.GetValueOnGameThread();
	if (ForcedProgress >= 0.f)
	{
		return FMath::Clamp(ForcedProgress, 0.f, 1.f);
	}
#endif

	const UWorld* World = GetWorld();
	if (!World || ConfiguredRoundDuration <= 0.f)
	{
		return 0.f;
	}

	return FMath::Clamp(
		static_cast<float>((World->GetTimeSeconds() - RoundStartTime) / ConfiguredRoundDuration),
		0.f,
		1.f);
}

FRatRaceCatPawsStage ARatRaceCatPawsHazard::GetStageForProgress(float NormalizedProgress) const
{
	if (DifficultyStages.IsEmpty())
	{
		return RatRaceCatPaws::MakeStage(0.f, 1, 2.5f);
	}

	const float Clamped = FMath::Clamp(NormalizedProgress, 0.f, 1.f);
	const FRatRaceCatPawsStage* BestStage = &DifficultyStages[0];
	for (const FRatRaceCatPawsStage& Stage : DifficultyStages)
	{
		if (Clamped >= Stage.MinProgress && Stage.MinProgress >= BestStage->MinProgress)
		{
			BestStage = &Stage;
		}
	}
	return *BestStage;
}

int32 ARatRaceCatPawsHazard::GetCurrentWavePawCount() const
{
	return GetStageForProgress(GetRoundProgress()).PawsPerWave;
}

float ARatRaceCatPawsHazard::GetCurrentWaveInterval() const
{
	return GetStageForProgress(GetRoundProgress()).WaveInterval;
}

float ARatRaceCatPawsHazard::GetWaveTimerRemaining() const
{
	if (const UWorld* World = GetWorld())
	{
		return FMath::Max(0.f, World->GetTimerManager().GetTimerRemaining(WaveTimerHandle));
	}
	return 0.f;
}

float ARatRaceCatPawsHazard::GetAttackTimerRemaining() const
{
	const UWorld* World = GetWorld();
	if (!World)
	{
		return 0.f;
	}

	const FTimerManager& TimerManager = World->GetTimerManager();
	float Earliest = FLT_MAX;
	bool bFound = false;

	auto ConsiderTimer = [&TimerManager, &Earliest, &bFound](const FTimerHandle& Handle)
	{
		if (TimerManager.IsTimerActive(Handle))
		{
			const float Remaining = FMath::Max(0.f, TimerManager.GetTimerRemaining(Handle));
			if (!bFound || Remaining < Earliest)
			{
				Earliest = Remaining;
				bFound = true;
			}
		}
	};

	ConsiderTimer(WaveTimerHandle);
	for (const FRatRaceCatPawSlot& Slot : PawSlots)
	{
		ConsiderTimer(Slot.StateTimerHandle);
	}

	return bFound ? Earliest : 0.f;
}

bool ARatRaceCatPawsHazard::IsAttackTimerActive() const
{
	const UWorld* World = GetWorld();
	if (!World)
	{
		return false;
	}

	const FTimerManager& TimerManager = World->GetTimerManager();
	if (TimerManager.IsTimerActive(WaveTimerHandle))
	{
		return true;
	}

	for (const FRatRaceCatPawSlot& Slot : PawSlots)
	{
		if (TimerManager.IsTimerActive(Slot.StateTimerHandle))
		{
			return true;
		}
	}
	return false;
}

bool ARatRaceCatPawsHazard::IsPawSlotTelegraphing(int32 SlotIndex) const
{
	return PawSlots.IsValidIndex(SlotIndex) && PawSlots[SlotIndex].State == ERatRaceCatPawState::Telegraph;
}

bool ARatRaceCatPawsHazard::IsPawSlotStriking(int32 SlotIndex) const
{
	return PawSlots.IsValidIndex(SlotIndex) && PawSlots[SlotIndex].State == ERatRaceCatPawState::Striking;
}

UStaticMeshComponent* ARatRaceCatPawsHazard::GetPawWarningMesh(int32 SlotIndex) const
{
	return PawSlots.IsValidIndex(SlotIndex) ? PawSlots[SlotIndex].WarningMesh : nullptr;
}

UStaticMeshComponent* ARatRaceCatPawsHazard::GetPawImpactMesh(int32 SlotIndex) const
{
	return PawSlots.IsValidIndex(SlotIndex) ? PawSlots[SlotIndex].ImpactMesh : nullptr;
}

UBoxComponent* ARatRaceCatPawsHazard::GetPawHitbox(int32 SlotIndex) const
{
	return PawSlots.IsValidIndex(SlotIndex) ? PawSlots[SlotIndex].Hitbox : nullptr;
}

FVector ARatRaceCatPawsHazard::GetPawCenter(int32 SlotIndex) const
{
	if (!PawSlots.IsValidIndex(SlotIndex))
	{
		return ArenaCenter;
	}
	return FVector(PawSlots[SlotIndex].Center.X, PawSlots[SlotIndex].Center.Y, ArenaCenter.Z);
}

float ARatRaceCatPawsHazard::ComputeCurrentSafeAreaFraction() const
{
	return EvaluateSafeAreaFraction(FVector2D::ZeroVector, FVector2D(-1.f, -1.f), nullptr);
}

void ARatRaceCatPawsHazard::SetRoundElapsedTimeForTesting(float ElapsedSeconds)
{
	if (const UWorld* World = GetWorld())
	{
		RoundStartTime = World->GetTimeSeconds() - FMath::Max(0.f, ElapsedSeconds);
	}
}

void ARatRaceCatPawsHazard::EnsurePawPool(int32 DesiredCount)
{
	if (PawSlots.IsEmpty())
	{
		FRatRaceCatPawSlot Slot0;
		Slot0.WarningMesh = WarningMesh;
		Slot0.ImpactMesh = ImpactMesh;
		Slot0.Hitbox = Hitbox;
		PawSlots.Add(Slot0);
	}

	// Ensure shared materials exist even if a derived Blueprint replaced meshes or materials.
	if (!SharedWarningMaterial && WarningMesh)
	{
		SharedWarningMaterial = Cast<UMaterialInstanceDynamic>(WarningMesh->GetMaterial(0));
	}
	if (!SharedImpactMaterial && ImpactMesh)
	{
		SharedImpactMaterial = Cast<UMaterialInstanceDynamic>(ImpactMesh->GetMaterial(0));
	}
	UStaticMesh* MeshAsset = CachedCubeMesh ? CachedCubeMesh.Get() : (WarningMesh ? WarningMesh->GetStaticMesh().Get() : nullptr);

	for (int32 SlotIndex = PawSlots.Num(); SlotIndex < DesiredCount; ++SlotIndex)
	{
		FRatRaceCatPawSlot NewSlot;

		UStaticMeshComponent* NewWarning = NewObject<UStaticMeshComponent>(
			this,
			*FString::Printf(TEXT("WarningMesh_%d"), SlotIndex));
		NewWarning->SetupAttachment(SceneRoot);
		NewWarning->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		NewWarning->SetCastShadow(false);
		NewWarning->SetVisibility(false);
		if (MeshAsset)
		{
			NewWarning->SetStaticMesh(MeshAsset);
		}
		if (SharedWarningMaterial)
		{
			NewWarning->SetMaterial(0, SharedWarningMaterial);
		}
		NewWarning->RegisterComponent();
		AddInstanceComponent(NewWarning);

		UStaticMeshComponent* NewImpact = NewObject<UStaticMeshComponent>(
			this,
			*FString::Printf(TEXT("ImpactMesh_%d"), SlotIndex));
		NewImpact->SetupAttachment(SceneRoot);
		NewImpact->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		NewImpact->SetCastShadow(false);
		NewImpact->SetVisibility(false);
		if (MeshAsset)
		{
			NewImpact->SetStaticMesh(MeshAsset);
		}
		if (SharedImpactMaterial)
		{
			NewImpact->SetMaterial(0, SharedImpactMaterial);
		}
		NewImpact->RegisterComponent();
		AddInstanceComponent(NewImpact);

		UBoxComponent* NewHitbox = NewObject<UBoxComponent>(
			this,
			*FString::Printf(TEXT("Hitbox_%d"), SlotIndex));
		NewHitbox->SetupAttachment(SceneRoot);
		NewHitbox->SetCollisionObjectType(ECC_WorldDynamic);
		NewHitbox->SetCollisionResponseToAllChannels(ECR_Ignore);
		NewHitbox->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);
		NewHitbox->SetGenerateOverlapEvents(true);
		NewHitbox->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		NewHitbox->OnComponentBeginOverlap.AddDynamic(this, &ARatRaceCatPawsHazard::HandleHitboxOverlap);
		NewHitbox->RegisterComponent();
		AddInstanceComponent(NewHitbox);

		NewSlot.WarningMesh = NewWarning;
		NewSlot.ImpactMesh = NewImpact;
		NewSlot.Hitbox = NewHitbox;
		PawSlots.Add(NewSlot);
	}
}

void ARatRaceCatPawsHazard::ScheduleNextWave(float Delay)
{
	if (bRunning)
	{
		GetWorldTimerManager().SetTimer(
			WaveTimerHandle,
			this,
			&ARatRaceCatPawsHazard::SpawnWave,
			FMath::Max(0.05f, Delay),
			false);
	}
}

void ARatRaceCatPawsHazard::SpawnWave()
{
	if (!bRunning)
	{
		return;
	}

	const FRatRaceCatPawsStage Stage = GetStageForProgress(GetRoundProgress());
	const int32 MaxAllowedPaws = FMath::Clamp(MaxSimultaneousPaws, 1, PawSlots.Num());
	const int32 AvailableCapacity = FMath::Max(0, MaxAllowedPaws - GetActivePawCount());
	const int32 TargetCount = FMath::Min(FMath::Max(1, Stage.PawsPerWave), AvailableCapacity);

	TArray<int32> WaveSlots;
	WaveSlots.Reserve(TargetCount);

	for (int32 PawIndex = 0; PawIndex < TargetCount; ++PawIndex)
	{
		const int32 SlotIndex = FindIdleSlotIndex();
		if (SlotIndex == INDEX_NONE)
		{
			break;
		}

		if (!TryPlacePawSlot(SlotIndex, WaveSlots))
		{
			// Arena is too crowded for another paw without breaking safe dodge space.
			break;
		}

		FRatRaceCatPawSlot& Slot = PawSlots[SlotIndex];
		Slot.State = ERatRaceCatPawState::Telegraph;
		Slot.Hitbox->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Slot.ImpactMesh->SetVisibility(false);
		Slot.WarningMesh->SetVisibility(true);

		FTimerDelegate ActivateDelegate;
		ActivateDelegate.BindUObject(this, &ARatRaceCatPawsHazard::ActivatePawStrike, SlotIndex);
		GetWorldTimerManager().SetTimer(
			Slot.StateTimerHandle,
			ActivateDelegate,
			TelegraphDuration,
			false);

		WaveSlots.Add(SlotIndex);
	}

	LastWaveSpawnedCount = WaveSlots.Num();
	++WaveCount;
	ScheduleNextWave(Stage.WaveInterval);
}

void ARatRaceCatPawsHazard::ActivatePawStrike(int32 SlotIndex)
{
	if (!bRunning || !PawSlots.IsValidIndex(SlotIndex))
	{
		return;
	}

	FRatRaceCatPawSlot& Slot = PawSlots[SlotIndex];
	if (Slot.State != ERatRaceCatPawState::Telegraph)
	{
		return;
	}

	Slot.State = ERatRaceCatPawState::Striking;
	Slot.WarningMesh->SetVisibility(false);
	Slot.ImpactMesh->SetVisibility(true);
	Slot.Hitbox->SetCollisionEnabled(ECollisionEnabled::QueryOnly);

	// Enabling overlap may synchronously eliminate the final survivor and stop hazards.
	if (!bRunning || Slot.State != ERatRaceCatPawState::Striking)
	{
		return;
	}

	FTimerDelegate EndDelegate;
	EndDelegate.BindUObject(this, &ARatRaceCatPawsHazard::EndPawStrike, SlotIndex);
	GetWorldTimerManager().SetTimer(
		Slot.StateTimerHandle,
		EndDelegate,
		ActiveDuration,
		false);
}

void ARatRaceCatPawsHazard::EndPawStrike(int32 SlotIndex)
{
	if (!PawSlots.IsValidIndex(SlotIndex))
	{
		return;
	}

	FRatRaceCatPawSlot& Slot = PawSlots[SlotIndex];
	if (Slot.State != ERatRaceCatPawState::Striking)
	{
		return;
	}

	Slot.State = ERatRaceCatPawState::Idle;
	Slot.Hitbox->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Slot.ImpactMesh->SetVisibility(false);
	Slot.WarningMesh->SetVisibility(false);

	if (bRunning)
	{
		++AttackCount;
	}
}

bool ARatRaceCatPawsHazard::TryPlacePawSlot(int32 SlotIndex, const TArray<int32>& WaveSlots)
{
	if (!PawSlots.IsValidIndex(SlotIndex))
	{
		return false;
	}

	const float LengthMin = FMath::Min(MinStrikeLength, MaxStrikeLength);
	const float LengthMax = FMath::Max(MinStrikeLength, MaxStrikeLength);
	const float WidthMin = FMath::Min(MinStrikeWidth, MaxStrikeWidth);
	const float WidthMax = FMath::Max(MinStrikeWidth, MaxStrikeWidth);

	bool bFoundCandidate = false;
	float BestScore = -FLT_MAX;
	FVector2D BestCenter = FVector2D::ZeroVector;
	FVector2D BestHalfExtent = FVector2D::ZeroVector;
	int32 ValidCandidatesFound = 0;

	// Always allow a lone paw on minimal custom arenas; additional simultaneous paws must preserve dodge room.
	const bool bAllowFallbackLonePaw = WaveSlots.IsEmpty() && GetActivePawCount() == 0;
	FVector2D FallbackCenter = FVector2D::ZeroVector;
	FVector2D FallbackHalfExtent = FVector2D::ZeroVector;
	bool bHasFallback = false;

	for (int32 Attempt = 0; Attempt < RatRaceCatPaws::PlacementMaxAttempts; ++Attempt)
	{
		const bool bAlongX = FMath::RandBool();
		const bool bPositiveSide = FMath::RandBool();
		const float MaxLength = bAlongX ? ArenaHalfSize.X * 2.f : ArenaHalfSize.Y * 2.f;
		const float MaxWidth = bAlongX ? ArenaHalfSize.Y * 2.f : ArenaHalfSize.X * 2.f;
		const float Length = FMath::Min(FMath::FRandRange(LengthMin, LengthMax), MaxLength);
		const float Width = FMath::Min(FMath::FRandRange(WidthMin, WidthMax), MaxWidth);

		float X = ArenaCenter.X;
		float Y = ArenaCenter.Y;
		if (bAlongX)
		{
			const float LateralLimit = FMath::Max(0.f, ArenaHalfSize.Y - Width * 0.5f);
			X += bPositiveSide ? ArenaHalfSize.X - Length * 0.5f : -ArenaHalfSize.X + Length * 0.5f;
			Y += FMath::FRandRange(-LateralLimit, LateralLimit);
		}
		else
		{
			const float LateralLimit = FMath::Max(0.f, ArenaHalfSize.X - Width * 0.5f);
			Y += bPositiveSide ? ArenaHalfSize.Y - Length * 0.5f : -ArenaHalfSize.Y + Length * 0.5f;
			X += FMath::FRandRange(-LateralLimit, LateralLimit);
		}

		const FVector2D CandidateCenter(X, Y);
		const FVector2D CandidateHalf((bAlongX ? Length : Width) * 0.5f, (bAlongX ? Width : Length) * 0.5f);
		const float CandidateArea = FMath::Max(1.f, (CandidateHalf.X * 2.f) * (CandidateHalf.Y * 2.f));

		if (!bHasFallback)
		{
			FallbackCenter = CandidateCenter;
			FallbackHalfExtent = CandidateHalf;
			bHasFallback = true;
		}

		// Prevent stacking paws on top of each other within the same wave.
		bool bTooMuchSameWaveOverlap = false;
		for (const int32 ExistingIdx : WaveSlots)
		{
			const FRatRaceCatPawSlot& Existing = PawSlots[ExistingIdx];
			const float OverlapArea = RatRaceCatPaws::ComputeRectOverlapArea(
				CandidateCenter, CandidateHalf, Existing.Center, Existing.HalfExtent);
			if (OverlapArea / CandidateArea > RatRaceCatPaws::MaxSameWaveOverlapRatio)
			{
				bTooMuchSameWaveOverlap = true;
				break;
			}
		}
		if (bTooMuchSameWaveOverlap)
		{
			continue;
		}

		const float SafeAllFraction = EvaluateSafeAreaFraction(CandidateCenter, CandidateHalf, nullptr);
		const float SafeWaveFraction = EvaluateSafeAreaFraction(CandidateCenter, CandidateHalf, &WaveSlots);
		if (SafeAllFraction < MinSafeAreaFraction || SafeWaveFraction < MinWaveSafeAreaFraction)
		{
			continue;
		}

		float OverlapWithAllActive = 0.f;
		for (const FRatRaceCatPawSlot& Existing : PawSlots)
		{
			if (Existing.State != ERatRaceCatPawState::Idle)
			{
				OverlapWithAllActive += RatRaceCatPaws::ComputeRectOverlapArea(
					CandidateCenter, CandidateHalf, Existing.Center, Existing.HalfExtent) / CandidateArea;
			}
		}

		const float Score = SafeAllFraction - 0.5f * OverlapWithAllActive;
		if (!bFoundCandidate || Score > BestScore)
		{
			BestScore = Score;
			BestCenter = CandidateCenter;
			BestHalfExtent = CandidateHalf;
			bFoundCandidate = true;
		}

		++ValidCandidatesFound;
		if (ValidCandidatesFound >= RatRaceCatPaws::PlacementEvaluateBestOf)
		{
			break;
		}
	}

	if (!bFoundCandidate)
	{
		if (!bAllowFallbackLonePaw || !bHasFallback)
		{
			return false;
		}
		BestCenter = FallbackCenter;
		BestHalfExtent = FallbackHalfExtent;
	}

	ApplySlotGeometry(PawSlots[SlotIndex], BestCenter, BestHalfExtent);
	return true;
}

void ARatRaceCatPawsHazard::ApplySlotGeometry(
	FRatRaceCatPawSlot& Slot,
	const FVector2D& Center,
	const FVector2D& HalfExtent) const
{
	Slot.Center = Center;
	Slot.HalfExtent = HalfExtent;

	const float LocalX = Center.X - ArenaCenter.X;
	const float LocalY = Center.Y - ArenaCenter.Y;
	const float SizeX = HalfExtent.X * 2.f;
	const float SizeY = HalfExtent.Y * 2.f;
	const FVector MeshScale(
		SizeX / RatRaceCatPaws::BasicShapeSize,
		SizeY / RatRaceCatPaws::BasicShapeSize,
		RatRaceCatPaws::MeshHeightScale);

	const float VisualHeightOffset = VisualHeight - ArenaCenter.Z;
	Slot.WarningMesh->SetRelativeLocation(FVector(LocalX, LocalY, VisualHeightOffset));
	Slot.ImpactMesh->SetRelativeLocation(FVector(LocalX, LocalY, VisualHeightOffset));
	Slot.WarningMesh->SetRelativeScale3D(MeshScale);
	Slot.ImpactMesh->SetRelativeScale3D(MeshScale);
	Slot.Hitbox->SetRelativeLocation(FVector(LocalX, LocalY, RatRaceCatPaws::HitboxCenterHeight));
	Slot.Hitbox->SetBoxExtent(FVector(
		HalfExtent.X,
		HalfExtent.Y,
		RatRaceCatPaws::HitboxHalfHeight));
}

float ARatRaceCatPawsHazard::EvaluateSafeAreaFraction(
	const FVector2D& CandidateCenter,
	const FVector2D& CandidateHalfExtent,
	const TArray<int32>* OnlySlots) const
{
	const float InsetX = FMath::Min(120.f, ArenaHalfSize.X * 0.25f);
	const float InsetY = FMath::Min(120.f, ArenaHalfSize.Y * 0.25f);
	const float SpanX = FMath::Max(0.f, ArenaHalfSize.X - InsetX);
	const float SpanY = FMath::Max(0.f, ArenaHalfSize.Y - InsetY);
	const bool bHasCandidate = CandidateHalfExtent.X > 0.f && CandidateHalfExtent.Y > 0.f;

	int32 TotalSamples = 0;
	int32 SafeSamples = 0;

	for (int32 IX = 0; IX < RatRaceCatPaws::SafeGridSamplesX; ++IX)
	{
		const float AlphaX = RatRaceCatPaws::SafeGridSamplesX > 1
			? (static_cast<float>(IX) / static_cast<float>(RatRaceCatPaws::SafeGridSamplesX - 1)) * 2.f - 1.f
			: 0.f;
		const float SampleX = ArenaCenter.X + AlphaX * SpanX;

		for (int32 IY = 0; IY < RatRaceCatPaws::SafeGridSamplesY; ++IY)
		{
			const float AlphaY = RatRaceCatPaws::SafeGridSamplesY > 1
				? (static_cast<float>(IY) / static_cast<float>(RatRaceCatPaws::SafeGridSamplesY - 1)) * 2.f - 1.f
				: 0.f;
			const float SampleY = ArenaCenter.Y + AlphaY * SpanY;
			const FVector2D SamplePoint(SampleX, SampleY);

			++TotalSamples;

			bool bCovered = bHasCandidate
				&& RatRaceCatPaws::IsPointInsideRect(SamplePoint, CandidateCenter, CandidateHalfExtent);

			if (!bCovered)
			{
				if (OnlySlots)
				{
					for (const int32 SlotIdx : *OnlySlots)
					{
						if (PawSlots.IsValidIndex(SlotIdx)
							&& RatRaceCatPaws::IsPointInsideRect(SamplePoint, PawSlots[SlotIdx].Center, PawSlots[SlotIdx].HalfExtent))
						{
							bCovered = true;
							break;
						}
					}
				}
				else
				{
					for (const FRatRaceCatPawSlot& Slot : PawSlots)
					{
						if (Slot.State != ERatRaceCatPawState::Idle
							&& RatRaceCatPaws::IsPointInsideRect(SamplePoint, Slot.Center, Slot.HalfExtent))
						{
							bCovered = true;
							break;
						}
					}
				}
			}

			if (!bCovered)
			{
				++SafeSamples;
			}
		}
	}

	return TotalSamples > 0 ? (static_cast<float>(SafeSamples) / static_cast<float>(TotalSamples)) : 0.f;
}

int32 ARatRaceCatPawsHazard::FindIdleSlotIndex() const
{
	const int32 MaxAllowed = FMath::Clamp(MaxSimultaneousPaws, 1, PawSlots.Num());
	for (int32 Index = 0; Index < MaxAllowed; ++Index)
	{
		if (PawSlots[Index].State == ERatRaceCatPawState::Idle)
		{
			return Index;
		}
	}
	return INDEX_NONE;
}

int32 ARatRaceCatPawsHazard::FindSlotIndexByHitbox(const UPrimitiveComponent* Component) const
{
	for (int32 Index = 0; Index < PawSlots.Num(); ++Index)
	{
		if (PawSlots[Index].Hitbox == Component)
		{
			return Index;
		}
	}
	return INDEX_NONE;
}

void ARatRaceCatPawsHazard::HandleHitboxOverlap(
	UPrimitiveComponent* OverlappedComponent,
	AActor* OtherActor,
	UPrimitiveComponent* OtherComponent,
	int32 OtherBodyIndex,
	bool bFromSweep,
	const FHitResult& SweepResult)
{
	if (!bRunning || !OverlappedComponent || !OtherActor)
	{
		return;
	}

	const int32 SlotIndex = FindSlotIndexByHitbox(OverlappedComponent);
	if (SlotIndex == INDEX_NONE || PawSlots[SlotIndex].State != ERatRaceCatPawState::Striking)
	{
		return;
	}

	ARatRaceCharacter* Rat = Cast<ARatRaceCharacter>(OtherActor);
	ARatRaceGameMode* CurrentGameMode = GameMode.Get();
	if (Rat && Rat->GetController() && CurrentGameMode)
	{
		CurrentGameMode->EliminatePlayerForRound(Rat->GetController());
	}
}
