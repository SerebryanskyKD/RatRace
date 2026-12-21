#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "RatRacePlayerController.generated.h"

class UInputAction;
class UInputMappingContext;
class ULocalPlayer;
class ARatRaceCharacter;
class SWidget;
struct FInputActionValue;

/**
 * One controller per local player. Views the world through the shared arena camera and
 * builds its Enhanced Input actions/mapping context at runtime (no .uasset needed).
 */
UCLASS()
class RATRACE_API ARatRacePlayerController : public APlayerController
{
	GENERATED_BODY()

public:
	ARatRacePlayerController();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void ReceivedPlayer() override;
	virtual bool InputKey(const FInputKeyEventArgs& Params) override;

	/** Restores GameOnly input mode, viewport capture/ignore flags, and Slate viewport focus for player 0. */
	UFUNCTION(BlueprintCallable, Category = "RatRace|Input")
	void RestoreGameplayInputMode();

	/** Switches player 0 to UIOnly cursor/viewport flags and optionally focuses the pause menu widget. */
	void SetPauseMenuInputMode(TSharedPtr<SWidget> FocusWidget = nullptr);

	/** Removes gameplay Enhanced Input mapping context, clears movement lock, and releases any active tail grab. */
	UFUNCTION(BlueprintCallable, Category = "RatRace|Input")
	void CleanupGameplayInput();

	/** Cleans up arena gameplay input and restores menu UIOnly cursor/viewport flags for player 0. */
	UFUNCTION(BlueprintCallable, Category = "RatRace|Input")
	void PrepareForMainMenuReturn();

	UFUNCTION(BlueprintPure, Category = "RatRace|Input")
	bool HasGameplayMappingContext() const;

	bool HasKeyboardMappings() const;
	bool HasTugMappings() const;

	UFUNCTION(BlueprintCallable, Category = "RatRace|Input")
	bool RequestReturnToMainMenu();

	bool HasReturnToMenuMappings() const;

	UFUNCTION(BlueprintCallable, Category = "RatRace|Input")
	bool RequestTogglePause();

	bool HasPauseMappings() const;

	/** Triggers the primary interact action (E / RT): mode-specific action (e.g. Plague bite) or tail grab. */
	UFUNCTION(BlueprintCallable, Category = "RatRace|Input")
	bool RequestInteractAction();

protected:
	virtual void OnPossess(APawn* InPawn) override;
	virtual void OnUnPossess() override;
	virtual void SetupInputComponent() override;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "RatRace|Input", meta = (ClampMin = "0", ClampMax = "1"))
	float StickDeadZone = 0.2f;

	/** Adds WASD + Space for the first local player (handy for debugging without a pad). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "RatRace|Input")
	bool bKeyboardForFirstPlayer = true;

private:
	void CreateInputActions();
	void AddMappingContext();
	void AddTugInput();
	void HandleTugCue(int32 KeyboardPlayerIndex, int32 CueIndex);
	void ViewArenaCamera();

	void HandleMove(const FInputActionValue& Value);
	void HandleJumpStarted();
	void HandleJumpCompleted();
	void HandleGrabStarted();
	void HandleGrabTriggered();
	void HandleGrabCompleted();
	void HandleReturnToMenuStarted();
	void HandlePauseStarted();

	UPROPERTY(Transient)
	TObjectPtr<UInputAction> MoveAction;

	UPROPERTY(Transient)
	TObjectPtr<UInputAction> JumpAction;

	UPROPERTY(Transient)
	TObjectPtr<UInputAction> GrabAction;

	UPROPERTY(Transient)
	TObjectPtr<UInputAction> ReturnToMenuAction;

	UPROPERTY(Transient)
	TObjectPtr<UInputAction> PauseAction;

	UPROPERTY(Transient)
	TObjectPtr<UInputMappingContext> MappingContext;

	UPROPERTY(Transient)
	TObjectPtr<UInputMappingContext> TugMappingContext;

	TArray<uint32> TugBindingHandles;

	TWeakObjectPtr<ULocalPlayer> RegisteredLocalPlayer;
	TWeakObjectPtr<ARatRaceCharacter> ControlledRat;
	bool bConsumeCurrentInteractHold = false;
};
