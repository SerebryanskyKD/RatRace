#pragma once

#include "CoreMinimal.h"
#include "Components/SceneComponent.h"
#include "RatRaceTailComponent.generated.h"

class APawn;

/** Grab point on a pawn's tail and the logic for holding and pulling another pawn. */
UCLASS(ClassGroup = (RatRace), meta = (BlueprintSpawnableComponent))
class RATRACE_API URatRaceTailComponent : public USceneComponent
{
	GENERATED_BODY()

public:
	URatRaceTailComponent();

	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	UFUNCTION(BlueprintCallable, Category = "RatRace|Tail")
	bool TryGrab();

	UFUNCTION(BlueprintCallable, Category = "RatRace|Tail")
	void Release();

	UFUNCTION(BlueprintPure, Category = "RatRace|Tail")
	bool IsHoldingTail() const { return HeldTail.IsValid(); }

	UFUNCTION(BlueprintPure, Category = "RatRace|Tail")
	URatRaceTailComponent* GetHeldTail() const { return HeldTail.Get(); }

	UFUNCTION(BlueprintPure, Category = "RatRace|Tail")
	APawn* GetHolder() const { return Holder.IsValid() ? Cast<APawn>(Holder->GetOwner()) : nullptr; }

	/** World position where the owner reaches for another tail. */
	UFUNCTION(BlueprintPure, Category = "RatRace|Tail")
	FVector GetGrabPointLocation() const;

protected:
	// Matches A_Rat_Tug hand reach (wrists +15..+36, fingertips +25..+45) at tail height Z=-40.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "RatRace|Tail")
	FVector GrabPointOffset = FVector(30.f, 0.f, -40.f);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "RatRace|Tail", meta = (ClampMin = "0"))
	float GrabReach = 100.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "RatRace|Tail", meta = (ClampMin = "0"))
	float SlackLength = 10.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "RatRace|Tail", meta = (ClampMin = "1"))
	float PullRampLength = 30.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "RatRace|Tail", meta = (ClampMin = "0"))
	float MaxPullStrength = 2.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "RatRace|Tail", meta = (ClampMin = "0"))
	float GrabberRecoil = 0.5f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "RatRace|Tail", meta = (ClampMin = "0"))
	float BreakDistance = 200.f;

private:
	void ApplyPull(float DeltaTime);
	void SuspendOwnerOrientationToMovement();
	void RestoreOwnerOrientationToMovement();

	TWeakObjectPtr<URatRaceTailComponent> HeldTail;
	TWeakObjectPtr<URatRaceTailComponent> Holder;
	bool bHasSavedOrientationOverride = false;
	bool bOriginalOrientRotationToMovement = true;
};
