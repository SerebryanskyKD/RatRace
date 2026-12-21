#include "RatRaceTailComponent.h"

#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/Pawn.h"
#include "EngineUtils.h"
#include "RatRaceGameMode.h"

URatRaceTailComponent::URatRaceTailComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
}

FVector URatRaceTailComponent::GetGrabPointLocation() const
{
	const AActor* Owner = GetOwner();
	return Owner ? Owner->GetActorTransform().TransformPosition(GrabPointOffset) : GetComponentLocation();
}

void URatRaceTailComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	Release();
	Super::EndPlay(EndPlayReason);
}

void URatRaceTailComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	ApplyPull(DeltaTime);
}

bool URatRaceTailComponent::TryGrab()
{
	APawn* OwnerPawn = Cast<APawn>(GetOwner());
	UWorld* World = GetWorld();
	const ARatRaceGameMode* GameMode = World ? World->GetAuthGameMode<ARatRaceGameMode>() : nullptr;
	if (!OwnerPawn || !World || (GameMode && !GameMode->CanPlayerUseTailGrab(OwnerPawn->GetController())))
	{
		return false;
	}
	if (HeldTail.IsValid())
	{
		return true;
	}
	if (Holder.IsValid())
	{
		return false;
	}

	const FVector GrabPoint = GetGrabPointLocation();
	URatRaceTailComponent* ClosestTail = nullptr;
	float ClosestDistanceSquared = FMath::Square(GrabReach);

	for (TActorIterator<APawn> It(World); It; ++It)
	{
		APawn* Candidate = *It;
		if (!Candidate || Candidate == OwnerPawn)
		{
			continue;
		}
		if (GameMode && GameMode->IsPlayerEliminated(Candidate->GetController()))
		{
			continue;
		}

		URatRaceTailComponent* CandidateTail = Candidate->FindComponentByClass<URatRaceTailComponent>();
		if (!CandidateTail || CandidateTail->Holder.IsValid() || CandidateTail->HeldTail.IsValid())
		{
			continue;
		}

		const float DistanceSquared = FVector::DistSquared(GrabPoint, CandidateTail->GetComponentLocation());
		if (DistanceSquared <= ClosestDistanceSquared)
		{
			ClosestDistanceSquared = DistanceSquared;
			ClosestTail = CandidateTail;
		}
	}

	if (!ClosestTail)
	{
		return false;
	}

	HeldTail = ClosestTail;
	ClosestTail->Holder = this;

	// Suspend automatic movement-facing on both rats so the grabber stays facing the held rat
	// while walking backward and the held rat stays tail-first toward the grabber.
	SuspendOwnerOrientationToMovement();
	ClosestTail->SuspendOwnerOrientationToMovement();

	SetComponentTickEnabled(true);
	return true;
}

void URatRaceTailComponent::Release()
{
	if (URatRaceTailComponent* CurrentHolder = Holder.Get())
	{
		Holder.Reset();
		if (CurrentHolder->HeldTail.Get() == this)
		{
			CurrentHolder->HeldTail.Reset();
			CurrentHolder->SetComponentTickEnabled(false);
			CurrentHolder->RestoreOwnerOrientationToMovement();
		}
	}

	if (URatRaceTailComponent* TargetTail = HeldTail.Get())
	{
		HeldTail.Reset();
		if (TargetTail->Holder.Get() == this)
		{
			TargetTail->Holder.Reset();
			TargetTail->RestoreOwnerOrientationToMovement();
		}
	}

	HeldTail.Reset();
	RestoreOwnerOrientationToMovement();
	SetComponentTickEnabled(false);
}

void URatRaceTailComponent::SuspendOwnerOrientationToMovement()
{
	if (bHasSavedOrientationOverride)
	{
		return;
	}

	if (ACharacter* OwnerCharacter = Cast<ACharacter>(GetOwner()))
	{
		if (UCharacterMovementComponent* Movement = OwnerCharacter->GetCharacterMovement())
		{
			bOriginalOrientRotationToMovement = Movement->bOrientRotationToMovement;
			bHasSavedOrientationOverride = true;
			Movement->bOrientRotationToMovement = false;
		}
	}
}

void URatRaceTailComponent::RestoreOwnerOrientationToMovement()
{
	if (!bHasSavedOrientationOverride)
	{
		return;
	}

	bHasSavedOrientationOverride = false;
	if (ACharacter* OwnerCharacter = Cast<ACharacter>(GetOwner()))
	{
		if (UCharacterMovementComponent* Movement = OwnerCharacter->GetCharacterMovement())
		{
			Movement->bOrientRotationToMovement = bOriginalOrientRotationToMovement;
		}
	}
}

void URatRaceTailComponent::ApplyPull(float DeltaTime)
{
	APawn* GrabberPawn = Cast<APawn>(GetOwner());
	URatRaceTailComponent* TargetTail = HeldTail.Get();
	APawn* HeldPawn = TargetTail ? Cast<APawn>(TargetTail->GetOwner()) : nullptr;
	if (!GrabberPawn || !TargetTail || !HeldPawn || TargetTail->Holder.Get() != this)
	{
		Release();
		return;
	}

	const FVector Rope = GetGrabPointLocation() - TargetTail->GetComponentLocation();
	const float Distance = Rope.Size();
	if (Distance > BreakDistance)
	{
		Release();
		return;
	}

	const float EffectiveDeltaTime = DeltaTime > 0.f ? DeltaTime : (GetWorld() ? GetWorld()->GetDeltaSeconds() : 0.f);
	constexpr float FacingDeadzoneSq = 100.f; // 10 uu horizontal deadzone avoids yaw jitter when overlapping vertically.

	if (ACharacter* GrabberCharacter = Cast<ACharacter>(GrabberPawn))
	{
		FVector ToHeld = HeldPawn->GetActorLocation() - GrabberPawn->GetActorLocation();
		ToHeld.Z = 0.f;
		if (ToHeld.SizeSquared2D() > FacingDeadzoneSq)
		{
			const FRotator DesiredRotation(0.f, ToHeld.Rotation().Yaw, 0.f);
			const float TurnRate = GrabberCharacter->GetCharacterMovement()
				? GrabberCharacter->GetCharacterMovement()->RotationRate.Yaw
				: 720.f;
			GrabberCharacter->SetActorRotation(FMath::RInterpConstantTo(
				GrabberCharacter->GetActorRotation(),
				DesiredRotation,
				EffectiveDeltaTime,
				TurnRate));
		}
	}

	if (Distance <= UE_SMALL_NUMBER)
	{
		return;
	}

	const FVector Direction = Rope / Distance;
	const float Stretch = FMath::Max(0.f, Distance - SlackLength);
	const float Pull = FMath::Clamp(Stretch / PullRampLength, 0.f, 1.f) * MaxPullStrength;
	if (Pull <= 0.f)
	{
		return;
	}

	HeldPawn->AddMovementInput(Direction, Pull);
	GrabberPawn->AddMovementInput(-Direction, Pull * GrabberRecoil);

	if (ACharacter* HeldCharacter = Cast<ACharacter>(HeldPawn))
	{
		FVector FacingAwayFromGrabber = HeldPawn->GetActorLocation() - GrabberPawn->GetActorLocation();
		FacingAwayFromGrabber.Z = 0.f;
		if (FacingAwayFromGrabber.SizeSquared2D() > FacingDeadzoneSq)
		{
			const FRotator DesiredRotation(0.f, FacingAwayFromGrabber.Rotation().Yaw, 0.f);
			const float TurnRate = HeldCharacter->GetCharacterMovement()
				? HeldCharacter->GetCharacterMovement()->RotationRate.Yaw
				: 720.f;
			HeldCharacter->SetActorRotation(FMath::RInterpConstantTo(
				HeldCharacter->GetActorRotation(),
				DesiredRotation,
				EffectiveDeltaTime,
				TurnRate));
		}
	}
}
