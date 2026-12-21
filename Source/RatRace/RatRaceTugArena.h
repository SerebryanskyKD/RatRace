#pragma once

#include "RatRaceArenaBuilder.h"
#include "RatRaceTugArena.generated.h"

UCLASS()
class ARatRaceTugArena : public ARatRaceArenaBuilder
{
	GENERATED_BODY()

public:
	ARatRaceTugArena();
	virtual void BeginPlay() override;
	static constexpr int32 SectionCount = 3;
	static FVector PlayerDirection(int32 Index, int32 Count);
	static FVector PlatformPosition(int32 Index, int32 Count, float Progress);
	void ResetPlatforms(int32 Count);
	void UpdateSections(const double* DropTimes, double Elapsed);
	void UpdateRope(const FVector& Knot, TConstArrayView<FVector> RopeEnds, uint8 AttachedPlayers);

protected:
	virtual void BuildPlaySpace() override;

private:
	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> Sections;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> Ropes;

	UPROPERTY(Transient)
	TObjectPtr<UStaticMeshComponent> KnotMesh;

	UPROPERTY()
	TObjectPtr<UStaticMesh> CylinderMesh;
};
