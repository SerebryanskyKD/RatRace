#include "RatRaceCharacter.h"

#include "Animation/AnimSequence.h"
#include "Animation/AnimSingleNodeInstance.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/LocalPlayer.h"
#include "Engine/SkeletalMesh.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "RatRaceTailComponent.h"
#include "RatRaceTugMode.h"

void ARatRaceCharacter::InitializeRatVisuals()
{
	NormalRatMesh = LoadObject<USkeletalMesh>(nullptr,
		TEXT("/Game/RatRaceArt/Characters/Rat/Meshes/SK_Rat.SK_Rat"), nullptr, LOAD_NoWarn);
	PlagueRatMesh = LoadObject<USkeletalMesh>(nullptr,
		TEXT("/Game/RatRaceArt/Characters/Plague/Meshes/SK_Rat_Plague.SK_Rat_Plague"), nullptr, LOAD_NoWarn);
	USkeletalMesh* Scarf = LoadObject<USkeletalMesh>(nullptr,
		TEXT("/Game/RatRaceArt/Characters/Rat/Meshes/SK_Scarf.SK_Scarf"), nullptr, LOAD_NoWarn);
	if (!NormalRatMesh || !PlagueRatMesh || !Scarf
		|| NormalRatMesh->GetSkeleton() != PlagueRatMesh->GetSkeleton()
		|| NormalRatMesh->GetSkeleton() != Scarf->GetSkeleton())
	{
		return;
	}

	const TCHAR* ClipNames[] = {
		TEXT("Idle"), TEXT("Walk"), TEXT("Run"), TEXT("Jump"), TEXT("Fall"), TEXT("Land"),
		TEXT("Grab"), TEXT("Tug"), TEXT("Stunned"), TEXT("Victory"), TEXT("Balance")
	};
	static_assert(UE_ARRAY_COUNT(ClipNames) == static_cast<int32>(EVisualAnimation::Count));
	for (const TCHAR* Clip : ClipNames)
	{
		const FString Path = FString::Printf(TEXT("/Game/RatRaceArt/Characters/Rat/Animations/A_Rat_%s.A_Rat_%s"), Clip, Clip);
		UAnimSequence* Sequence = LoadObject<UAnimSequence>(nullptr, *Path, nullptr, LOAD_NoWarn);
		if (!Sequence || Sequence->GetSkeleton() != NormalRatMesh->GetSkeleton())
		{
			VisualAnimations.Reset();
			return;
		}
		VisualAnimations.Add(Sequence);
	}

	const TArray<FSkeletalMaterial>& Materials = Scarf->GetMaterials();
	const int32 ClothSlot = Materials.IndexOfByPredicate([](const FSkeletalMaterial& Slot)
	{
		return Slot.MaterialSlotName == TEXT("Scarf | Cloth");
	});
	if (!Materials.IsValidIndex(ClothSlot) || !Materials[ClothSlot].MaterialInterface)
	{
		return;
	}
	USkeletalMeshComponent* Body = GetMesh();
	Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Body->SetGenerateOverlapEvents(false);
	Body->SetRelativeLocation(FVector(0, 0, -GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight()));
	Body->SetRelativeRotation(FRotator(0, -90, 0));
	Body->SetRelativeScale3D(FVector(180.f / 216.925f));
	Body->SetSkeletalMesh(NormalRatMesh);
	ScarfMesh->SetSkeletalMeshAsset(Scarf);
	ScarfMesh->SetLeaderPoseComponent(Body);
	ScarfMaterial = ScarfMesh->CreateDynamicMaterialInstance(ClothSlot);
	BodyMesh->SetVisibility(false);
	NoseMesh->SetVisibility(false);
	TailMesh->SetVisibility(false);
	PreviousVisualLocation = GetActorLocation();
	PlayVisualAnimation(EVisualAnimation::Idle, true);
	SetActorTickEnabled(true);
}

void ARatRaceCharacter::RefreshRatMesh()
{
	USkeletalMesh* DesiredMesh = bPlagueInfected ? PlagueRatMesh : NormalRatMesh;
	USkeletalMeshComponent* Body = GetMesh();
	if (!ScarfMaterial || Body->GetSkeletalMeshAsset() == DesiredMesh)
	{
		return;
	}

	const UAnimSingleNodeInstance* Animation = Body->GetSingleNodeInstance();
	const float Position = Body->GetPosition();
	const bool bWasPlaying = Animation && Animation->IsPlaying();
	Body->SetSkeletalMesh(DesiredMesh, false);
	ScarfMesh->SetLeaderPoseComponent(Body, true);
	UAnimSingleNodeInstance* CurrentInstance = Body->GetSingleNodeInstance();
	if (!CurrentInstance || CurrentInstance != Animation
		|| CurrentInstance->GetCurrentAsset() != VisualAnimations[static_cast<int32>(CurrentAnimation)]
		|| !FMath::IsNearlyEqual(Body->GetPosition(), Position))
	{
		PlayVisualAnimation(CurrentAnimation, true);
		Body->SetPosition(Position, false);
		if (UAnimSingleNodeInstance* NewAnimation = Body->GetSingleNodeInstance())
		{
			NewAnimation->SetPlaying(bWasPlaying);
		}
	}
}

void ARatRaceCharacter::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!IsHidden())
	{
		PlayVisualAnimation(SelectVisualAnimation(DeltaSeconds));
	}
	PreviousVisualLocation = GetActorLocation();
}

void ARatRaceCharacter::OnJumped_Implementation()
{
	Super::OnJumped_Implementation();
	PlayVisualAnimation(EVisualAnimation::Jump, true);
}

void ARatRaceCharacter::Landed(const FHitResult& Hit)
{
	Super::Landed(Hit);
	PlayVisualAnimation(EVisualAnimation::Land, true);
}

ARatRaceCharacter::EVisualAnimation ARatRaceCharacter::SelectVisualAnimation(float DeltaSeconds) const
{
	const ARatRaceGameMode* Mode = GetWorld()->GetAuthGameMode<ARatRaceGameMode>();
	if (Mode && Mode->GetMatchPhase() != ERatRaceMatchPhase::Playing)
	{
		if (Mode->GetMatchPhase() == ERatRaceMatchPhase::RoundResults)
		{
			return Mode->IsPlayerEliminated(Controller) ? EVisualAnimation::Fall : EVisualAnimation::Victory;
		}
		if (Mode->GetMatchPhase() == ERatRaceMatchPhase::MatchResults)
		{
			const APlayerController* PC = Cast<APlayerController>(Controller);
			const ULocalPlayer* LocalPlayer = PC ? PC->GetLocalPlayer() : nullptr;
			if (LocalPlayer && Mode->GetMatchWinnerPlayerIndices().Contains(LocalPlayer->GetLocalPlayerIndex()))
			{
				return EVisualAnimation::Victory;
			}
		}
		return EVisualAnimation::Idle;
	}
	if (bPlagueStunned)
	{
		return EVisualAnimation::Stunned;
	}
	if (Mode && Mode->IsA<ARatRaceTugMode>())
	{
		if (Mode->IsPlayerEliminated(Controller))
		{
			return EVisualAnimation::Fall;
		}
		const FVector Displacement = GetActorLocation() - PreviousVisualLocation;
		return FVector::DotProduct(Displacement, GetActorForwardVector()) < -10.f * DeltaSeconds
			? EVisualAnimation::Balance : EVisualAnimation::Tug;
	}
	if (GetCharacterMovement()->IsFalling())
	{
		return GetVelocity().Z > 0.f && CurrentAnimation == EVisualAnimation::Jump
			? EVisualAnimation::Jump : EVisualAnimation::Fall;
	}
	const UAnimSingleNodeInstance* Animation = GetMesh()->GetSingleNodeInstance();
	const bool bClipPlaying = Animation && Animation->IsPlaying();
	if (Tail->IsHoldingTail())
	{
		const bool bFinishedGrab = CurrentAnimation == EVisualAnimation::Grab && !bClipPlaying;
		return bFinishedGrab || CurrentAnimation == EVisualAnimation::Tug
			? EVisualAnimation::Tug : EVisualAnimation::Grab;
	}
	if (CurrentAnimation == EVisualAnimation::Land && bClipPlaying)
	{
		return EVisualAnimation::Land;
	}
	const float Speed = GetVelocity().Size2D();
	if (Speed < 8.f)
	{
		return EVisualAnimation::Idle;
	}
	return Speed < GetBaseWalkSpeed() * 0.55f ? EVisualAnimation::Walk : EVisualAnimation::Run;
}

void ARatRaceCharacter::PlayVisualAnimation(EVisualAnimation Animation, bool bRestart)
{
	if (!ScarfMaterial || (CurrentAnimation == Animation && !bRestart))
	{
		return;
	}
	CurrentAnimation = Animation;
	const bool bLoop = Animation != EVisualAnimation::Jump && Animation != EVisualAnimation::Land
		&& Animation != EVisualAnimation::Grab;
	GetMesh()->PlayAnimation(VisualAnimations[static_cast<int32>(Animation)], bLoop);
}
