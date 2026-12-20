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
	ApplyPull();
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

	if (ACharacter* HeldCharacter = Cast<ACharacter>(ClosestTail->GetOwner()))
	{
		if (UCharacterMovementComponent* Movement = HeldCharacter->GetCharacterMovement())
		{
			ClosestTail->bOriginalOrientRotationToMovement = Movement->bOrientRotationToMovement;
			Movement->bOrientRotationToMovement = false;
		}
	}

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
			if (ACharacter* HeldCharacter = Cast<ACharacter>(GetOwner()))
			{
				if (UCharacterMovementComponent* Movement = HeldCharacter->GetCharacterMovement())
				{
					Movement->bOrientRotationToMovement = bOriginalOrientRotationToMovement;
				}
			}
		}
	}

	if (URatRaceTailComponent* TargetTail = HeldTail.Get())
	{
		if (TargetTail->Holder.Get() == this)
		{
			TargetTail->Holder.Reset();
			if (ACharacter* HeldCharacter = Cast<ACharacter>(TargetTail->GetOwner()))
			{
				if (UCharacterMovementComponent* Movement = HeldCharacter->GetCharacterMovement())
				{
					Movement->bOrientRotationToMovement = TargetTail->bOriginalOrientRotationToMovement;
				}
			}
		}
	}

	HeldTail.Reset();
	SetComponentTickEnabled(false);
}

void URatRaceTailComponent::ApplyPull()
{
	APawn* GrabberPawn = Cast<APawn>(GetOwner());
	URatRaceTailComponent* TargetTail = HeldTail.Get();
	APawn* HeldPawn = TargetTail ? Cast<APawn>(TargetTail->GetOwner()) : nullptr;
	if (!GrabberPawn || !TargetTail || !HeldPawn || TargetTail->Holder.Get() != this)
	{
		Release();
		return;
	}

	FVector Rope = GetGrabPointLocation() - TargetTail->GetComponentLocation();
	const float Distance = Rope.Size();
	if (Distance > BreakDistance)
	{
		Release();
		return;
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
		const FVector FacingAwayFromGrabber = HeldPawn->GetActorLocation() - GrabberPawn->GetActorLocation();
		if (!FacingAwayFromGrabber.IsNearlyZero())
		{
			const FRotator DesiredRotation = FacingAwayFromGrabber.Rotation();
			HeldCharacter->SetActorRotation(FMath::RInterpConstantTo(
				HeldCharacter->GetActorRotation(),
				DesiredRotation,
				GetWorld()->GetDeltaSeconds(),
				HeldCharacter->GetCharacterMovement()->RotationRate.Yaw));
		}
	}
}
