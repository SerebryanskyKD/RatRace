#include "RatRacePlayerController.h"

#include "Camera/CameraActor.h"
#include "Camera/PlayerCameraManager.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/Character.h"
#include "InputAction.h"
#include "InputKeyEventArgs.h"
#include "InputMappingContext.h"
#include "InputModifiers.h"
#include "InputTriggers.h"
#include "RatRaceCharacter.h"
#include "RatRaceGameMode.h"
#include "RatRaceTailComponent.h"
#include "RatRaceTugMode.h"
#include "Widgets/SViewport.h"

ARatRacePlayerController::ARatRacePlayerController()
{
	// Otherwise Possess() would switch the view target to the pawn.
	bAutoManageActiveCameraTarget = false;
}

void ARatRacePlayerController::BeginPlay()
{
	Super::BeginPlay();
	AddMappingContext();
	RestoreGameplayInputMode();
	ViewArenaCamera();
}

void ARatRacePlayerController::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	CleanupGameplayInput();
	Super::EndPlay(EndPlayReason);
}

void ARatRacePlayerController::ReceivedPlayer()
{
	Super::ReceivedPlayer();
	// Controllers created by UGameplayStatics::CreatePlayer begin play *before* they get their
	// ULocalPlayer, so the mapping context can only be added once the player arrives.
	AddMappingContext();
	RestoreGameplayInputMode();
}

bool ARatRacePlayerController::InputKey(const FInputKeyEventArgs& Params)
{
	// An OS repeat can restore a held key after the pause menu flushes input.
	if (TugMappingContext && (Params.Event == IE_Repeat || Params.Event == IE_DoubleClick)
		&& TugMappingContext->GetMappings().ContainsByPredicate([&Params](const FEnhancedActionKeyMapping& Mapping)
		{
			return Mapping.Key == Params.Key;
		}))
	{
		return true;
	}
	return Super::InputKey(Params);
}

void ARatRacePlayerController::RestoreGameplayInputMode()
{
	ULocalPlayer* LocalPlayer = GetLocalPlayer();
	if (!LocalPlayer || LocalPlayer->GetLocalPlayerIndex() != 0)
	{
		return;
	}

	SetShowMouseCursor(false);

	FInputModeGameOnly GameOnlyMode;
	GameOnlyMode.SetConsumeCaptureMouseDown(false);
	SetInputMode(GameOnlyMode);

	UWorld* World = GetWorld();
	UGameViewportClient* Viewport = World ? World->GetGameViewport() : nullptr;
	if (!Viewport)
	{
		return;
	}

	// FInputModeUIOnly sets bIgnoreInput, NoCapture, and DoNotLock on the persistent UGameViewportClient
	// which survives OpenLevel. FInputModeGameOnly::ApplyInputMode only clears these when SViewport exists,
	// so reset them unconditionally before restoring Slate focus.
	Viewport->SetIgnoreInput(false);
	Viewport->SetMouseLockMode(EMouseLockMode::LockOnCapture);
	Viewport->SetMouseCaptureMode(EMouseCaptureMode::CapturePermanently_IncludingInitialMouseDown);

	if (FSlateApplication::IsInitialized() && World->IsGameWorld())
	{
		if (TSharedPtr<SViewport> ViewportWidget = Viewport->GetGameViewportWidget())
		{
			FSlateApplication::Get().SetAllUserFocusToGameViewport(EFocusCause::SetDirectly);
			FSlateApplication::Get().SetKeyboardFocus(ViewportWidget.ToSharedRef(), EFocusCause::SetDirectly);
		}
	}
}

void ARatRacePlayerController::SetPauseMenuInputMode(TSharedPtr<SWidget> FocusWidget)
{
	ULocalPlayer* LocalPlayer = GetLocalPlayer();
	if (!LocalPlayer || LocalPlayer->GetLocalPlayerIndex() != 0)
	{
		return;
	}

	SetShowMouseCursor(true);

	FInputModeUIOnly UIOnlyMode;
	UIOnlyMode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
	if (FocusWidget.IsValid())
	{
		UIOnlyMode.SetWidgetToFocus(FocusWidget);
	}
	SetInputMode(UIOnlyMode);

	UWorld* World = GetWorld();
	if (UGameViewportClient* Viewport = World ? World->GetGameViewport() : nullptr)
	{
		Viewport->SetIgnoreInput(true);
		Viewport->SetMouseLockMode(EMouseLockMode::DoNotLock);
		Viewport->SetMouseCaptureMode(EMouseCaptureMode::NoCapture);
	}

	if (FSlateApplication::IsInitialized() && FocusWidget.IsValid())
	{
		FSlateApplication::Get().SetAllUserFocus(FocusWidget.ToSharedRef(), EFocusCause::SetDirectly);
		FSlateApplication::Get().SetKeyboardFocus(FocusWidget.ToSharedRef(), EFocusCause::SetDirectly);
	}
}

void ARatRacePlayerController::CleanupGameplayInput()
{
	if (MappingContext)
	{
		ULocalPlayer* LocalPlayer = GetLocalPlayer();
		if (!LocalPlayer)
		{
			LocalPlayer = RegisteredLocalPlayer.Get();
		}
		if (LocalPlayer)
		{
			if (UEnhancedInputLocalPlayerSubsystem* Subsystem = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(LocalPlayer))
			{
				Subsystem->RemoveMappingContext(MappingContext);
				if (TugMappingContext)
				{
					Subsystem->RemoveMappingContext(TugMappingContext);
				}
			}
		}
	}

	if (UEnhancedInputComponent* EnhancedInput = Cast<UEnhancedInputComponent>(InputComponent))
	{
		for (uint32 Handle : TugBindingHandles)
		{
			EnhancedInput->RemoveBindingByHandle(Handle);
		}
	}
	TugBindingHandles.Reset();
	TugMappingContext = nullptr;
	RegisteredLocalPlayer.Reset();
	bConsumeCurrentInteractHold = false;
	ResetIgnoreMoveInput();

	ARatRaceCharacter* PawnRat = Cast<ARatRaceCharacter>(GetPawn());
	if (PawnRat)
	{
		if (URatRaceTailComponent* Tail = PawnRat->GetTail())
		{
			Tail->Release();
		}
	}

	if (ARatRaceCharacter* TrackedRat = ControlledRat.Get())
	{
		if (TrackedRat != PawnRat)
		{
			if (URatRaceTailComponent* Tail = TrackedRat->GetTail())
			{
				Tail->Release();
			}
		}
	}
}

void ARatRacePlayerController::PrepareForMainMenuReturn()
{
	CleanupGameplayInput();

	ULocalPlayer* LocalPlayer = GetLocalPlayer();
	if (!LocalPlayer || LocalPlayer->GetLocalPlayerIndex() != 0)
	{
		return;
	}

	SetShowMouseCursor(true);

	FInputModeUIOnly UIOnlyMode;
	UIOnlyMode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
	SetInputMode(UIOnlyMode);

	UWorld* World = GetWorld();
	if (UGameViewportClient* Viewport = World ? World->GetGameViewport() : nullptr)
	{
		Viewport->SetIgnoreInput(true);
		Viewport->SetMouseLockMode(EMouseLockMode::DoNotLock);
		Viewport->SetMouseCaptureMode(EMouseCaptureMode::NoCapture);
	}
}

bool ARatRacePlayerController::HasGameplayMappingContext() const
{
	if (!MappingContext)
	{
		return false;
	}

	const ULocalPlayer* LocalPlayer = GetLocalPlayer();
	if (!LocalPlayer)
	{
		return false;
	}

	const UEnhancedInputLocalPlayerSubsystem* Subsystem =
		ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(LocalPlayer);
	return Subsystem && Subsystem->HasMappingContext(MappingContext);
}

bool ARatRacePlayerController::HasKeyboardMappings() const
{
	if (!MappingContext)
	{
		return false;
	}

	bool bHasW = false;
	bool bHasSpace = false;
	bool bHasGrab = false;
	for (const FEnhancedActionKeyMapping& Mapping : MappingContext->GetMappings())
	{
		if (Mapping.Key == EKeys::W)
		{
			bHasW = true;
		}
		else if (Mapping.Key == EKeys::SpaceBar)
		{
			bHasSpace = true;
		}
		else if (Mapping.Key == EKeys::E)
		{
			bHasGrab = true;
		}
	}
	return bHasW && bHasSpace && bHasGrab;
}

bool ARatRacePlayerController::RequestReturnToMainMenu()
{
	if (ARatRaceGameMode* GameMode = GetWorld() ? GetWorld()->GetAuthGameMode<ARatRaceGameMode>() : nullptr)
	{
		return GameMode->ReturnToMainMenu();
	}

	return false;
}

bool ARatRacePlayerController::HasReturnToMenuMappings() const
{
	if (!MappingContext || !ReturnToMenuAction)
	{
		return false;
	}

	const ULocalPlayer* LocalPlayer = GetLocalPlayer();
	const bool bExpectKeyboardMappings = bKeyboardForFirstPlayer && LocalPlayer && LocalPlayer->GetLocalPlayerIndex() == 0;

	bool bHasGamepadB = false;
	bool bHasM = false;
	bool bHasEscape = false;
	for (const FEnhancedActionKeyMapping& Mapping : MappingContext->GetMappings())
	{
		if (Mapping.Action != ReturnToMenuAction)
		{
			continue;
		}

		if (Mapping.Key == EKeys::Gamepad_FaceButton_Right)
		{
			bHasGamepadB = true;
		}
		else if (Mapping.Key == EKeys::M)
		{
			bHasM = true;
		}
		else if (Mapping.Key == EKeys::Escape)
		{
			bHasEscape = true;
		}
	}

	return bExpectKeyboardMappings
		? (bHasGamepadB && bHasM && bHasEscape)
		: (bHasGamepadB && !bHasM && !bHasEscape);
}

bool ARatRacePlayerController::RequestTogglePause()
{
	if (ARatRaceGameMode* GameMode = GetWorld() ? GetWorld()->GetAuthGameMode<ARatRaceGameMode>() : nullptr)
	{
		return GameMode->TogglePauseMenu();
	}

	return false;
}

bool ARatRacePlayerController::HasPauseMappings() const
{
	if (!MappingContext || !PauseAction)
	{
		return false;
	}

	const ULocalPlayer* LocalPlayer = GetLocalPlayer();
	const bool bExpectKeyboardMappings = bKeyboardForFirstPlayer && LocalPlayer && LocalPlayer->GetLocalPlayerIndex() == 0;

	bool bHasGamepadStart = false;
	bool bHasEscape = false;
	for (const FEnhancedActionKeyMapping& Mapping : MappingContext->GetMappings())
	{
		if (Mapping.Action != PauseAction)
		{
			continue;
		}

		if (Mapping.Key == EKeys::Gamepad_Special_Right)
		{
			bHasGamepadStart = true;
		}
		else if (Mapping.Key == EKeys::Escape)
		{
			bHasEscape = true;
		}
	}

	return bExpectKeyboardMappings
		? (bHasGamepadStart && bHasEscape)
		: (bHasGamepadStart && !bHasEscape);
}

void ARatRacePlayerController::OnPossess(APawn* InPawn)
{
	Super::OnPossess(InPawn);
	ControlledRat = Cast<ARatRaceCharacter>(InPawn);
	ViewArenaCamera();
}

void ARatRacePlayerController::SetupInputComponent()
{
	Super::SetupInputComponent();
	CreateInputActions();

	UEnhancedInputComponent* EnhancedInput = Cast<UEnhancedInputComponent>(InputComponent);
	if (!EnhancedInput)
	{
		UE_LOG(LogTemp, Error, TEXT("RatRace: InputComponent is not UEnhancedInputComponent, check DefaultInputComponentClass in DefaultInput.ini"));
		return;
	}

	EnhancedInput->BindAction(MoveAction, ETriggerEvent::Triggered, this, &ARatRacePlayerController::HandleMove);
	EnhancedInput->BindAction(JumpAction, ETriggerEvent::Started, this, &ARatRacePlayerController::HandleJumpStarted);
	EnhancedInput->BindAction(JumpAction, ETriggerEvent::Completed, this, &ARatRacePlayerController::HandleJumpCompleted);
	EnhancedInput->BindAction(GrabAction, ETriggerEvent::Started, this, &ARatRacePlayerController::HandleGrabStarted);
	EnhancedInput->BindAction(GrabAction, ETriggerEvent::Triggered, this, &ARatRacePlayerController::HandleGrabTriggered);
	EnhancedInput->BindAction(GrabAction, ETriggerEvent::Completed, this, &ARatRacePlayerController::HandleGrabCompleted);
	EnhancedInput->BindAction(ReturnToMenuAction, ETriggerEvent::Started, this, &ARatRacePlayerController::HandleReturnToMenuStarted);
	EnhancedInput->BindAction(PauseAction, ETriggerEvent::Started, this, &ARatRacePlayerController::HandlePauseStarted);
	AddTugInput();
}

void ARatRacePlayerController::CreateInputActions()
{
	if (MoveAction)
	{
		return;
	}

	MoveAction = NewObject<UInputAction>(this, TEXT("IA_Move"));
	MoveAction->ValueType = EInputActionValueType::Axis2D;

	JumpAction = NewObject<UInputAction>(this, TEXT("IA_Jump"));
	JumpAction->ValueType = EInputActionValueType::Boolean;

	GrabAction = NewObject<UInputAction>(this, TEXT("IA_Grab"));
	GrabAction->ValueType = EInputActionValueType::Boolean;

	ReturnToMenuAction = NewObject<UInputAction>(this, TEXT("IA_ReturnToMenu"));
	ReturnToMenuAction->ValueType = EInputActionValueType::Boolean;

	PauseAction = NewObject<UInputAction>(this, TEXT("IA_Pause"));
	PauseAction->ValueType = EInputActionValueType::Boolean;
	PauseAction->bTriggerWhenPaused = true;
}

void ARatRacePlayerController::AddMappingContext()
{
	ULocalPlayer* LocalPlayer = GetLocalPlayer();
	if (!LocalPlayer)
	{
		return;
	}

	UEnhancedInputLocalPlayerSubsystem* Subsystem = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(LocalPlayer);
	if (!Subsystem)
	{
		return;
	}

	CreateInputActions();

	if (!MappingContext)
	{
		MappingContext = NewObject<UInputMappingContext>(this, TEXT("IMC_RatRace"));

		// Gamepad: the device -> player routing is done by the engine (gamepad N -> local player N,
		// see bOffsetPlayerGamepadIds), so every player maps the same keys.
		FEnhancedActionKeyMapping& StickMapping = MappingContext->MapKey(MoveAction, EKeys::Gamepad_Left2D);
		UInputModifierDeadZone* DeadZone = NewObject<UInputModifierDeadZone>(MappingContext);
		DeadZone->Type = EDeadZoneType::Radial;
		DeadZone->LowerThreshold = StickDeadZone;
		StickMapping.Modifiers.Add(DeadZone);

		MappingContext->MapKey(JumpAction, EKeys::Gamepad_FaceButton_Bottom);
		MappingContext->MapKey(GrabAction, EKeys::Gamepad_RightTrigger);
		MappingContext->MapKey(ReturnToMenuAction, EKeys::Gamepad_FaceButton_Right);
		MappingContext->MapKey(PauseAction, EKeys::Gamepad_Special_Right);

		// Keyboard always routes to the first local player, so only map it there.
		if (bKeyboardForFirstPlayer && LocalPlayer->GetLocalPlayerIndex() == 0)
		{
			// Keys produce (1,0,0); swizzle moves the value to Y for forward/back, negate flips it.
			UInputModifierSwizzleAxis* ToY = NewObject<UInputModifierSwizzleAxis>(MappingContext);
			ToY->Order = EInputAxisSwizzle::YXZ;
			UInputModifierNegate* Negate = NewObject<UInputModifierNegate>(MappingContext);

			MappingContext->MapKey(MoveAction, EKeys::W).Modifiers.Add(ToY);
			FEnhancedActionKeyMapping& Back = MappingContext->MapKey(MoveAction, EKeys::S);
			Back.Modifiers.Add(ToY);
			Back.Modifiers.Add(Negate);
			MappingContext->MapKey(MoveAction, EKeys::A).Modifiers.Add(Negate);
			MappingContext->MapKey(MoveAction, EKeys::D);

			MappingContext->MapKey(JumpAction, EKeys::SpaceBar);
			MappingContext->MapKey(GrabAction, EKeys::E);
			MappingContext->MapKey(ReturnToMenuAction, EKeys::M);
			MappingContext->MapKey(ReturnToMenuAction, EKeys::Escape);
			MappingContext->MapKey(PauseAction, EKeys::Escape);
		}
	}

	if (!Subsystem->HasMappingContext(MappingContext))
	{
		Subsystem->AddMappingContext(MappingContext, 0);
	}
	RegisteredLocalPlayer = LocalPlayer;
	AddTugInput();
}

void ARatRacePlayerController::AddTugInput()
{
	ULocalPlayer* LocalPlayer = GetLocalPlayer();
	UEnhancedInputComponent* Input = Cast<UEnhancedInputComponent>(InputComponent);
	if (TugMappingContext || !LocalPlayer || !Input || !GetWorld()->GetAuthGameMode<ARatRaceTugMode>())
	{
		return;
	}
	UEnhancedInputLocalPlayerSubsystem* Subsystem = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(LocalPlayer);
	if (!Subsystem)
	{
		return;
	}
	TugMappingContext = NewObject<UInputMappingContext>(this);
	const int32 LastRow = LocalPlayer->GetLocalPlayerIndex() == 0 ? 3 : INDEX_NONE;
	for (int32 PlayerIndex = INDEX_NONE; PlayerIndex <= LastRow; ++PlayerIndex)
	{
		for (int32 Cue = 0; Cue < ARatRaceTugMode::CueCount; ++Cue)
		{
			UInputAction* Action = NewObject<UInputAction>(TugMappingContext);
			Action->bConsumeInput = false;
			Action->Triggers.Add(NewObject<UInputTriggerPressed>(Action));
			TugMappingContext->MapKey(Action, ARatRaceTugMode::GetCueKey(PlayerIndex, Cue));
			TugBindingHandles.Add(Input->BindAction(Action, ETriggerEvent::Triggered, this,
				&ARatRacePlayerController::HandleTugCue, PlayerIndex, Cue).GetHandle());
		}
	}
	FModifyContextOptions Options;
	Options.bForceImmediately = true;
	Subsystem->AddMappingContext(TugMappingContext, 1, Options);
}

bool ARatRacePlayerController::HasTugMappings() const
{
	const ULocalPlayer* LocalPlayer = GetLocalPlayer();
	const UEnhancedInputLocalPlayerSubsystem* Subsystem = LocalPlayer ? ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(LocalPlayer) : nullptr;
	return Subsystem && TugMappingContext && Subsystem->HasMappingContext(TugMappingContext);
}

void ARatRacePlayerController::HandleTugCue(int32 KeyboardPlayerIndex, int32 CueIndex)
{
	if (ARatRaceTugMode* Mode = GetWorld()->GetAuthGameMode<ARatRaceTugMode>())
	{
		Mode->SubmitCue(this, KeyboardPlayerIndex, CueIndex);
	}
}

void ARatRacePlayerController::ViewArenaCamera()
{
	if (ARatRaceGameMode* GameMode = GetWorld()->GetAuthGameMode<ARatRaceGameMode>())
	{
		if (ACameraActor* Camera = GameMode->GetArenaCamera())
		{
			SetViewTarget(Camera);
		}
	}
}

void ARatRacePlayerController::HandleMove(const FInputActionValue& Value)
{
	if (ARatRaceGameMode* GameMode = GetWorld() ? GetWorld()->GetAuthGameMode<ARatRaceGameMode>() : nullptr)
	{
		if (GameMode->IsMatchPaused() || !GameMode->CanPlayerMoveOrJump(this))
		{
			return;
		}
	}

	APawn* ControlledPawn = GetPawn();
	if (!ControlledPawn)
	{
		return;
	}

	const FVector2D Input = Value.Get<FVector2D>();

	// Move relative to the shared camera's yaw (stick up = away from camera), ignoring pitch.
	// The controller rotation is meaningless here since nobody steers the camera.
	const float CameraYaw = PlayerCameraManager ? PlayerCameraManager->GetCameraRotation().Yaw : 0.f;
	const FRotator YawRotation(0.f, CameraYaw, 0.f);
	const FVector Forward = FRotationMatrix(YawRotation).GetUnitAxis(EAxis::X);
	const FVector Right = FRotationMatrix(YawRotation).GetUnitAxis(EAxis::Y);

	ControlledPawn->AddMovementInput(Forward, Input.Y);
	ControlledPawn->AddMovementInput(Right, Input.X);
}

void ARatRacePlayerController::HandleJumpStarted()
{
	if (ARatRaceGameMode* GameMode = GetWorld()->GetAuthGameMode<ARatRaceGameMode>())
	{
		if (GameMode->IsMatchPaused())
		{
			return;
		}
		if (GameMode->GetMatchPhase() == ERatRaceMatchPhase::MatchResults)
		{
			GameMode->StartNextMatch();
			return;
		}
		if (GameMode->GetMatchPhase() != ERatRaceMatchPhase::Playing || !GameMode->CanPlayerMoveOrJump(this))
		{
			return;
		}
	}

	if (ACharacter* ControlledCharacter = GetCharacter())
	{
		ControlledCharacter->Jump();
	}
}

void ARatRacePlayerController::HandleJumpCompleted()
{
	if (ACharacter* ControlledCharacter = GetCharacter())
	{
		ControlledCharacter->StopJumping();
	}
}

bool ARatRacePlayerController::RequestInteractAction()
{
	if (ARatRaceGameMode* GameMode = GetWorld() ? GetWorld()->GetAuthGameMode<ARatRaceGameMode>() : nullptr)
	{
		if (GameMode->IsMatchPaused() || GameMode->GetMatchPhase() != ERatRaceMatchPhase::Playing)
		{
			return false;
		}

		if (GameMode->HandleInteractActionStarted(this))
		{
			return true;
		}

		if (!GameMode->CanPlayerUseTailGrab(this))
		{
			return false;
		}
	}

	if (ARatRaceCharacter* Rat = Cast<ARatRaceCharacter>(GetPawn()))
	{
		if (URatRaceTailComponent* Tail = Rat->GetTail())
		{
			return Tail->TryGrab();
		}
	}

	return false;
}

void ARatRacePlayerController::HandleGrabStarted()
{
	bConsumeCurrentInteractHold = false;
	if (ARatRaceGameMode* GameMode = GetWorld() ? GetWorld()->GetAuthGameMode<ARatRaceGameMode>() : nullptr)
	{
		if (GameMode->IsMatchPaused() || GameMode->GetMatchPhase() != ERatRaceMatchPhase::Playing)
		{
			bConsumeCurrentInteractHold = true;
			return;
		}

		// Mode-specific interact (e.g., Plague Rat bite) consumes the entire button press so releasing or
		// continuing to hold the same button never accidentally grabs a tail right after role transfer.
		if (GameMode->HandleInteractActionStarted(this))
		{
			bConsumeCurrentInteractHold = true;
			return;
		}
	}
}

void ARatRacePlayerController::HandleGrabTriggered()
{
	if (bConsumeCurrentInteractHold)
	{
		return;
	}

	if (ARatRaceGameMode* GameMode = GetWorld()->GetAuthGameMode<ARatRaceGameMode>())
	{
		if (GameMode->IsMatchPaused()
			|| GameMode->GetMatchPhase() != ERatRaceMatchPhase::Playing
			|| !GameMode->CanPlayerUseTailGrab(this))
		{
			return;
		}
	}

	if (ARatRaceCharacter* Rat = Cast<ARatRaceCharacter>(GetPawn()))
	{
		if (URatRaceTailComponent* Tail = Rat->GetTail())
		{
			Tail->TryGrab();
		}
	}
}

void ARatRacePlayerController::HandleGrabCompleted()
{
	bConsumeCurrentInteractHold = false;
	if (ARatRaceCharacter* Rat = Cast<ARatRaceCharacter>(GetPawn()))
	{
		if (URatRaceTailComponent* Tail = Rat->GetTail())
		{
			Tail->Release();
		}
	}
}

void ARatRacePlayerController::HandleReturnToMenuStarted()
{
	if (ARatRaceGameMode* GameMode = GetWorld() ? GetWorld()->GetAuthGameMode<ARatRaceGameMode>() : nullptr)
	{
		if (GameMode->IsMatchPaused())
		{
			return;
		}
	}
	RequestReturnToMainMenu();
}

void ARatRacePlayerController::HandlePauseStarted()
{
	RequestTogglePause();
}

void ARatRacePlayerController::OnUnPossess()
{
	if (ARatRaceCharacter* Rat = ControlledRat.Get())
	{
		if (URatRaceTailComponent* Tail = Rat->GetTail())
		{
			Tail->Release();
		}
	}

	bConsumeCurrentInteractHold = false;
	ControlledRat.Reset();
	Super::OnUnPossess();
}
