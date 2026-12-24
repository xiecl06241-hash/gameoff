#include "ShiftPlayerCharacter.h"
#include "ShiftLocalization.h"
#include "ShiftItem.h"
#include "ShiftTaskTarget.h"
#include "ShiftCustomer.h"
#include "ShiftDirector.h"
#include "ShiftStoreGameMode.h"
#include "ShiftHUD.h"
#include "ShiftPlayerController.h"
#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "InputCoreTypes.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "InputActionValue.h"

AShiftPlayerCharacter::AShiftPlayerCharacter()
{
	PrimaryActorTick.bCanEverTick = true;

	GetCapsuleComponent()->InitCapsuleSize(34.f, 96.f);
	GetCharacterMovement()->MaxWalkSpeed = 260.f;
	GetCharacterMovement()->JumpZVelocity = 0.f;

	FirstPersonCamera = CreateDefaultSubobject<UCameraComponent>(TEXT("FirstPersonCamera"));
	FirstPersonCamera->SetupAttachment(GetCapsuleComponent());
	FirstPersonCamera->SetRelativeLocation(FVector(0.f, 0.f, 66.f));
	FirstPersonCamera->bUsePawnControlRotation = true;
	FirstPersonCamera->SetFieldOfView(85.f);

	HoldMount = CreateDefaultSubobject<USceneComponent>(TEXT("HoldMount"));
	HoldMount->SetupAttachment(FirstPersonCamera);
	HoldMount->SetRelativeLocation(FVector(52.f, 22.f, -20.f));
}

void AShiftPlayerCharacter::BeginPlay()
{
	Super::BeginPlay();

	APlayerController* PC = Cast<APlayerController>(GetController());
	if (!PC)
	{
		return;
	}

	AShiftStoreGameMode* GM = GetWorld()
		? GetWorld()->GetAuthGameMode<AShiftStoreGameMode>()
		: nullptr;

	if (!GM)
	{
		return;
	}

	if (GM->Phase == EShiftPhase::LanguageSelection)
	{
		GM->OpenLanguageSelection();
		return;
	}

	// 只有真正进入游戏时才强制 GameOnly。
	// Title / NightIntro / Dawn / GameOver / Ending
	// 由 AShiftPlayerController::UpdateUIInputMode() 统一处理。
	if (GM->Phase == EShiftPhase::Working || GM->Phase == EShiftPhase::Cleanup)
	{
		PC->SetShowMouseCursor(false);
		FInputModeGameOnly Mode;
		PC->SetInputMode(Mode);
	}
	if (ULocalPlayer* LocalPlayer = PC->GetLocalPlayer())
	{
		if (UEnhancedInputLocalPlayerSubsystem* Subsystem =
			ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(LocalPlayer))
		{
			if (GameplayContext)
			{
				Subsystem->AddMappingContext(GameplayContext, 0);
			}
		}
	}
}

void AShiftPlayerCharacter::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{
    Super::SetupPlayerInputComponent(PlayerInputComponent);

    UEnhancedInputComponent* EIC = Cast<UEnhancedInputComponent>(PlayerInputComponent);
    if (!EIC)
    {
        return;
    }

    if (MoveAction)
    {
        EIC->BindAction(MoveAction, ETriggerEvent::Triggered, this, &AShiftPlayerCharacter::OnMove);
        EIC->BindAction(MoveAction, ETriggerEvent::Completed, this, &AShiftPlayerCharacter::OnMoveCompleted);
    }

    if (LookMouseAction)
    {
        EIC->BindAction(LookMouseAction, ETriggerEvent::Triggered, this, &AShiftPlayerCharacter::OnLookMouse);
    }
    if (LookGamepadAction)
    {
        EIC->BindAction(LookGamepadAction, ETriggerEvent::Triggered, this, &AShiftPlayerCharacter::OnLookGamepad);
    }

    if (InteractAction)
    {
        EIC->BindAction(InteractAction, ETriggerEvent::Started, this, &AShiftPlayerCharacter::OnInteractStarted);
        EIC->BindAction(InteractAction, ETriggerEvent::Completed, this, &AShiftPlayerCharacter::OnInteractCompleted);
    }
    if (ThrowAction)
    {
        EIC->BindAction(ThrowAction, ETriggerEvent::Started, this, &AShiftPlayerCharacter::OnThrowStarted);
        EIC->BindAction(ThrowAction, ETriggerEvent::Completed, this, &AShiftPlayerCharacter::OnThrowCompleted);
    }

    if (DropAction)
    {
        EIC->BindAction(DropAction, ETriggerEvent::Started, this, &AShiftPlayerCharacter::OnDrop);
    }
    if (TaskAction)
    {
        EIC->BindAction(TaskAction, ETriggerEvent::Started, this, &AShiftPlayerCharacter::OnTask);
    }

    if (SprintAction)
    {
        EIC->BindAction(SprintAction, ETriggerEvent::Started, this, &AShiftPlayerCharacter::OnSprintStarted);
        EIC->BindAction(SprintAction, ETriggerEvent::Completed, this, &AShiftPlayerCharacter::OnSprintCompleted);
    }

    if (PauseAction)
    {
        EIC->BindAction(PauseAction, ETriggerEvent::Started, this, &AShiftPlayerCharacter::OnPause);
    }
    if (RulesAction)
    {
        EIC->BindAction(RulesAction, ETriggerEvent::Started, this, &AShiftPlayerCharacter::OnRules);
    }
}

void AShiftPlayerCharacter::OnGrabbedByMonster(AShiftCustomer* Monster, bool bUnseenAmbush)
{
	GrabbingMonster = Monster;
	StruggleProgress = 0.f;
	bGrabCameraActive = true;
	GrabCameraTime = 0.f;
	GrabStartRotation = GetController() ? GetController()->GetControlRotation() : GetActorRotation();
	if (AShiftStoreGameMode* GM = GetWorld()->GetAuthGameMode<AShiftStoreGameMode>())
	{
		GM->RequestDialogue(EShiftDialogueEvent::Grabbed);
		if (bUnseenAmbush)
		{
			GM->ModifySanity(-ShiftData::AmbushHit, TEXT("AMBUSHED BY UNSEEN ENTITY!"));
		}
		else
		{
			// The crosshair already displays the escape controls; keep the face unobstructed.
			GM->BannerText.Empty();
			GM->BannerTimer = 0.f;
		}
	}
}

void AShiftPlayerCharacter::ReleaseFromGrab(bool bEscaped)
{
	const bool bWasGrabbed = IsGrabbed() || bGrabCameraActive;
	if (AShiftCustomer* M = GrabbingMonster.Get())
	{
		M->OnReleasedGrab();
	}
	GrabbingMonster.Reset();
	StruggleProgress = 0.f;
	ResetGrabCamera();
	if (bWasGrabbed && bEscaped)
	{
		if (AShiftStoreGameMode* GM = GetWorld()->GetAuthGameMode<AShiftStoreGameMode>()) { GM->RequestDialogue(EShiftDialogueEvent::Escaped); }
	}
}

void AShiftPlayerCharacter::ResetGrabCamera()
{
	bGrabCameraActive = false;
	GrabCameraTime = 0.f;
	if (AController* C = GetController())
	{
		FRotator Rotation = C->GetControlRotation();
		Rotation.Roll = 0.f;
		C->SetControlRotation(Rotation);
	}
	FirstPersonCamera->SetFieldOfView(85.f);
}

void AShiftPlayerCharacter::UpdateGrabCamera(float DeltaSeconds)
{
	const AShiftStoreGameMode* GM = GetWorld()->GetAuthGameMode<AShiftStoreGameMode>();
	const AShiftCustomer* Monster = GrabbingMonster.Get();
	if (!Monster || !GM || (GM->Phase != EShiftPhase::Working && GM->Phase != EShiftPhase::Cleanup))
	{
		if (bGrabCameraActive) { GrabbingMonster.Reset(); StruggleProgress = 0.f; ResetGrabCamera(); }
		return;
	}
	GrabCameraTime += DeltaSeconds;
	const float Alpha = FMath::SmoothStep(0.f, 0.25f, GrabCameraTime);
	FirstPersonCamera->SetFieldOfView(FMath::Lerp(85.f, 70.f, Alpha));
	if (AController* C = GetController())
	{
		FRotator LookAt = (Monster->GrabFocusLocation() - FirstPersonCamera->GetComponentLocation()).Rotation();
		if (!GM->IsAutomatedSession())
		{
			LookAt.Pitch += FMath::Sin(GrabCameraTime * 38.f) * 1.8f;
			LookAt.Yaw += FMath::Cos(GrabCameraTime * 44.f) * 2.2f;
			LookAt.Roll = FMath::Sin(GrabCameraTime * 27.f) * 4.5f;
		}
		C->SetControlRotation(FMath::Lerp(GrabStartRotation.Quaternion(), LookAt.Quaternion(), Alpha).Rotator());
	}
}

void AShiftPlayerCharacter::PickupItem(AShiftItem* Item)
{
	if (!Item) { return; }
	if (HeldItem.IsValid())
	{
		DropHeldItem();
	}
	HeldItem = Item;
	Item->SetHeld(true);
	Item->AttachToComponent(HoldMount, FAttachmentTransformRules::SnapToTargetNotIncludingScale);
	// The full-size stock carton must sit below the view so the clerk can still follow aisle markers.
	Item->SetActorRelativeLocation(Item->Kind == EShiftItemKind::Carton ? FVector(38.f, 5.f, -45.f) : FVector::ZeroVector);
	Item->SetActorRelativeRotation(FRotator(0.f, -20.f, 0.f));
}

// 修复 E0020: 未定义标识符 "Getmesh"
// 将 Getmesh() 替换为 GetMesh()
void AShiftPlayerCharacter::PlayerAttackMontage()
{
	if (!AttackMontage) return;
	if (UAnimInstance* AnimInst = GetMesh()->GetAnimInstance())
	{
		AnimInst->Montage_Play(AttackMontage, 1.0f);
		bool bIsPlaying = AnimInst->Montage_IsPlaying(AttackMontage);
	}
}

FVector AShiftPlayerCharacter::ReleaseLocation(const AShiftItem& Item) const
{
	const FVector Start = FirstPersonCamera->GetComponentLocation();
	const FVector Direction = FirstPersonCamera->GetForwardVector();
	const FVector End = Start + Direction * 65.f;
	if (Item.Kind != EShiftItemKind::Product) { return End; }

	// Store meshes can have an off-centre pivot. Keep the entire product on the player's side of the surface.
	const float Radius = Item.Mesh->Bounds.SphereRadius + FVector::Dist(Item.GetActorLocation(), Item.Mesh->Bounds.Origin);
	FCollisionQueryParams Params(SCENE_QUERY_STAT(ProductRelease), false, this);
	Params.AddIgnoredActor(&Item);
	FHitResult Hit;
	if (GetWorld()->SweepSingleByChannel(Hit, Start, End, FQuat::Identity, ECC_PhysicsBody,
		FCollisionShape::MakeSphere(FMath::Max(1.f, Radius)), Params))
	{
		return Start + Direction * FMath::Max(0.f, Hit.Distance - 1.f);
	}
	return End;
}

void AShiftPlayerCharacter::DropHeldItem()
{
	if (AShiftItem* Item = HeldItem.Get())
	{
		HeldItem.Reset();
		Item->DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
		Item->SetActorLocation(ReleaseLocation(*Item));
		Item->SetHeld(false);
	}
}

void AShiftPlayerCharacter::ConsumeHeldItem()
{
	if (AShiftItem* Item = HeldItem.Get())
	{
		HeldItem.Reset();
		Item->Destroy();
	}
}

#if WITH_DEV_AUTOMATION_TESTS
void AShiftPlayerCharacter::TestSetInteract(bool bPressed)
{
	bInteractPressed = bPressed;
	bInteractHeld = bPressed;
}
#endif

FName AShiftPlayerCharacter::ExtractSkuTag(const AActor* Actor) const
{
	if (!Actor) { return NAME_None; }
	for (const FName& Tag : Actor->Tags)
	{
		const FString S = Tag.ToString();
		if (S.StartsWith(TEXT("SKU.")))
		{
			return FName(*S.Mid(4));
		}
	}
	if (const UStaticMeshComponent* SMC = Actor->FindComponentByClass<UStaticMeshComponent>())
	{
		if (const UStaticMesh* SM = SMC->GetStaticMesh())
		{
			const FString Name = SM->GetName();
			if (Name.StartsWith(TEXT("SM_Product_")))
			{
				return FName(*Name.Mid(11));
			}
		}
	}
	return NAME_None;
}

void AShiftPlayerCharacter::ApplyMouseLook(float DeltaX, float DeltaY)
{
	const AShiftPlayerController* PC = Cast<AShiftPlayerController>(GetController());
	const float Scale = 0.7f * (PC ? PC->MouseSensitivity() : 1.f);
	AddControllerYawInput(DeltaX * Scale);
	AddControllerPitchInput(-DeltaY * Scale);
}

void AShiftPlayerCharacter::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	APlayerController* PC = Cast<APlayerController>(GetController());
	AShiftStoreGameMode* GM = GetWorld()->GetAuthGameMode<AShiftStoreGameMode>();
	if (!PC || !GM) { return; }

	UpdateGrabCamera(DeltaSeconds);

	auto ResetTransientInput = [this]()
	{
		MoveInput = FVector2D::ZeroVector;
		bSprintHeld = false;
		bInteractHeld = false;
		bInteractPressed = false;
		bThrowHeld = false;
		bThrowPressed = false;
	};

	if (AShiftPlayerController* ShiftPC = Cast<AShiftPlayerController>(PC); ShiftPC && ShiftPC->BlocksGameplayInput())
	{
		ResetTransientInput();
		return;
	}

	// UMG 标题 / 语言弹窗 / 第一晚对话由 UMG 处理，禁止旧的按键逻辑重复响应。
	if (AShiftPlayerController* ShiftPC = Cast<AShiftPlayerController>(PC))
	{
		if (!GM->IsAutomatedSession() && ShiftPC->UsesUMG()
			&& (GM->Phase == EShiftPhase::Title
				|| GM->Phase == EShiftPhase::LanguageSelection
				|| (GM->Phase == EShiftPhase::NightIntro && GM->NightIndex == 0)))
		{
			ResetTransientInput();
			return;
		}
	}

	if (!CanAcceptGameplayInput())
	{
		ResetTransientInput();
	}

	if (GM->Phase == EShiftPhase::LanguageSelection)
	{
		if (PC->WasInputKeyJustPressed(EKeys::Up) || PC->WasInputKeyJustPressed(EKeys::W))
		{
			GM->SelectedLanguage = (GM->SelectedLanguage + ShiftLoc::LanguageCount - 1) % ShiftLoc::LanguageCount;
		}
		if (PC->WasInputKeyJustPressed(EKeys::Down) || PC->WasInputKeyJustPressed(EKeys::S))
		{
			GM->SelectedLanguage = (GM->SelectedLanguage + 1) % ShiftLoc::LanguageCount;
		}

		const FKey NumberKeys[] = { EKeys::One, EKeys::Two, EKeys::Three, EKeys::Four };
		for (int32 Index = 0; Index < ShiftLoc::LanguageCount; ++Index)
		{
			if (PC->WasInputKeyJustPressed(NumberKeys[Index])) { GM->SelectedLanguage = Index; }
		}

		FVector2D Mouse;
		bool bClickedChoice = false;
		if (PC->GetMousePosition(Mouse.X, Mouse.Y))
		{
			const bool bClick = PC->WasInputKeyJustPressed(EKeys::LeftMouseButton);
			const bool bMoved = PreviousMenuMouse.X >= 0.f && FVector2D::DistSquared(Mouse, PreviousMenuMouse) > 1.f;
			int32 Width = 0, Height = 0;
			PC->GetViewportSize(Width, Height);

			if (bMoved || bClick)
			{
				for (int32 Index = 0; Index < ShiftLoc::LanguageCount; ++Index)
				{
					if (AShiftHUD::LanguageButton(Index, Width, Height).IsInside(Mouse))
					{
						GM->SelectedLanguage = Index;
						bClickedChoice = bClick;
					}
				}
			}
			PreviousMenuMouse = Mouse;
		}

		ShiftLoc::SetLanguage(GM->SelectedLanguage, false);

		if (PC->WasInputKeyJustPressed(EKeys::Enter) || PC->WasInputKeyJustPressed(EKeys::SpaceBar) || bClickedChoice)
		{
			GM->ConfirmLanguage();
			PreviousMenuMouse = FVector2D(-1.f, -1.f);
		}
		return;
	}

	if (GM->Phase == EShiftPhase::Title && PC->WasInputKeyJustPressed(EKeys::L))
	{
		GM->OpenLanguageSelection();
		return;
	}
	if (GM->Phase == EShiftPhase::Title && PC->WasInputKeyJustPressed(EKeys::C))
	{
		GM->ContinueSavedGame();
		return;
	}

	// Title / Intro / Dawn / GameOver / Ending screens consume Space or Enter
	if (GM->Phase != EShiftPhase::Working && GM->Phase != EShiftPhase::Cleanup)
	{
		if (PC->WasInputKeyJustPressed(EKeys::SpaceBar) || PC->WasInputKeyJustPressed(EKeys::Enter) || PC->WasInputKeyJustPressed(EKeys::E))
		{
			GM->OnAdvanceScreenKey();
		}
		if (GM->Phase == EShiftPhase::GameOver && PC->WasInputKeyJustPressed(EKeys::R))
		{
			GM->RestartCurrentNight();
		}
		return;
	}

	// Movement & [Shift] Sprint (disabled while grabbed by a monster)
	if (!IsGrabbed())
	{
		const bool bMovingInput = !MoveInput.IsNearlyZero();

		if (bMovingInput)
		{
			const FRotator YawRotation(0.f, PC->GetControlRotation().Yaw, 0.f);
			const FVector MoveForward = FRotationMatrix(YawRotation).GetUnitAxis(EAxis::X);
			const FVector MoveRight = FRotationMatrix(YawRotation).GetUnitAxis(EAxis::Y);

			AddMovementInput(MoveForward, MoveInput.Y);
			AddMovementInput(MoveRight, MoveInput.X);
		}

		bIsSprinting = bSprintHeld && bMovingInput && Stamina > 1.f;

		if (bIsSprinting)
		{
			Stamina = FMath::Max(0.f, Stamina - 24.f * DeltaSeconds);
			SprintRecoverDelay = 0.55f;
		}
		else
		{
			SprintRecoverDelay = FMath::Max(0.f, SprintRecoverDelay - DeltaSeconds);
			if (SprintRecoverDelay <= 0.f)
			{
				Stamina = FMath::Min(100.f, Stamina + 34.f * DeltaSeconds);
			}
		}

		const float BaseSpeed = GM->IsAutomatedSession() ? 260.f : 285.f;
		GetCharacterMovement()->MaxWalkSpeed = bIsSprinting ? 435.f : BaseSpeed;

		if (!bGrabCameraActive)
		{
			FirstPersonCamera->SetFieldOfView(FMath::FInterpTo(
				FirstPersonCamera->FieldOfView,
				bIsSprinting ? 93.f : 85.f,
				DeltaSeconds,
				10.f));
		}
	}
	else
	{
		bIsSprinting = false;
	}

	const bool bInteractDown = bInteractHeld;
	const bool bInteractJust = bInteractPressed;
	bInteractPressed = false;

	const bool bThrowJust = bThrowPressed;
	bThrowPressed = false;

	// Struggle mechanics when grabbed
	if (AShiftCustomer* Monster = GrabbingMonster.Get())
	{
		// Fast escape: smash monster with held product, then E
		if ((bThrowJust || bInteractJust) && HeldItem.IsValid() && HeldItem->Kind == EShiftItemKind::Product && !HeldItem->bLostItem)
		{
			AShiftItem* Used = HeldItem.Get();
			const FShiftProduct* Prod = ShiftData::FindProduct(Used->Sku);
			const float StunSec = Prod ? Prod->StunSeconds : 2.f;

			GM->OnItemBroken(Used, true);
			ConsumeHeldItem();
			Monster->Stun(StunSec);
			ReleaseFromGrab();
			GM->SetStatusBanner(ShiftLoc::Format(
				TEXT("Smashed monster with merchandise! Escaped (Stunned %.1fs)"),
				{ FString::Printf(TEXT("%.1f"), StunSec) }), 2.5f);
			return;
		}

		// Slow escape: hold E or mash E
		if (bInteractDown)
		{
			StruggleProgress += DeltaSeconds * (bInteractJust ? 0.55f : 0.36f);
		}
		else
		{
			StruggleProgress = FMath::Max(0.f, StruggleProgress - DeltaSeconds * 0.15f);
		}

		CrosshairPrompt = ShiftLoc::Format(
			TEXT("GRABBED! Hold/Mash [E] to struggle (%d%%)%s"),
			{
				LexToString(FMath::RoundToInt(StruggleProgress * 100.f)),
				FString((HeldItem.IsValid() && HeldItem->Kind == EShiftItemKind::Product)
					? TEXT(" | [F/RMB] Smash with item!")
					: TEXT(""))
			});

		if (StruggleProgress >= 1.f)
		{
			ReleaseFromGrab();
			GM->SetStatusBanner(TEXT("Broke free! Keep moving!"), 2.f);
		}
		return;
	}

	UpdateFocusAndInteraction(DeltaSeconds, bInteractJust, bInteractDown, bThrowJust);
}

void AShiftPlayerCharacter::UpdateFocusAndInteraction(float DeltaSeconds, bool bInteractJustPressed, bool bInteractDown, bool bThrowJustPressed)
{
	AShiftStoreGameMode* GM = GetWorld()->GetAuthGameMode<AShiftStoreGameMode>();
	CrosshairPrompt.Reset();
	HoldProgress = 0.f;

	// Throwing held item
	if (bThrowJustPressed && HeldItem.IsValid())
	{
		AShiftItem* ToThrow = HeldItem.Get();
		if (ToThrow->CanSimulate())
		{
			HeldItem.Reset();
			ToThrow->SetActorLocation(ReleaseLocation(*ToThrow));
			ToThrow->Throw(FirstPersonCamera->GetForwardVector() * 980.f + FVector(0, 0, 140.f), this);
			return;
		}
		else
		{
			DropHeldItem();
			return;
		}
	}

	const FVector Start = FirstPersonCamera->GetComponentLocation();
	const FVector End = Start + FirstPersonCamera->GetForwardVector() * 265.f;
	FHitResult Hit;
	FCollisionQueryParams Params(TEXT("PlayerInteract"), false, this);
	if (HeldItem.IsValid()) { Params.AddIgnoredActor(HeldItem.Get()); }

	const bool bHit = GetWorld()->SweepSingleByChannel(Hit, Start, End, FQuat::Identity,
		ECC_Visibility, FCollisionShape::MakeSphere(14.f), Params);

	AActor* HitActor = bHit ? Hit.GetActor() : nullptr;

	// 1. Task target (chore / spill / warehouse stock source)
	if (AShiftTaskTarget* Task = Cast<AShiftTaskTarget>(HitActor))
	{
		FocusedTask = Task;
		if (Task->Type == EShiftTaskType::BreakerBox)
		{
			if (!GM->Director || !GM->Director->IsShifted())
			{
				CrosshairPrompt = ShiftLoc::Text(TEXT("Emergency Breaker (Standby — Use during Store Shift)"));
			}
			else if (GM->Director->IsBreakerOverridden())
			{
				CrosshairPrompt = ShiftLoc::Format(TEXT("Emergency Breaker active (%ds left)"), {LexToString(FMath::CeilToInt(GM->Director->BreakerOverrideRemaining()))});
			}
			else if (GM->Director->BreakerCooldownRemaining() > 0.f)
			{
				CrosshairPrompt = ShiftLoc::Format(TEXT("Emergency Breaker recharging (%ds)"), {LexToString(FMath::CeilToInt(GM->Director->BreakerCooldownRemaining()))});
			}
			else
			{
				CrosshairPrompt = ShiftLoc::Text(TEXT("[E] Flip Emergency Breaker (Restore lights 10s - Attracts Entity!)"));
				if (bInteractJustPressed)
				{
					GM->ActivateBreakerBox();
				}
			}
			return;
		}
		if (Task->Type == EShiftTaskType::CartonSource)
		{
			if (HeldItem.IsValid())
			{
				CrosshairPrompt = ShiftLoc::Text(TEXT("Hands full. Put it back on a shelf, or press [G] to drop it."));
				return;
			}
			CrosshairPrompt = TEXT("[E] Take Stock Carton");
			if (bInteractJustPressed)
			{
				AShiftItem* Carton = GetWorld()->SpawnActor<AShiftItem>(GetActorLocation(), FRotator::ZeroRotator);
				Carton->InitKind(EShiftItemKind::Carton);
				PickupItem(Carton);
			}
			return;
		}

		EShiftItemKind NeededKind;
		if (Task->NeedsItem(NeededKind))
		{
			if (!HeldItem.IsValid() || HeldItem->Kind != NeededKind)
			{
				const TCHAR* NeededName = (NeededKind == EShiftItemKind::Carton) ? TEXT("Stock Carton (from Warehouse)") : TEXT("Mop (from Warehouse)");
				CrosshairPrompt = ShiftLoc::Format(TEXT("%s — Requires %s"), {FString(Task->Label), FString(NeededName)});
				Task->Progress = 0.f;
				return;
			}
		}

		CrosshairPrompt = ShiftLoc::Format(TEXT("[Hold E] %s (%d%%)"), {FString(Task->Label), LexToString(FMath::RoundToInt(Task->Progress * 100.f))});
		if (bInteractDown)
		{
			Task->Progress += DeltaSeconds / FMath::Max(0.2f, Task->HoldDuration());
			HoldProgress = FMath::Clamp(Task->Progress, 0.f, 1.f);
			if (Task->Progress >= 1.f)
			{
				if (Task->Type == EShiftTaskType::Restock && HeldItem.IsValid() && HeldItem->Kind == EShiftItemKind::Carton)
				{
					ConsumeHeldItem();
				}
				GM->OnTaskCompleted(Task);
			}
		}
		else
		{
			Task->Progress = FMath::Max(0.f, Task->Progress - DeltaSeconds * 0.5f);
		}
		return;
	}

	// 2. Customer / Monster interaction
	if (AShiftCustomer* Cust = Cast<AShiftCustomer>(HitActor))
	{
		if (Cust->State == ECustomerState::WaitingForHelp)
		{
			const FString WantedLabel = ShiftData::ProductLabel(Cust->Spec.WantedSku);
			if (Cust->Spec.bMonster && HeldItem.IsValid() && HeldItem->Kind == EShiftItemKind::Product && HeldItem->Sku == Cust->Spec.MonsterSku)
			{
				const FString TrueLabel = ShiftData::ProductLabel(Cust->Spec.MonsterSku);
				CrosshairPrompt = ShiftLoc::Format(TEXT("[E] Hand %s to Customer"), {FString(TrueLabel)});
				if (bInteractJustPressed)
				{
					ConsumeHeldItem();
					GM->OnMonsterWardedOff(Cust);
				}
			}
			else if (HeldItem.IsValid() && HeldItem->Kind == EShiftItemKind::Product && HeldItem->Sku == Cust->Spec.WantedSku)
			{
				CrosshairPrompt = ShiftLoc::Format(TEXT("[E] Hand %s to Customer"), {FString(WantedLabel)});
				if (bInteractJustPressed)
				{
					if (Cust->Spec.bMonster)
					{
						DropHeldItem();
						Cust->RevealMonster(this);
					}
					else
					{
						ConsumeHeldItem();
						GM->OnCustomerHelped(Cust);
					}
				}
			}
			else
			{
				// Never spoil the monster's true item on the crosshair; the player must observe visual tells and check the Shift Rules!
				CrosshairPrompt = ShiftLoc::Format(TEXT("Customer: \"%s\" (Bring %s)"), {FString(Cust->Spec.Line.IsEmpty() ? TEXT("Can you find this for me?") : *Cust->Spec.Line), FString(WantedLabel)});
			}
			return;
		}
		if (Cust->State == ECustomerState::WaitingAtCheckout)
		{
			CrosshairPrompt = TEXT("[E] Ring Up Customer at Checkout");
			if (bInteractJustPressed)
			{
				GM->OnCheckoutCompleted(Cust);
			}
			return;
		}
		if (Cust->IsMonsterActive())
		{
			CrosshairPrompt = ShiftLoc::Format(TEXT("ENTITY DEMANDS: %s (Deliver to Checkout Register!)"), {FString(ShiftData::ProductLabel(Cust->Spec.MonsterSku))});
			return;
		}
	}

	// 3. Checkout Register / Scanner / Counter
	if (HitActor)
	{
		const FString Label = HitActor->GetName();
		const bool bIsCheckout = HitActor->ActorHasTag(TEXT("Interactive.Scanner"))
			|| FVector::Dist2D(Hit.ImpactPoint, ShiftData::RegisterLocation) < 135.f;
		if (bIsCheckout)
		{
			if (GM->ActiveCustomer.IsValid())
			{
				AShiftCustomer* C = GM->ActiveCustomer.Get();
				if (C->IsMonsterActive())
				{
					const FString Demanded = ShiftData::ProductLabel(C->Spec.MonsterSku);
					if (HeldItem.IsValid() && HeldItem->Kind == EShiftItemKind::Product && HeldItem->Sku == C->Spec.MonsterSku)
					{
						CrosshairPrompt = ShiftLoc::Format(TEXT("[E] Deliver %s to appease the entity!"), {FString(Demanded)});
						if (bInteractJustPressed)
						{
							ConsumeHeldItem();
							GM->OnMonsterDemandDelivered(C);
						}
						return;
					}
					CrosshairPrompt = ShiftLoc::Format(TEXT("Checkout: Bring [%s] here to banish the entity"), {FString(Demanded)});
					return;
				}
				if (C->State == ECustomerState::WaitingAtCheckout)
				{
					CrosshairPrompt = TEXT("[E] Ring Up Customer");
					if (bInteractJustPressed)
					{
						GM->OnCheckoutCompleted(C);
					}
					return;
				}
			}
		}

		// 4. Oden station — take a hot broth cup to throw at the monster
		if (HitActor->ActorHasTag(TEXT("Interactive.Oden")))
		{
			if (HeldItem.IsValid())
			{
				if (HeldItem->bHotCup)
				{
					CrosshairPrompt = ShiftLoc::Format(TEXT("[E] Put back %s"), {FString(HeldItem->DisplayName())});
					if (bInteractJustPressed) { ConsumeHeldItem(); }
				}
				else
				{
					CrosshairPrompt = ShiftLoc::Text(TEXT("Hands full. Put it back on a shelf, or press [G] to drop it."));
				}
				return;
			}
			CrosshairPrompt = TEXT("[E] Take Hot Oden Cup (Strong Stun Throwable)");
			if (bInteractJustPressed)
			{
				AShiftItem* Oden = GetWorld()->SpawnActor<AShiftItem>(GetActorLocation(), FRotator::ZeroRotator);
				Oden->InitProduct(TEXT("Noodles"));
				Oden->bHotCup = true;
				PickupItem(Oden);
			}
			return;
		}

		// Put merchandise back: aim a held (non-demanded) product at any shelf, cooler or display prop.
		if (HeldItem.IsValid() && HeldItem->Kind == EShiftItemKind::Product && !HeldItem->bLostItem && !HeldItem->bHotCup)
		{
			const FString HitName = HitActor->GetName();
			const bool bShelfLike = HitActor->ActorHasTag(TEXT("Fixture.Shelf")) || HitActor->ActorHasTag(TEXT("Interactive.FridgeDoor"))
				|| HitName.Contains(TEXT("Fridge")) || HitName.Contains(TEXT("WallShelf")) || HitName.Contains(TEXT("Drinks"))
				|| HitName.Contains(TEXT("Gondola")) || HitName.Contains(TEXT("Shelf"))
				|| !ExtractSkuTag(HitActor).IsNone();
			if (bShelfLike)
			{
				CrosshairPrompt = ShiftLoc::Format(TEXT("[E] Put back %s"), {FString(HeldItem->DisplayName())});
				if (bInteractJustPressed) { ConsumeHeldItem(); }
				return;
			}
		}

		// 5. Already-spawned AShiftItem
		if (AShiftItem* ShiftItem = Cast<AShiftItem>(HitActor))
		{
			if (HeldItem.IsValid())
			{
				CrosshairPrompt = ShiftLoc::Text(TEXT("Hands full. Put it back on a shelf, or press [G] to drop it."));
				return;
			}
			CrosshairPrompt = ShiftLoc::Format(TEXT("[E] Pick up %s"), {FString(ShiftItem->DisplayName())});
			if (bInteractJustPressed)
			{
				PickupItem(ShiftItem);
			}
			return;
		}

		// 6. Mop / Broom props in the level
		if (HitActor->ActorHasTag(TEXT("Tool.Mop")) || HitActor->ActorHasTag(TEXT("Tool.Broom")))
		{
			if (HeldItem.IsValid())
			{
				CrosshairPrompt = ShiftLoc::Text(TEXT("Hands full. Put it back on a shelf, or press [G] to drop it."));
				return;
			}
			CrosshairPrompt = TEXT("[E] Equip Mop");
			if (bInteractJustPressed)
			{
				HitActor->SetActorHiddenInGame(true);
				HitActor->SetActorEnableCollision(false);
				AShiftItem* Mop = GetWorld()->SpawnActor<AShiftItem>(GetActorLocation(), FRotator::ZeroRotator);
				Mop->InitKind(EShiftItemKind::Mop);
				PickupItem(Mop);
			}
			return;
		}

		// 7. Hero product props or shelf display stock -> pick up a carryable product
		const FName Sku = ExtractSkuTag(HitActor);
		const bool bTakeTarget = !Sku.IsNone() || HitActor->ActorHasTag(TEXT("Fixture.Shelf")) || HitActor->ActorHasTag(TEXT("Interactive.FridgeDoor"))
			|| HitActor->GetName().Contains(TEXT("Fridge")) || HitActor->GetName().Contains(TEXT("WallShelf")) || HitActor->GetName().Contains(TEXT("Drinks"));
		if (bTakeTarget && HeldItem.IsValid())
		{
			CrosshairPrompt = ShiftLoc::Text(TEXT("Hands full. Put it back on a shelf, or press [G] to drop it."));
			return;
		}
		if (!Sku.IsNone())
		{
			CrosshairPrompt = ShiftLoc::Format(TEXT("[E] Pick up %s"), {FString(ShiftData::ProductLabel(Sku))});
			if (bInteractJustPressed)
			{
				AShiftItem* NewItem = GetWorld()->SpawnActor<AShiftItem>(GetActorLocation(), FRotator::ZeroRotator);
				NewItem->InitProduct(Sku);
				PickupItem(NewItem);
			}
			return;
		}

		// Also allow grabbing products off Gondolas / WallShelves / Refrigerators by nearest shelf SKU
		if (HitActor->ActorHasTag(TEXT("Fixture.Shelf")) || HitActor->ActorHasTag(TEXT("Interactive.FridgeDoor"))
			|| HitActor->GetName().Contains(TEXT("Fridge")) || HitActor->GetName().Contains(TEXT("WallShelf"))
			|| HitActor->GetName().Contains(TEXT("Drinks")))
		{
			// Find the closest instanced product to Hit.ImpactPoint
			FName BestSku = NAME_None;
			float BestDistSq = 85.f * 85.f;
			for (TActorIterator<AActor> It(GetWorld()); It; ++It)
			{
				TArray<UInstancedStaticMeshComponent*> ISMs;
				It->GetComponents(ISMs);
				for (UInstancedStaticMeshComponent* ISM : ISMs)
				{
					const UStaticMesh* SM = ISM->GetStaticMesh();
					if (!SM || !SM->GetName().StartsWith(TEXT("SM_Product_"))) { continue; }
					const FName InstSku(*SM->GetName().Mid(11));
					for (int32 i = 0; i < ISM->GetInstanceCount(); ++i)
					{
						FTransform T;
						ISM->GetInstanceTransform(i, T, true);
						const float D = FVector::DistSquared(T.GetLocation(), Hit.ImpactPoint);
						if (D < BestDistSq)
						{
							BestDistSq = D;
							BestSku = InstSku;
						}
					}
				}
			}
			if (!BestSku.IsNone())
			{
				if (GM->Director && GM->Director->IsEffectiveShifted())
				{
					BestSku = ShiftData::ShiftedSku(BestSku);
				}
				CrosshairPrompt = ShiftLoc::Format(TEXT("[E] Take %s from shelf"), {FString(ShiftData::ProductLabel(BestSku))});
				if (bInteractJustPressed)
				{
					AShiftItem* NewItem = GetWorld()->SpawnActor<AShiftItem>(GetActorLocation(), FRotator::ZeroRotator);
					NewItem->InitProduct(BestSku);
					PickupItem(NewItem);
				}
				return;
			}
		}
	}
}
bool AShiftPlayerCharacter::CanAcceptGameplayInput() const
{
    AShiftPlayerController* PC =
        Cast<AShiftPlayerController>(GetController());

    const AShiftStoreGameMode* GM = GetWorld()
        ? GetWorld()->GetAuthGameMode<AShiftStoreGameMode>()
        : nullptr;

    return PC
        && !PC->BlocksGameplayInput()
        && GM
        && (GM->Phase == EShiftPhase::Working
            || GM->Phase == EShiftPhase::Cleanup);
}
void AShiftPlayerCharacter::OnMove(const FInputActionValue& Value)
{
    if (!CanAcceptGameplayInput())
    {
        MoveInput = FVector2D::ZeroVector;
        return;
    }

    MoveInput = Value.Get<FVector2D>();
}

void AShiftPlayerCharacter::OnMoveCompleted(const FInputActionValue&)
{
    MoveInput = FVector2D::ZeroVector;
}
void AShiftPlayerCharacter::OnLookMouse(const FInputActionValue& Value)
{
    if (!CanAcceptGameplayInput() || IsGrabbed())
    {
        return;
    }

    const FVector2D Delta = Value.Get<FVector2D>();
    ApplyMouseLook(Delta.X, Delta.Y);
}

void AShiftPlayerCharacter::OnLookGamepad(const FInputActionValue& Value)
{
    if (!CanAcceptGameplayInput() || IsGrabbed())
    {
        return;
    }

    const FVector2D Delta = Value.Get<FVector2D>() * GamepadLookScale;
    ApplyMouseLook(Delta.X, Delta.Y);
}
void AShiftPlayerCharacter::OnInteractStarted(const FInputActionValue&)
{
    if (!CanAcceptGameplayInput())
    {
        return;
    }

    bInteractHeld = true;
    bInteractPressed = true;
}

void AShiftPlayerCharacter::OnInteractCompleted(const FInputActionValue&)
{
    bInteractHeld = false;
}

void AShiftPlayerCharacter::OnThrowStarted(const FInputActionValue&)
{
    if (!CanAcceptGameplayInput())
    {
        return;
    }

    bThrowHeld = true;
    bThrowPressed = true;
}

void AShiftPlayerCharacter::OnThrowCompleted(const FInputActionValue&)
{
    bThrowHeld = false;
}
void AShiftPlayerCharacter::OnDrop(const FInputActionValue&)
{
    if (CanAcceptGameplayInput())
    {
        DropHeldItem();
    }
}

void AShiftPlayerCharacter::OnTask(const FInputActionValue&)
{
    if (!CanAcceptGameplayInput())
    {
        return;
    }

    if (AShiftStoreGameMode* GM = GetWorld()->GetAuthGameMode<AShiftStoreGameMode>())
    {
        GM->CycleGuidedTask();
    }
}
void AShiftPlayerCharacter::OnSprintStarted(const FInputActionValue&)
{
    bSprintHeld = CanAcceptGameplayInput();
}

void AShiftPlayerCharacter::OnSprintCompleted(const FInputActionValue&)
{
    bSprintHeld = false;
}
void AShiftPlayerCharacter::OnPause(const FInputActionValue&)
{
    if (AShiftPlayerController* PC = Cast<AShiftPlayerController>(GetController()))
    {
        PC->TogglePauseMenu();
    }
}

void AShiftPlayerCharacter::OnRules(const FInputActionValue&)
{
    const AShiftStoreGameMode* GM = GetWorld()
        ? GetWorld()->GetAuthGameMode<AShiftStoreGameMode>()
        : nullptr;

    if (!GM || (GM->Phase != EShiftPhase::Working && GM->Phase != EShiftPhase::Cleanup))
    {
        return;
    }

    if (APlayerController* PC = Cast<APlayerController>(GetController()))
    {
        if (AShiftHUD* HUD = Cast<AShiftHUD>(PC->GetHUD()))
        {
            HUD->ToggleRules();
        }
    }
}