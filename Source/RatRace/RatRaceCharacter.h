#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "RatRaceCharacter.generated.h"

class UStaticMeshComponent;
class UMaterialInstanceDynamic;
class URatRaceTailComponent;
class UAnimSequence;
class USkeletalMesh;
class USkeletalMeshComponent;

/** Player pawn viewed through the shared arena camera. */
UCLASS()
class RATRACE_API ARatRaceCharacter : public ACharacter
{
	GENERATED_BODY()

public:
	ARatRaceCharacter();

	virtual void PostInitializeComponents() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void OnJumped_Implementation() override;
	virtual void Landed(const FHitResult& Hit) override;
	virtual void AddMovementInput(FVector WorldDirection, float ScaleValue = 1.0f, bool bForce = false) override;

	UFUNCTION(BlueprintCallable, Category = "RatRace")
	void SetPlayerColor(FLinearColor InColor);

	UFUNCTION(BlueprintPure, Category = "RatRace")
	FLinearColor GetPlayerColor() const { return PlayerColor; }

	UFUNCTION(BlueprintPure, Category = "RatRace|Tail")
	URatRaceTailComponent* GetTail() const { return Tail; }

	UFUNCTION(BlueprintCallable, Category = "RatRace|Plague")
	void SetPlagueInfected(bool bInInfected);

	UFUNCTION(BlueprintPure, Category = "RatRace|Plague")
	bool IsPlagueInfected() const { return bPlagueInfected; }

	UFUNCTION(BlueprintCallable, Category = "RatRace|Plague")
	void SetPlagueStunned(bool bInStunned);

	UFUNCTION(BlueprintPure, Category = "RatRace|Plague")
	bool IsPlagueStunned() const { return bPlagueStunned; }

	UFUNCTION(BlueprintCallable, Category = "RatRace|Movement")
	void SetSpeedMultiplier(float InMultiplier);

	UFUNCTION(BlueprintPure, Category = "RatRace|Movement")
	float GetSpeedMultiplier() const { return SpeedMultiplier; }

	UFUNCTION(BlueprintPure, Category = "RatRace|Movement")
	float GetBaseWalkSpeed() const { return WalkSpeed; }

	/** Drives a temporary visual burst ring around the rat when plague transfers (Alpha in [0, 1]). */
	void SetPlagueTransferFlash(float Alpha);

	/** Resets plague markers, stun state, transfer flash, and walk speed multiplier back to defaults. */
	UFUNCTION(BlueprintCallable, Category = "RatRace|Plague")
	void ClearPlagueVisualAndMovementState();

	UStaticMeshComponent* GetPlagueAuraMesh() const { return PlagueAuraMesh; }
	UStaticMeshComponent* GetPlagueMarkerMesh() const { return PlagueMarkerMesh; }
	UStaticMeshComponent* GetStunMarkerMesh() const { return StunMarkerMesh; }

protected:
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UStaticMeshComponent> BodyMesh;

	/** Small cube in front of the body so the facing direction is readable from above. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UStaticMeshComponent> NoseMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UStaticMeshComponent> TailMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<URatRaceTailComponent> Tail;

	/** Ground-level toxic ring under the plague rat; keeps the body's player color clearly visible. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UStaticMeshComponent> PlagueAuraMesh;

	/** Overhead toxic beacon identifying the plagued rat from the shared top-down camera. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UStaticMeshComponent> PlagueMarkerMesh;

	/** Overhead amber stun indicator displayed while a bitten rat is briefly stunned. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UStaticMeshComponent> StunMarkerMesh;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "RatRace|Appearance")
	FLinearColor PlayerColor = FLinearColor::White;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "RatRace|Appearance")
	FLinearColor NoseColor = FLinearColor(0.02f, 0.02f, 0.02f);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "RatRace|Movement", meta = (ClampMin = "0"))
	float WalkSpeed = 600.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "RatRace|Movement", meta = (ClampMin = "0"))
	float JumpVelocity = 700.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "RatRace|Movement", meta = (ClampMin = "0", ClampMax = "1"))
	float AirControlAmount = 0.6f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "RatRace|Movement", meta = (ClampMin = "0"))
	float GravityScaleAmount = 1.5f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "RatRace|Movement")
	float TurnRateYaw = 720.f;

private:
	enum class EVisualAnimation : uint8
	{
		Idle, Walk, Run, Jump, Fall, Land, Grab, Tug, Stunned, Victory, Balance, Count
	};

	void ApplyMovementSettings();
	void RefreshMovementSpeed();
	void InitializeRatVisuals();
	void RefreshRatMesh();
	EVisualAnimation SelectVisualAnimation(float DeltaSeconds) const;
	void PlayVisualAnimation(EVisualAnimation Animation, bool bRestart = false);

	UPROPERTY(VisibleAnywhere, Category = "Components")
	TObjectPtr<USkeletalMeshComponent> ScarfMesh;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> ScarfMaterial;

	UPROPERTY(Transient)
	TObjectPtr<USkeletalMesh> NormalRatMesh;

	UPROPERTY(Transient)
	TObjectPtr<USkeletalMesh> PlagueRatMesh;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UAnimSequence>> VisualAnimations;

	EVisualAnimation CurrentAnimation = EVisualAnimation::Idle;
	FVector PreviousVisualLocation = FVector::ZeroVector;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> BodyMaterial;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> NoseMaterial;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> PlagueAuraMaterial;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> PlagueMarkerMaterial;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> StunMarkerMaterial;

	float SpeedMultiplier = 1.f;
	float TransferFlashAlpha = 0.f;
	bool bPlagueInfected = false;
	bool bPlagueStunned = false;
};
