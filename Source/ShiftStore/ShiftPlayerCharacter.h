#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "ShiftTypes.h" 
#include "Animation/AnimMontage.h"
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
	void ApplyMouseLook(float DeltaX, float DeltaY);
	bool IsGrabbed() const { return GrabbingMonster.IsValid(); }

	void PickupItem(AShiftItem* Item);
	void DropHeldItem();
	void ConsumeHeldItem();

#if WITH_DEV_AUTOMATION_TESTS
	/** Test-only path for the Enhanced Input interaction state. */
	void TestSetInteract(bool bPressed);
#endif

	UPROPERTY(EditDefaultsOnly, Category = "Animation")
	UAnimMontage* AttackMontage; // 在蓝图中指定蒙太奇资产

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

protected:
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void SetupPlayerInputComponent(class UInputComponent* PlayerInputComponent) override;

private:
	void PlayerAttackMontage();
	FVector ReleaseLocation(const AShiftItem& Item) const;
	void UpdateGrabCamera(float DeltaSeconds);
	bool bGrabCameraActive = false;
	float GrabCameraTime = 0.f;
	FRotator GrabStartRotation = FRotator::ZeroRotator;
	void UpdateFocusAndInteraction(float DeltaSeconds, bool bInteractJustPressed, bool bInteractDown, bool bThrowJustPressed);
	FName ExtractSkuTag(const AActor* Actor) const;

	FVector2D PreviousMenuMouse = FVector2D(-1.f, -1.f);
	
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
