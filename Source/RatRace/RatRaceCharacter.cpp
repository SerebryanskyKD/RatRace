#include "RatRaceCharacter.h"

#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "RatRaceTailComponent.h"
#include "UObject/ConstructorHelpers.h"

namespace RatRaceCharacter
{
	constexpr float CapsuleRadius = 40.f;
	constexpr float CapsuleHalfHeight = 90.f;
	// Engine basic shapes are 100x100x100 uu and centered on their pivot.
	constexpr float BasicShapeSize = 100.f;
	const FName ColorParam(TEXT("Color"));
	const FLinearColor PlagueGreenColor(0.24f, 0.94f, 0.16f);
	const FLinearColor PlagueFlashColor(0.75f, 1.0f, 0.25f);
	const FLinearColor StunAmberColor(1.0f, 0.78f, 0.10f);
	const FVector BasePlagueAuraScale(1.45f, 1.45f, 0.04f);
}

ARatRaceCharacter::ARatRaceCharacter()
{
	using namespace RatRaceCharacter;

	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;

	GetCapsuleComponent()->InitCapsuleSize(CapsuleRadius, CapsuleHalfHeight);
	ScarfMesh = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("ScarfMesh"));
	ScarfMesh->SetupAttachment(GetMesh());
	ScarfMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	ScarfMesh->SetGenerateOverlapEvents(false);
	ScarfMesh->bUseBoundsFromLeaderPoseComponent = true;

	// Rotation follows movement direction, not the controller (the camera is fixed).
	bUseControllerRotationPitch = false;
	bUseControllerRotationYaw = false;
	bUseControllerRotationRoll = false;

	static ConstructorHelpers::FObjectFinder<UStaticMesh> CylinderMesh(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeMesh(TEXT("/Engine/BasicShapes/Cube.Cube"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> SphereMesh(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> ShapeMaterial(TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));

	BodyMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("BodyMesh"));
	BodyMesh->SetupAttachment(GetCapsuleComponent());
	BodyMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	BodyMesh->SetRelativeScale3D(FVector(
		CapsuleRadius * 2.f / BasicShapeSize,
		CapsuleRadius * 2.f / BasicShapeSize,
		CapsuleHalfHeight * 2.f / BasicShapeSize));

	NoseMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("NoseMesh"));
	NoseMesh->SetupAttachment(GetCapsuleComponent());
	NoseMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	NoseMesh->SetRelativeScale3D(FVector(0.25f));
	NoseMesh->SetRelativeLocation(FVector(CapsuleRadius + 5.f, 0.f, CapsuleHalfHeight * 0.5f));

	TailMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("TailMesh"));
	TailMesh->SetupAttachment(GetCapsuleComponent());
	TailMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	TailMesh->SetRelativeScale3D(FVector(0.16f, 0.16f, 1.15f));
	TailMesh->SetRelativeRotation(FRotator(-90.f, 0.f, 0.f));
	TailMesh->SetRelativeLocation(FVector(-87.f, 0.f, -58.f));

	Tail = CreateDefaultSubobject<URatRaceTailComponent>(TEXT("Tail"));
	Tail->SetupAttachment(GetCapsuleComponent());
	// Positioned at SK_Rat Tail04-Tail05 grip zone (scaled 0.8298; Tail06 tip is at X=-99, Z=-39).
	Tail->SetRelativeLocation(FVector(-80.f, 0.f, -40.f));

	PlagueAuraMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("PlagueAuraMesh"));
	PlagueAuraMesh->SetupAttachment(GetCapsuleComponent());
	PlagueAuraMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	PlagueAuraMesh->SetCastShadow(false);
	PlagueAuraMesh->SetRelativeScale3D(BasePlagueAuraScale);
	PlagueAuraMesh->SetRelativeLocation(FVector(0.f, 0.f, -CapsuleHalfHeight + 4.f));
	PlagueAuraMesh->SetVisibility(false);

	PlagueMarkerMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("PlagueMarkerMesh"));
	PlagueMarkerMesh->SetupAttachment(GetCapsuleComponent());
	PlagueMarkerMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	PlagueMarkerMesh->SetCastShadow(false);
	PlagueMarkerMesh->SetRelativeScale3D(FVector(0.45f, 0.45f, 0.45f));
	PlagueMarkerMesh->SetRelativeLocation(FVector(0.f, 0.f, CapsuleHalfHeight + 55.f));
	PlagueMarkerMesh->SetVisibility(false);

	StunMarkerMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("StunMarkerMesh"));
	StunMarkerMesh->SetupAttachment(GetCapsuleComponent());
	StunMarkerMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	StunMarkerMesh->SetCastShadow(false);
	StunMarkerMesh->SetRelativeScale3D(FVector(0.65f, 0.65f, 0.12f));
	StunMarkerMesh->SetRelativeLocation(FVector(0.f, 0.f, CapsuleHalfHeight + 102.f));
	StunMarkerMesh->SetVisibility(false);

	if (CylinderMesh.Succeeded())
	{
		BodyMesh->SetStaticMesh(CylinderMesh.Object);
		TailMesh->SetStaticMesh(CylinderMesh.Object);
		PlagueAuraMesh->SetStaticMesh(CylinderMesh.Object);
		StunMarkerMesh->SetStaticMesh(CylinderMesh.Object);
	}
	if (CubeMesh.Succeeded())
	{
		NoseMesh->SetStaticMesh(CubeMesh.Object);
	}
	if (SphereMesh.Succeeded())
	{
		PlagueMarkerMesh->SetStaticMesh(SphereMesh.Object);
	}
	else if (CylinderMesh.Succeeded())
	{
		PlagueMarkerMesh->SetStaticMesh(CylinderMesh.Object);
	}
	if (ShapeMaterial.Succeeded())
	{
		BodyMesh->SetMaterial(0, ShapeMaterial.Object);
		NoseMesh->SetMaterial(0, ShapeMaterial.Object);
		TailMesh->SetMaterial(0, ShapeMaterial.Object);
		PlagueAuraMesh->SetMaterial(0, ShapeMaterial.Object);
		PlagueMarkerMesh->SetMaterial(0, ShapeMaterial.Object);
		StunMarkerMesh->SetMaterial(0, ShapeMaterial.Object);
	}

	ApplyMovementSettings();
}

void ARatRaceCharacter::PostInitializeComponents()
{
	Super::PostInitializeComponents();

	// Re-apply in case the values were tweaked on the instance in the editor.
	ApplyMovementSettings();

	BodyMaterial = BodyMesh->CreateDynamicMaterialInstance(0);
	NoseMaterial = NoseMesh->CreateDynamicMaterialInstance(0);
	PlagueAuraMaterial = PlagueAuraMesh->CreateDynamicMaterialInstance(0);
	PlagueMarkerMaterial = PlagueMarkerMesh->CreateDynamicMaterialInstance(0);
	StunMarkerMaterial = StunMarkerMesh->CreateDynamicMaterialInstance(0);
	if (BodyMaterial)
	{
		TailMesh->SetMaterial(0, BodyMaterial);
	}
	if (NoseMaterial)
	{
		NoseMaterial->SetVectorParameterValue(RatRaceCharacter::ColorParam, NoseColor);
	}
	if (PlagueAuraMaterial)
	{
		PlagueAuraMaterial->SetVectorParameterValue(RatRaceCharacter::ColorParam, RatRaceCharacter::PlagueGreenColor);
	}
	if (PlagueMarkerMaterial)
	{
		PlagueMarkerMaterial->SetVectorParameterValue(RatRaceCharacter::ColorParam, RatRaceCharacter::PlagueGreenColor);
	}
	if (StunMarkerMaterial)
	{
		StunMarkerMaterial->SetVectorParameterValue(RatRaceCharacter::ColorParam, RatRaceCharacter::StunAmberColor);
	}
	InitializeRatVisuals();
	SetPlayerColor(PlayerColor);
	ClearPlagueVisualAndMovementState();
}

void ARatRaceCharacter::AddMovementInput(FVector WorldDirection, float ScaleValue, bool bForce)
{
	if (bPlagueStunned)
	{
		return;
	}
	Super::AddMovementInput(WorldDirection, ScaleValue, bForce);
}

void ARatRaceCharacter::SetPlayerColor(FLinearColor InColor)
{
	PlayerColor = InColor;
	if (BodyMaterial)
	{
		BodyMaterial->SetVectorParameterValue(RatRaceCharacter::ColorParam, PlayerColor);
	}
	if (ScarfMaterial)
	{
		ScarfMaterial->SetVectorParameterValue(RatRaceCharacter::ColorParam, PlayerColor);
	}
}

void ARatRaceCharacter::SetPlagueInfected(bool bInInfected)
{
	bPlagueInfected = bInInfected;
	RefreshRatMesh();
	if (PlagueAuraMesh)
	{
		PlagueAuraMesh->SetVisibility(bPlagueInfected);
	}
	if (PlagueMarkerMesh)
	{
		PlagueMarkerMesh->SetVisibility(bPlagueInfected);
	}
	if (!bPlagueInfected)
	{
		SetPlagueTransferFlash(0.f);
	}
}

void ARatRaceCharacter::SetPlagueStunned(bool bInStunned)
{
	bPlagueStunned = bInStunned;
	if (StunMarkerMesh)
	{
		StunMarkerMesh->SetVisibility(bPlagueStunned);
	}
	if (bPlagueStunned)
	{
		StopJumping();
		if (Tail)
		{
			Tail->Release();
		}
		if (UCharacterMovementComponent* Movement = GetCharacterMovement())
		{
			Movement->Velocity.X = 0.f;
			Movement->Velocity.Y = 0.f;
		}
	}
	RefreshMovementSpeed();
}

void ARatRaceCharacter::SetSpeedMultiplier(float InMultiplier)
{
	SpeedMultiplier = FMath::Max(0.1f, InMultiplier);
	RefreshMovementSpeed();
}

void ARatRaceCharacter::SetPlagueTransferFlash(float Alpha)
{
	TransferFlashAlpha = FMath::Clamp(Alpha, 0.f, 1.f);
	if (PlagueAuraMesh)
	{
		const float RingScaleBoost = TransferFlashAlpha > 0.f ? (1.f + 1.15f * (1.f - TransferFlashAlpha)) : 1.f;
		PlagueAuraMesh->SetRelativeScale3D(FVector(
			RatRaceCharacter::BasePlagueAuraScale.X * RingScaleBoost,
			RatRaceCharacter::BasePlagueAuraScale.Y * RingScaleBoost,
			RatRaceCharacter::BasePlagueAuraScale.Z));
	}
	if (PlagueAuraMaterial)
	{
		const FLinearColor BlendedColor = FMath::Lerp(
			RatRaceCharacter::PlagueGreenColor,
			RatRaceCharacter::PlagueFlashColor,
			TransferFlashAlpha);
		PlagueAuraMaterial->SetVectorParameterValue(RatRaceCharacter::ColorParam, BlendedColor);
	}
}

void ARatRaceCharacter::ClearPlagueVisualAndMovementState()
{
	bPlagueInfected = false;
	bPlagueStunned = false;
	SpeedMultiplier = 1.f;
	TransferFlashAlpha = 0.f;
	RefreshRatMesh();

	if (PlagueAuraMesh)
	{
		PlagueAuraMesh->SetRelativeScale3D(RatRaceCharacter::BasePlagueAuraScale);
		PlagueAuraMesh->SetVisibility(false);
	}
	if (PlagueMarkerMesh)
	{
		PlagueMarkerMesh->SetVisibility(false);
	}
	if (StunMarkerMesh)
	{
		StunMarkerMesh->SetVisibility(false);
	}
	if (PlagueAuraMaterial)
	{
		PlagueAuraMaterial->SetVectorParameterValue(RatRaceCharacter::ColorParam, RatRaceCharacter::PlagueGreenColor);
	}
	RefreshMovementSpeed();
}

void ARatRaceCharacter::ApplyMovementSettings()
{
	UCharacterMovementComponent* Movement = GetCharacterMovement();
	Movement->bOrientRotationToMovement = true;
	Movement->RotationRate = FRotator(0.f, TurnRateYaw, 0.f);
	Movement->JumpZVelocity = JumpVelocity;
	Movement->AirControl = AirControlAmount;
	Movement->GravityScale = GravityScaleAmount;
	RefreshMovementSpeed();
}

void ARatRaceCharacter::RefreshMovementSpeed()
{
	if (UCharacterMovementComponent* Movement = GetCharacterMovement())
	{
		Movement->MaxWalkSpeed = bPlagueStunned ? 0.f : (WalkSpeed * SpeedMultiplier);
	}
}
