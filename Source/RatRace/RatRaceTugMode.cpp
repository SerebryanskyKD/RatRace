#include "RatRaceTugMode.h"

#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "RatRaceRotation.h"
#include "RatRaceTugArena.h"

namespace
{
	constexpr float StartProgress = 2.45f;
	constexpr float OuterLimit = 2.77f;
	constexpr float InnerLimit = 0.23f;
	constexpr float PlayerFallDuration = 0.68f;
	const TCHAR* PadLabels[] = { TEXT("X"), TEXT("Y"), TEXT("A") };
}

ARatRaceTugMode::ARatRaceTugMode()
{
	ArenaBuilderClass = ARatRaceTugArena::StaticClass();
	RoundDuration = 30.f;
	RoundTitle = FText::FromString(TEXT("Tug of War"));
	RoundRulesText = FText::FromString(TEXT("Hit your prompts to move outward. The two inner sections fall. Survive to earn 1 point."));
	ControlsHintText = FText::FromString(TEXT("P1 F/G/H   P2 U/I/O   P3 J/K/L   P4 1/2/3   |   Pad X/Y/A"));
}

FName ARatRaceTugMode::GetMiniGameId() const
{
	return RatRaceMiniGames::TugOfWarId();
}

const FKey& ARatRaceTugMode::GetCueKey(int32 PlayerIndex, int32 CueIndex)
{
	static const FKey Keys[5][CueCount] = {
		{EKeys::F, EKeys::G, EKeys::H},
		{EKeys::U, EKeys::I, EKeys::O},
		{EKeys::J, EKeys::K, EKeys::L},
		{EKeys::One, EKeys::Two, EKeys::Three},
		{EKeys::Gamepad_FaceButton_Left, EKeys::Gamepad_FaceButton_Top, EKeys::Gamepad_FaceButton_Bottom}
	};
	return Keys[PlayerIndex == INDEX_NONE ? 4 : PlayerIndex][CueIndex];
}

FTransform ARatRaceTugMode::GetSpawnTransform(int32 PlayerIndex) const
{
	const int32 Count = ResolveTargetPlayerCount();
	const int32 SafeIndex = PlayerIndex % Count;
	const FVector Location = ARatRaceTugArena::PlatformPosition(SafeIndex, Count, StartProgress);
	const FVector OutwardDirection = ARatRaceTugArena::PlayerDirection(SafeIndex, Count);
	const double CapsuleZ = Super::GetSpawnTransform(PlayerIndex).GetLocation().Z - (SpawnPoints.IsEmpty() ? 0.0 : SpawnPoints[PlayerIndex % SpawnPoints.Num()].Z);
	return FTransform(FRotator(0.f, OutwardDirection.Rotation().Yaw, 0.f), Location + FVector(0.f, 0.f, CapsuleZ));
}

void ARatRaceTugMode::ResetPlayersForRound()
{
	RestoreAllParticipantOrientations();
	Super::ResetPlayersForRound();
	TugArena = Cast<ARatRaceTugArena>(EnsureArena());
	const int32 Count = GetActivePlayerCount();
	Participants.Reset(Count);
	Participants.SetNum(Count);
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		APlayerController* Controller = It->Get();
		ACharacter* Character = Controller ? Cast<ACharacter>(Controller->GetPawn()) : nullptr;
		const int32 Index = GetPlayerIndex(Controller);
		if (Character && Participants.IsValidIndex(Index))
		{
			FParticipant& Player = Participants[Index];
			Player.Controller = Controller;
			Player.Progress = StartProgress;
			Player.SpawnZ = Character->GetActorLocation().Z;
			if (UCharacterMovementComponent* Movement = Character->GetCharacterMovement())
			{
				Player.bOriginalOrientRotationToMovement = Movement->bOrientRotationToMovement;
				Player.bSavedOrientRotation = true;
				Movement->bOrientRotationToMovement = false;
				Movement->DisableMovement();
			}
			const FVector OutwardDirection = ARatRaceTugArena::PlayerDirection(Index, Count);
			Character->SetActorRotation(FRotator(0.f, OutwardDirection.Rotation().Yaw, 0.f));
		}
	}
	DroppedSections = 0;
	LastDropLosses = 0;
	const double Duration = FMath::Max(1.f, RoundDuration);
	DropTimes[0] = FMath::Clamp<double>(FirstDropSeconds, 0.1, Duration - 0.2);
	DropTimes[1] = FMath::Clamp<double>(SecondDropSeconds, DropTimes[0] + 0.1, Duration - 0.1);
	if (TugArena.IsValid())
	{
		TugArena->ResetPlatforms(Count);
		UpdateArena(0.0, 0.f);
	}
}

bool ARatRaceTugMode::BeginRoundGameplay()
{
	if (!TugArena.IsValid() || GetAlivePlayerCount() < 2)
	{
		return false;
	}
	StartedAt = GetWorld()->GetTimeSeconds();
	NextCueEvent = 0.0;
	bRoundActive = true;
	AdvanceTimeline(0.0);
	return true;
}

void ARatRaceTugMode::EndRoundGameplay()
{
	bRoundActive = false;
	bCueWindowOpen = false;
	NextCueEvent = 0.0;
	RestoreAllParticipantOrientations();
}

void ARatRaceTugMode::OnMatchReset()
{
	RestoreAllParticipantOrientations();
	Participants.Reset();
	if (TugArena.IsValid())
	{
		TugArena->UpdateRope(FVector::ZeroVector, {}, 0);
	}
}

void ARatRaceTugMode::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (IsReturningToMainMenu() || IsMatchPaused() || Participants.IsEmpty())
	{
		return;
	}
	const double Elapsed = GetMatchPhase() == ERatRaceMatchPhase::Countdown ? 0.0 : GetWorld()->GetTimeSeconds() - StartedAt;
	AdvanceTimeline(Elapsed);
	if (!IsReturningToMainMenu())
	{
		UpdateArena(Elapsed, DeltaSeconds);
	}
}

bool ARatRaceTugMode::SubmitCue(APlayerController* Source, int32 KeyboardPlayerIndex, int32 CueIndex)
{
	const ULocalPlayer* LocalPlayer = Source ? Source->GetLocalPlayer() : nullptr;
	if (!bRoundActive || IsMatchPaused() || IsReturningToMainMenu() || !LocalPlayer || CueIndex < 0 || CueIndex >= CueCount)
	{
		return false;
	}
	const int32 SourceIndex = LocalPlayer->GetLocalPlayerIndex();
	const int32 TargetIndex = KeyboardPlayerIndex == INDEX_NONE ? SourceIndex : KeyboardPlayerIndex;
	if (!Participants.IsValidIndex(SourceIndex) || Participants[SourceIndex].Controller != Source
		|| !Participants.IsValidIndex(TargetIndex) || (KeyboardPlayerIndex != INDEX_NONE && SourceIndex != 0))
	{
		return false;
	}
	const double Elapsed = GetWorld()->GetTimeSeconds() - StartedAt;
	AdvanceTimeline(Elapsed);
	if (!bRoundActive || !bCueWindowOpen)
	{
		return false;
	}
	FParticipant& Player = Participants[TargetIndex];
	if (!Player.Controller.IsValid() || IsPlayerEliminated(Player.Controller.Get()) || Player.Result != ECueResult::Pending)
	{
		return false;
	}
	ResolveCue(Player, CueIndex == Player.Cue ? ECueResult::Correct : ECueResult::Wrong);
	if (DropUnsupportedPlayers(Elapsed) > 0 && GetAlivePlayerCount() <= 1)
	{
		FinishCurrentRound();
	}
	return true;
}

void ARatRaceTugMode::AdvanceTimeline(double Elapsed)
{
	const double Duration = FMath::Max(1.f, RoundDuration);
	while (bRoundActive)
	{
		const double DropAt = DroppedSections < UE_ARRAY_COUNT(DropTimes) ? DropTimes[DroppedSections] : Duration;
		const double EventAt = FMath::Min(NextCueEvent, DropAt);
		if (Elapsed < EventAt)
		{
			return;
		}
		if (EventAt == NextCueEvent && (EventAt < Duration || bCueWindowOpen))
		{
			for (int32 Index = 0; Index < Participants.Num(); ++Index)
			{
				FParticipant& Player = Participants[Index];
				if (!Player.Controller.IsValid() || IsPlayerEliminated(Player.Controller.Get()))
				{
					continue;
				}
				if (!bCueWindowOpen)
				{
					Player.Cue = Player.Cue == INDEX_NONE ? FMath::RandHelper(CueCount)
						: (Player.Cue + FMath::RandRange(1, CueCount - 1)) % CueCount;
					Player.CueLabel = FString::Printf(TEXT("%s / Pad %s"), *GetCueKey(Index, Player.Cue).GetDisplayName(false).ToString(), PadLabels[Player.Cue]);
					Player.Result = ECueResult::Pending;
				}
				else if (Player.Result == ECueResult::Pending)
				{
					ResolveCue(Player, ECueResult::Missed);
				}
			}
			bCueWindowOpen = !bCueWindowOpen;
			NextCueEvent += bCueWindowOpen ? FMath::Max(0.1f, CueWindowSeconds) : FMath::Max(0.1f, CueGapSeconds);
		}
		const bool bSectionDropped = EventAt == DropAt && DropAt < Duration;
		if (bSectionDropped)
		{
			++DroppedSections;
		}
		const int32 Losses = DropUnsupportedPlayers(EventAt);
		if (bSectionDropped)
		{
			LastDropLosses = Losses;
		}
		if (EventAt >= Duration || GetAlivePlayerCount() <= 1)
		{
			FinishCurrentRound();
		}
	}
}

void ARatRaceTugMode::ResolveCue(FParticipant& Player, ECueResult Result)
{
	Player.Result = Result;
	const float Step = Result == ECueResult::Correct ? FMath::Max(0.01f, SuccessStep) : -FMath::Max(0.01f, FailureStep);
	Player.Progress = FMath::Clamp(Player.Progress + Step, InnerLimit, OuterLimit);
}

int32 ARatRaceTugMode::DropUnsupportedPlayers(double Elapsed)
{
	int32 Losses = 0;
	for (FParticipant& Player : Participants)
	{
		APlayerController* Controller = Player.Controller.Get();
		APawn* Pawn = Controller ? Controller->GetPawn() : nullptr;
		if (Pawn && Player.Progress < DroppedSections && !IsPlayerEliminated(Controller))
		{
			MarkPlayerEliminatedWithoutEndingRound(Controller);
			Pawn->SetActorHiddenInGame(false);
			Player.FellAt = Elapsed;
			++Losses;
		}
	}
	return Losses;
}

void ARatRaceTugMode::UpdateArena(double Elapsed, float DeltaSeconds)
{
	ARatRaceTugArena* Builder = TugArena.Get();
	if (!Builder || Participants.IsEmpty())
	{
		return;
	}
	Builder->UpdateSections(DropTimes, Elapsed);
	FVector RopeEnds[4];
	FVector Knot(0.f, 0.f, 54.f);
	uint8 AttachedPlayers = 0;
	for (int32 Index = 0; Index < Participants.Num(); ++Index)
	{
		const FParticipant& Player = Participants[Index];
		const APlayerController* Controller = Player.Controller.Get();
		APawn* Pawn = Controller ? Controller->GetPawn() : nullptr;
		if (!Pawn)
		{
			continue;
		}
		if (Player.FellAt >= 0.0)
		{
			const float Fall = FMath::Clamp((Elapsed - Player.FellAt) / PlayerFallDuration, 0.0, 1.0);
			Pawn->SetActorLocation(FVector(Pawn->GetActorLocation().X, Pawn->GetActorLocation().Y, Player.SpawnZ - 590.f * Fall * Fall));
			Pawn->SetActorHiddenInGame(Fall >= 1.f);
			continue;
		}
		const FVector Direction = ARatRaceTugArena::PlayerDirection(Index, Participants.Num());
		const FRotator OutwardRotation(0.f, Direction.Rotation().Yaw, 0.f);
		const FVector Target = ARatRaceTugArena::PlatformPosition(Index, Participants.Num(), Player.Progress) + FVector(0.f, 0.f, Player.SpawnZ);
		const FVector Position = FMath::VInterpTo(Pawn->GetActorLocation(), Target, DeltaSeconds, 12.f);
		Pawn->SetActorLocationAndRotation(Position, OutwardRotation, false, nullptr, ETeleportType::TeleportPhysics);
		RopeEnds[Index] = Position - Direction * 34.f - FVector(0.f, 0.f, 18.f);
		Knot += Direction * (Player.Progress - StartProgress) * 24.f;
		AttachedPlayers |= 1 << Index;
	}
	Builder->UpdateRope(Knot, MakeArrayView(RopeEnds, Participants.Num()), AttachedPlayers);
}

void ARatRaceTugMode::PopulateModeHudState(FRatRaceMatchHudState& State) const
{
	if (!bRoundActive)
	{
		return;
	}
	const double Elapsed = GetWorld()->GetTimeSeconds() - StartedAt;
	if (DroppedSections == UE_ARRAY_COUNT(DropTimes))
	{
		State.ModeStatusText = FString::Printf(TEXT("Section 3: safe | Section 2: %d out"), LastDropLosses);
	}
	else
	{
		const int32 Seconds = FMath::Max(0, FMath::CeilToInt(DropTimes[DroppedSections] - Elapsed));
		State.ModeStatusText = DroppedSections == 0 ? FString::Printf(TEXT("Section 1 drops in %ds"), Seconds)
			: FString::Printf(TEXT("Section 2 drops in %ds | Section 1: %d out"), Seconds, LastDropLosses);
	}
	for (FRatRacePlayerHudInfo& Info : State.Players)
	{
		if (Info.bIsEliminated || !Participants.IsValidIndex(Info.PlayerIndex))
		{
			continue;
		}
		const FParticipant& Player = Participants[Info.PlayerIndex];
		const APlayerController* Controller = Player.Controller.Get();
		const APawn* Pawn = Controller ? Controller->GetPawn() : nullptr;
		if (!Pawn)
		{
			continue;
		}
		Info.QteWorldLocation = Pawn->GetActorLocation() + FVector(0.f, 0.f, 75.f);
		Info.TugPlatformSection = FMath::FloorToInt(Player.Progress) + 1;
		switch (Player.Result)
		{
		case ECueResult::Pending:
			Info.QtePrompt = Player.CueLabel;
			Info.QteWindowFraction = FMath::Clamp((NextCueEvent - Elapsed) / FMath::Max(0.1f, CueWindowSeconds), 0.0, 1.0);
			break;
		case ECueResult::Correct:
			Info.QtePrompt = TEXT("Pulled");
			Info.QtePromptColor = FLinearColor(0.47f, 0.91f, 0.52f);
			break;
		case ECueResult::Wrong:
		case ECueResult::Missed:
			Info.QtePrompt = Player.Result == ECueResult::Wrong ? TEXT("Wrong key") : TEXT("Missed");
			Info.QtePromptColor = FLinearColor(1.f, 0.47f, 0.36f);
			break;
		}
	}
}

FString ARatRaceTugMode::BuildRoundResultsSummary() const
{
	return FString::Printf(TEXT("%s\nSections fallen: %d / 2"), *Super::BuildRoundResultsSummary(), DroppedSections);
}

void ARatRaceTugMode::RestoreAllParticipantOrientations()
{
	for (FParticipant& Player : Participants)
	{
		if (!Player.bSavedOrientRotation)
		{
			continue;
		}

		Player.bSavedOrientRotation = false;
		APlayerController* Controller = Player.Controller.Get();
		ACharacter* Character = Controller ? Cast<ACharacter>(Controller->GetPawn()) : nullptr;
		if (UCharacterMovementComponent* Movement = Character ? Character->GetCharacterMovement() : nullptr)
		{
			Movement->bOrientRotationToMovement = Player.bOriginalOrientRotationToMovement;
		}
	}
}
