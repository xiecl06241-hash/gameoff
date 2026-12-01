#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "ShiftTypes.h"
#include "ShiftPlayerCharacter.generated.h"

class UCameraComponent;
class AShiftItem;
class AShiftTaskTarget;
class AShiftCustomer;
class UInputAction;
class UInputMappingContext;
struct FInputActionValue;

UCLASS()
class SHIFTSTORE_API AShiftPlayerCharacter : public ACharacter
{
	GENERATED_BODY()

public:
	AShiftPlayerCharacter();

	void OnGrabbedByMonster(AShiftCustomer* Monster, bool bUnseenAmbush);
	void ReleaseFromGrab(bool bEscaped = true);
	void ResetGrabCamera();
	void StartResidentJumpscare(const FVector& FaceTarget, float TotalDuration = 1.15f);
	bool IsInResidentJumpscare() const { return ResidentJumpscareTimeLeft > 0.f; }
	void ApplyMouseLook(float DeltaX, float DeltaY);
	bool IsGrabbed() const { return GrabbingMonster.IsValid(); }

	void PickupItem(AShiftItem* Item);
	void DropHeldItem();
	void ConsumeHeldItem();

	UPROPERTY(VisibleAnywhere) TObjectPtr<UCameraComponent> FirstPersonCamera;
	UPROPERTY(VisibleAnywhere) TObjectPtr<USceneComponent> HoldMount;

	UPROPERTY(EditDefaultsOnly, Category="Input")
	TObjectPtr<UInputMappingContext> GameplayContext;

	UPROPERTY(EditDefaultsOnly, Category="Input")
	TObjectPtr<UInputAction> MoveAction;

	UPROPERTY(EditDefaultsOnly, Category="Input")
	TObjectPtr<UInputAction> LookMouseAction;

	UPROPERTY(EditDefaultsOnly, Category="Input")
	TObjectPtr<UInputAction> LookGamepadAction;

	UPROPERTY(EditDefaultsOnly, Category="Input")
	TObjectPtr<UInputAction> InteractAction;

	UPROPERTY(EditDefaultsOnly, Category="Input")
	TObjectPtr<UInputAction> ThrowAction;

	UPROPERTY(EditDefaultsOnly, Category="Input")
	TObjectPtr<UInputAction> DropAction;

	UPROPERTY(EditDefaultsOnly, Category="Input")
	TObjectPtr<UInputAction> TaskAction;

	UPROPERTY(EditDefaultsOnly, Category="Input")
	TObjectPtr<UInputAction> SprintAction;

	UPROPERTY(EditDefaultsOnly, Category="Input")
	TObjectPtr<UInputAction> PauseAction;

	UPROPERTY(EditDefaultsOnly, Category="Input")
	TObjectPtr<UInputAction> RulesAction;

	UPROPERTY(EditDefaultsOnly, Category="Input")
	float GamepadLookScale = 2.0f;

	TWeakObjectPtr<AShiftItem> HeldItem;
	TWeakObjectPtr<AShiftTaskTarget> FocusedTask;
	TWeakObjectPtr<AShiftCustomer> GrabbingMonster;

	FString CrosshairPrompt;
	float HoldProgress = 0.f;      // 0..1 for current chore
	float StruggleProgress = 0.f;  // 0..1 when grabbed
	float Stamina = 100.f;         // 0..100 for [Shift] sprint
	bool bIsSprinting = false;
	float SprintRecoverDelay = 0.f;
	float PhaseSnapFovKick = 0.f;  // 0..1 dimensional camera punch on [Q] Phase Shift
	float FootstepTimer = 0.f;
	float ResidentBlackoutAlpha = 0.f; // 0..1 involuntary eye-close blackout at end of Steward jumpscare
	float ResidentFlashAlpha = 0.f;    // 0..1 crimson startle flash during Steward jumpscare

protected:
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void SetupPlayerInputComponent(class UInputComponent* PlayerInputComponent) override;

private:
	FVector ReleaseLocation(const AShiftItem& Item) const;
	void UpdateGrabCamera(float DeltaSeconds);
	bool bGrabCameraActive = false;
	float GrabCameraTime = 0.f;
	FRotator GrabStartRotation = FRotator::ZeroRotator;
	void UpdateFocusAndInteraction(float DeltaSeconds, bool bInteractJustPressed, bool bInteractDown, bool bThrowJustPressed, bool bRefuseJustPressed);
	FName ExtractSkuTag(const AActor* Actor) const;

	FVector2D PreviousMenuMouse = FVector2D(-1.f, -1.f);
	bool bPrevInteractDown = false;
	bool bPrevThrowDown = false;
	float ResidentJumpscareTimeLeft = 0.f;
	float ResidentJumpscareTotal = 1.15f;
	FVector ResidentJumpscareTarget = FVector::ZeroVector;
	bool bResidentEjectedToNormal = false;

	FVector2D MoveInput = FVector2D::ZeroVector;
	bool bSprintHeld = false;
	bool bInteractHeld = false;
	bool bInteractPressed = false;
	bool bThrowHeld = false;
	bool bThrowPressed = false;

	bool CanAcceptGameplayInput() const;

	void OnMove(const FInputActionValue& Value);
	void OnMoveCompleted(const FInputActionValue& Value);

	void OnLookMouse(const FInputActionValue& Value);
	void OnLookGamepad(const FInputActionValue& Value);

	void OnInteractStarted(const FInputActionValue& Value);
	void OnInteractCompleted(const FInputActionValue& Value);

	void OnThrowStarted(const FInputActionValue& Value);
	void OnThrowCompleted(const FInputActionValue& Value);

	void OnDrop(const FInputActionValue& Value);
	void OnTask(const FInputActionValue& Value);

	void OnSprintStarted(const FInputActionValue& Value);
	void OnSprintCompleted(const FInputActionValue& Value);

	void OnPause(const FInputActionValue& Value);
	void OnRules(const FInputActionValue& Value);
};
