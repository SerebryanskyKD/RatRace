#include "RatRacePlagueMode.h"

#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "RatRaceArenaBuilder.h"
#include "RatRaceCharacter.h"
#include "RatRacePlayerController.h"
#include "RatRaceRotation.h"
#include "RatRaceTailComponent.h"
#include "TimerManager.h"

namespace RatRacePlagueVisual
{
	// Visually distinct quarantine-crate palette while preserving bright player rat colors.
	const FLinearColor FloorColor(0.18f, 0.21f, 0.17f);
	const FLinearColor PrimaryPlatformColor(0.62f, 0.50f, 0.24f);
	const FLinearColor SecondaryPlatformColor(0.30f, 0.45f, 0.27f);
}

ARatRacePlagueMode::ARatRacePlagueMode()
{
	RoundTitle = FText::FromString(TEXT("Plague Rat"));
	RoundRulesText = FText::FromString(TEXT("30s round! The plagued rat is 20% faster. Bite another rat (E / RT) to pass the plague. Whoever is plagued at 0s loses; healthy rats earn 1 point."));
	ControlsHintText = FText::FromString(TEXT("Move: Left Stick / WASD  |  Jump: A / Space  |  Bite / Grab: RT / E  |  Pause: Start / Esc"));

	RoundDuration = 30.f;

	// Spread 8 safe open-floor spawn candidates around the arena (all clear of ArenaBuilder platforms)
	// so each round places players in randomized parts of the arena per the GDD.
	SpawnPoints = {
		FVector(-600.f, -900.f, 0.f),
		FVector(-600.f, 900.f, 0.f),
		FVector(600.f, -900.f, 0.f),
		FVector(600.f, 900.f, 0.f),
		FVector(-450.f, -550.f, 0.f),
		FVector(-450.f, 550.f, 0.f),
		FVector(450.f, -550.f, 0.f),
		FVector(450.f, 550.f, 0.f),
	};
}

FName ARatRacePlagueMode::GetMiniGameId() const
{
	return RatRaceMiniGames::PlagueRatId();
}

void ARatRacePlagueMode::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	if (IsMatchPaused() || IsReturningToMainMenu() || TransferFlashRemaining <= 0.f)
	{
		return;
	}

	TransferFlashRemaining = FMath::Max(0.f, TransferFlashRemaining - DeltaSeconds);
	if (AController* ActivePlague = PlagueController.Get())
	{
		if (ARatRaceCharacter* PlagueRat = Cast<ARatRaceCharacter>(ActivePlague->GetPawn()))
		{
			const float Alpha = TransferFlashDuration > 0.f
				? FMath::Clamp(TransferFlashRemaining / TransferFlashDuration, 0.f, 1.f)
				: 0.f;
			PlagueRat->SetPlagueTransferFlash(Alpha);
		}
	}
}

void ARatRacePlagueMode::ConfigureArenaBuilder(ARatRaceArenaBuilder* Builder) const
{
	if (Builder)
	{
		Builder->ApplyVisualTheme(
			RatRacePlagueVisual::FloorColor,
			RatRacePlagueVisual::PrimaryPlatformColor,
			RatRacePlagueVisual::SecondaryPlatformColor);
	}
}

void ARatRacePlagueMode::ShuffleSpawnOrder()
{
	const int32 PointCount = SpawnPoints.Num();
	RoundSpawnOrder.Reset(PointCount);
	for (int32 Index = 0; Index < PointCount; ++Index)
	{
		RoundSpawnOrder.Add(Index);
	}

	for (int32 Index = PointCount - 1; Index > 0; --Index)
	{
		const int32 SwapIndex = FMath::RandRange(0, Index);
		if (SwapIndex != Index)
		{
			RoundSpawnOrder.Swap(Index, SwapIndex);
		}
	}
}

FTransform ARatRacePlagueMode::GetSpawnTransform(int32 PlayerIndex) const
{
	if (RoundSpawnOrder.IsValidIndex(PlayerIndex))
	{
		return Super::GetSpawnTransform(RoundSpawnOrder[PlayerIndex]);
	}

	return Super::GetSpawnTransform(PlayerIndex);
}

void ARatRacePlagueMode::ResetPlayersForRound()
{
	ClearAllPlagueAndStunState(/*bClearLastLoser=*/true);
	ShuffleSpawnOrder();
	Super::ResetPlayersForRound();
}

void ARatRacePlagueMode::OnMatchReset()
{
	ClearAllPlagueAndStunState(/*bClearLastLoser=*/true);
	TransferCount = 0;
}

bool ARatRacePlagueMode::BeginRoundGameplay()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return false;
	}

	TArray<APlayerController*> Candidates;
	for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
	{
		APlayerController* PC = It->Get();
		if (PC && Cast<ARatRaceCharacter>(PC->GetPawn()) && !IsPlayerEliminated(PC))
		{
			Candidates.Add(PC);
		}
	}

	if (Candidates.Num() < 2)
	{
		return false;
	}

	AController* InitialPlague = nullptr;
	if (ForcedNextRoundPlaguePlayerIndex != INDEX_NONE)
	{
		const int32 DesiredIndex = ForcedNextRoundPlaguePlayerIndex;
		ForcedNextRoundPlaguePlayerIndex = INDEX_NONE;
		for (APlayerController* Candidate : Candidates)
		{
			if (GetPlayerIndex(Candidate) == DesiredIndex)
			{
				InitialPlague = Candidate;
				break;
			}
		}
	}

	if (!InitialPlague)
	{
		InitialPlague = Candidates[FMath::RandRange(0, Candidates.Num() - 1)];
	}

	ApplyPlagueToController(InitialPlague, /*bApplyStunAndCooldown=*/false);
	return true;
}

void ARatRacePlagueMode::EndRoundGameplay()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(StunTimerHandle);
		World->GetTimerManager().ClearTimer(BiteCooldownTimerHandle);
	}

	ClearStunState();
	TransferFlashRemaining = 0.f;
}

void ARatRacePlagueMode::OnBeforeAwardRoundPoints()
{
	LastRoundLoserPlayerIndex = INDEX_NONE;
	if (AController* FinalPlague = PlagueController.Get())
	{
		LastRoundLoserPlayerIndex = GetPlayerIndex(FinalPlague);
		MarkPlayerEliminatedWithoutEndingRound(FinalPlague);
	}

	ClearAllPlagueAndStunState(/*bClearLastLoser=*/false);
}

bool ARatRacePlagueMode::TryPlagueBite(AController* AttackerController)
{
	if (GetMatchPhase() != ERatRaceMatchPhase::Playing
		|| IsMatchPaused()
		|| IsReturningToMainMenu()
		|| !AttackerController
		|| AttackerController != PlagueController.Get()
		|| IsPlayerEliminated(AttackerController)
		|| IsPlayerStunned(AttackerController)
		|| IsBiteOnCooldown())
	{
		return false;
	}

	ARatRaceCharacter* AttackerRat = Cast<ARatRaceCharacter>(AttackerController->GetPawn());
	UWorld* World = GetWorld();
	if (!AttackerRat || !World)
	{
		return false;
	}

	const FVector AttackerLocation = AttackerRat->GetActorLocation();
	const float BiteRadiusSq = FMath::Square(FMath::Max(0.f, BiteRadius));

	AController* ClosestTarget = nullptr;
	float ClosestDistanceSq = BiteRadiusSq;

	for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
	{
		APlayerController* Candidate = It->Get();
		if (!Candidate || Candidate == AttackerController || IsPlayerEliminated(Candidate))
		{
			continue;
		}

		ARatRaceCharacter* CandidateRat = Cast<ARatRaceCharacter>(Candidate->GetPawn());
		if (!CandidateRat)
		{
			continue;
		}

		const float DistanceSq = FVector::DistSquared(AttackerLocation, CandidateRat->GetActorLocation());
		if (DistanceSq <= ClosestDistanceSq)
		{
			ClosestDistanceSq = DistanceSq;
			ClosestTarget = Candidate;
		}
	}

	if (!ClosestTarget)
	{
		return false;
	}

	// Release any active tail grabs on both participants before transferring roles.
	if (URatRaceTailComponent* AttackerTail = AttackerRat->GetTail())
	{
		AttackerTail->Release();
	}
	if (ARatRaceCharacter* TargetRat = Cast<ARatRaceCharacter>(ClosestTarget->GetPawn()))
	{
		if (URatRaceTailComponent* TargetTail = TargetRat->GetTail())
		{
			TargetTail->Release();
		}
	}

	ApplyPlagueToController(ClosestTarget, /*bApplyStunAndCooldown=*/true);
	++TransferCount;
	return true;
}

bool ARatRacePlagueMode::HandleInteractActionStarted(ARatRacePlayerController* Controller)
{
	if (!Controller)
	{
		return false;
	}

	if (IsPlayerStunned(Controller))
	{
		return true;
	}

	if (IsPlaguePlayer(Controller))
	{
		TryPlagueBite(Controller);
		// Always consume interact press for the plague rat so it never falls through to tail grab.
		return true;
	}

	return false;
}

bool ARatRacePlagueMode::CanPlayerUseTailGrab(const AController* Controller) const
{
	return !IsPlayerEliminated(Controller)
		&& !IsPlaguePlayer(Controller)
		&& !IsPlayerStunned(Controller);
}

bool ARatRacePlagueMode::CanPlayerMoveOrJump(const AController* Controller) const
{
	return !IsPlayerEliminated(Controller) && !IsPlayerStunned(Controller);
}

int32 ARatRacePlagueMode::GetPlaguePlayerIndex() const
{
	const AController* ActivePlague = PlagueController.Get();
	return ActivePlague ? GetPlayerIndex(ActivePlague) : INDEX_NONE;
}

bool ARatRacePlagueMode::IsPlaguePlayer(const AController* Controller) const
{
	return Controller != nullptr && PlagueController.Get() == Controller;
}

bool ARatRacePlagueMode::IsPlayerIndexPlague(int32 PlayerIndex) const
{
	return PlayerIndex >= 0 && PlayerIndex == GetPlaguePlayerIndex();
}

bool ARatRacePlagueMode::IsPlayerStunned(const AController* Controller) const
{
	return Controller != nullptr && StunnedController.Get() == Controller;
}

bool ARatRacePlagueMode::IsPlayerIndexStunned(int32 PlayerIndex) const
{
	const AController* ActiveStunned = StunnedController.Get();
	return ActiveStunned && PlayerIndex >= 0 && GetPlayerIndex(ActiveStunned) == PlayerIndex;
}

float ARatRacePlagueMode::GetStunTimeRemaining() const
{
	const UWorld* World = GetWorld();
	return World ? FMath::Max(0.f, World->GetTimerManager().GetTimerRemaining(StunTimerHandle)) : 0.f;
}

bool ARatRacePlagueMode::IsBiteOnCooldown() const
{
	const UWorld* World = GetWorld();
	return World && World->GetTimerManager().IsTimerActive(BiteCooldownTimerHandle);
}

float ARatRacePlagueMode::GetBiteCooldownRemaining() const
{
	const UWorld* World = GetWorld();
	return World ? FMath::Max(0.f, World->GetTimerManager().GetTimerRemaining(BiteCooldownTimerHandle)) : 0.f;
}

FString ARatRacePlagueMode::BuildRoundResultsSummary() const
{
	if (LastRoundLoserPlayerIndex != INDEX_NONE)
	{
		return FString::Printf(
			TEXT("P%d succumbed to the plague! Healthy rats earn +1 pt"),
			LastRoundLoserPlayerIndex + 1);
	}

	return Super::BuildRoundResultsSummary();
}

void ARatRacePlagueMode::PopulateModeHudState(FRatRaceMatchHudState& State) const
{
	const int32 PlagueIdx = GetPlaguePlayerIndex();
	if (State.Phase == ERatRaceMatchPhase::Countdown)
	{
		State.ModeStatusText = TEXT("Selecting Plague Rat...");
	}
	else if (State.Phase == ERatRaceMatchPhase::Playing && PlagueIdx != INDEX_NONE)
	{
		State.ModeStatusText = IsPlayerIndexStunned(PlagueIdx)
			? FString::Printf(TEXT("Plague: P%d (Stunned)"), PlagueIdx + 1)
			: FString::Printf(TEXT("Plague: P%d"), PlagueIdx + 1);
	}
	else if (State.Phase == ERatRaceMatchPhase::RoundResults && LastRoundLoserPlayerIndex != INDEX_NONE)
	{
		State.ModeStatusText = FString::Printf(TEXT("Plague Out: P%d"), LastRoundLoserPlayerIndex + 1);
	}
	else if (State.Phase == ERatRaceMatchPhase::MatchResults)
	{
		State.ModeStatusText = TEXT("Plague Rat");
	}

	for (FRatRacePlayerHudInfo& PlayerInfo : State.Players)
	{
		PlayerInfo.bIsPlague = IsPlayerIndexPlague(PlayerInfo.PlayerIndex);
		PlayerInfo.bIsStunned = IsPlayerIndexStunned(PlayerInfo.PlayerIndex);
	}
}

void ARatRacePlagueMode::ApplyPlagueToController(AController* NewPlagueController, bool bApplyStunAndCooldown)
{
	// Clear plague & speed modifier from the previous plague rat (if any).
	if (AController* OldPlague = PlagueController.Get())
	{
		if (ARatRaceCharacter* OldRat = Cast<ARatRaceCharacter>(OldPlague->GetPawn()))
		{
			OldRat->SetPlagueInfected(false);
			OldRat->SetSpeedMultiplier(1.f);
		}
	}

	ClearStunState();

	PlagueController = NewPlagueController;
	ARatRaceCharacter* NewRat = NewPlagueController ? Cast<ARatRaceCharacter>(NewPlagueController->GetPawn()) : nullptr;
	if (!NewRat)
	{
		return;
	}

	// Ensure the new plague rat drops any tail grab it was holding.
	if (URatRaceTailComponent* Tail = NewRat->GetTail())
	{
		Tail->Release();
	}

	NewRat->SetPlagueInfected(true);
	NewRat->SetSpeedMultiplier(PlagueSpeedMultiplier);

	UWorld* World = GetWorld();
	if (bApplyStunAndCooldown)
	{
		if (TransferFlashDuration > 0.f)
		{
			TransferFlashRemaining = TransferFlashDuration;
			NewRat->SetPlagueTransferFlash(1.f);
		}

		if (BiteStunDuration > 0.f && World)
		{
			StunnedController = NewPlagueController;
			NewRat->SetPlagueStunned(true);
			World->GetTimerManager().SetTimer(
				StunTimerHandle,
				this,
				&ARatRacePlagueMode::ClearStunState,
				BiteStunDuration,
				false);
		}

		if (BiteCooldownDuration > 0.f && World)
		{
			World->GetTimerManager().SetTimer(
				BiteCooldownTimerHandle,
				this,
				&ARatRacePlagueMode::HandleBiteCooldownFinished,
				BiteCooldownDuration,
				false);
		}
	}
}

void ARatRacePlagueMode::ClearStunState()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(StunTimerHandle);
	}

	if (AController* PreviouslyStunned = StunnedController.Get())
	{
		if (ARatRaceCharacter* StunnedRat = Cast<ARatRaceCharacter>(PreviouslyStunned->GetPawn()))
		{
			StunnedRat->SetPlagueStunned(false);
		}
	}
	StunnedController.Reset();
}

void ARatRacePlagueMode::HandleBiteCooldownFinished()
{
	// Timer expiration itself clears IsBiteOnCooldown().
}

void ARatRacePlagueMode::ClearAllPlagueAndStunState(bool bClearLastLoser)
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(StunTimerHandle);
		World->GetTimerManager().ClearTimer(BiteCooldownTimerHandle);

		for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
		{
			if (APlayerController* PC = It->Get())
			{
				if (ARatRaceCharacter* Rat = Cast<ARatRaceCharacter>(PC->GetPawn()))
				{
					Rat->ClearPlagueVisualAndMovementState();
				}
			}
		}
	}

	PlagueController.Reset();
	StunnedController.Reset();
	TransferFlashRemaining = 0.f;
	if (bClearLastLoser)
	{
		LastRoundLoserPlayerIndex = INDEX_NONE;
	}
}
