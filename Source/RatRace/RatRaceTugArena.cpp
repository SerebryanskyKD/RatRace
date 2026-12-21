#include "RatRaceTugArena.h"

#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	constexpr float SectionLength = 220.f;
	constexpr float InnerRadius = 146.f;
	constexpr float SectionThickness = 42.f;
	constexpr float FallDuration = 0.65f;
	const FLinearColor RopeColor(0.65f, 0.41f, 0.19f);
	const FLinearColor SectionColors[ARatRaceTugArena::SectionCount] = {
		{0.52f, 0.19f, 0.13f}, {0.52f, 0.34f, 0.16f}, {0.25f, 0.40f, 0.29f}
	};
}

ARatRaceTugArena::ARatRaceTugArena()
{
	FloorSize = FVector(1800.f, 1800.f, 40.f);
	Platforms.Reset();
	CameraPitch = -66.f;
	CameraFitMargin = 0.86f;
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cylinder(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	CylinderMesh = Cylinder.Object;
}

void ARatRaceTugArena::BeginPlay()
{
	Super::BeginPlay();
	if (ACameraActor* Camera = GetArenaCamera())
	{
		// Keep the section colors legible as the amount of visible sky changes.
		FPostProcessSettings& Settings = Camera->GetCameraComponent()->PostProcessSettings;
		Settings.bOverride_AutoExposureMethod = true;
		Settings.AutoExposureMethod = AEM_Manual;
		Settings.bOverride_AutoExposureApplyPhysicalCameraExposure = true;
		Settings.AutoExposureApplyPhysicalCameraExposure = false;
		Settings.bOverride_AutoExposureBias = true;
		Settings.AutoExposureBias = -2.f;
		Settings.bOverride_BloomIntensity = true;
		Settings.BloomIntensity = 0.1f;
	}
}

FVector ARatRaceTugArena::PlayerDirection(int32 Index, int32 Count)
{
	const float FirstAngle = Count == 2 ? 90.f : 39.f;
	return FRotator(0.f, FirstAngle + 360.f * Index / Count, 0.f).Vector();
}

FVector ARatRaceTugArena::PlatformPosition(int32 Index, int32 Count, float Progress)
{
	return PlayerDirection(Index, Count) * (InnerRadius + SectionLength * Progress);
}

void ARatRaceTugArena::BuildPlaySpace()
{
	KnotMesh = AddBox(TEXT("RopeKnot"), FVector::ZeroVector, FVector(31.f), RopeColor, true);
	KnotMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	KnotMesh->SetCastShadow(false);
}

void ARatRaceTugArena::ResetPlatforms(int32 Count)
{
	for (int32 Player = Ropes.Num(); Player < Count; ++Player)
	{
		for (int32 Section = 0; Section < SectionCount; ++Section)
		{
			const FVector Size(SectionLength - 5.f, 160.f, SectionThickness);
			Sections.Add(AddBox(NAME_None, FVector::ZeroVector, Size, SectionColors[Section], true));
		}
		UStaticMeshComponent* Rope = AddBox(NAME_None, FVector::ZeroVector, FVector(10.f), RopeColor, true);
		Rope->SetStaticMesh(CylinderMesh);
		Rope->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Rope->SetCastShadow(false);
		Ropes.Add(Rope);
	}

	for (int32 Player = 0; Player < Count; ++Player)
	{
		for (int32 Section = 0; Section < SectionCount; ++Section)
		{
			UStaticMeshComponent* Mesh = Sections[Player * SectionCount + Section];
			Mesh->SetRelativeLocationAndRotation(
				PlatformPosition(Player, Count, Section + 0.5f) - FVector(0.f, 0.f, SectionThickness * 0.5f),
				PlayerDirection(Player, Count).Rotation());
			Mesh->SetHiddenInGame(false);
			Mesh->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
		}
	}
}

void ARatRaceTugArena::UpdateSections(const double* DropTimes, double Elapsed)
{
	for (int32 Section = 0; Section < SectionCount - 1; ++Section)
	{
		const double SinceDrop = Elapsed - DropTimes[Section];
		if (SinceDrop < 0.0)
		{
			continue;
		}
		const float Alpha = FMath::Min(1.0, SinceDrop / FallDuration);
		for (int32 Index = Section; Index < Sections.Num(); Index += SectionCount)
		{
			UStaticMeshComponent* Mesh = Sections[Index];
			if (Mesh->bHiddenInGame)
			{
				continue;
			}
			FVector Location = Mesh->GetRelativeLocation();
			Location.Z = -SectionThickness * 0.5f - 560.f * Alpha * Alpha;
			Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Mesh->SetRelativeLocation(Location);
			Mesh->SetHiddenInGame(Alpha >= 1.f);
		}
	}
}

void ARatRaceTugArena::UpdateRope(const FVector& Knot, TConstArrayView<FVector> RopeEnds, uint8 AttachedPlayers)
{
	KnotMesh->SetHiddenInGame(AttachedPlayers == 0);
	KnotMesh->SetRelativeLocation(Knot);
	for (int32 Player = 0; Player < Ropes.Num(); ++Player)
	{
		UStaticMeshComponent* Rope = Ropes[Player];
		const bool bAttached = RopeEnds.IsValidIndex(Player) && (AttachedPlayers & (1 << Player));
		Rope->SetHiddenInGame(!bAttached);
		if (bAttached)
		{
			const FVector Span = RopeEnds[Player] - Knot;
			const FQuat Rotation = FQuat::FindBetweenNormals(FVector::UpVector, Span.GetSafeNormal());
			Rope->SetRelativeTransform(FTransform(Rotation, Knot + Span * 0.5f, FVector(0.11f, 0.11f, Span.Size() / 100.f)));
		}
	}
}
