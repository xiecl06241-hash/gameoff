#include "ShiftFeedbackTest.h"
#include "ShiftStoreGameMode.h"
#include "ShiftPlayerCharacter.h"
#include "ShiftGuideActor.h"
#include "ShiftDirector.h"
#include "ShiftItem.h"
#include "ShiftTaskTarget.h"
#include "ShiftLocalization.h"
#include "ShiftHUD.h"
#include "Camera/CameraComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "GameFramework/PlayerController.h"
#include "InputKeyEventArgs.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonSerializer.h"
#include "UnrealClient.h"
#include "ShiftStoreGameMode.h"


AShiftFeedbackTest::AShiftFeedbackTest()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bTickEvenWhenPaused = true;
}

void AShiftFeedbackTest::Check(const FString& Name, bool bPassed)
{
	Checks.Add(Name, bPassed);
	UE_LOG(LogTemp, Display, TEXT("FEEDBACK_CHECK %s = %d"), *Name, bPassed);
}

void AShiftFeedbackTest::Screenshot(const FString& Name)
{
	const FString Dir = FPaths::ProjectSavedDir() / TEXT("Feedback") / ShiftLoc::LanguageCode(ShiftLoc::CurrentLanguage());
	IFileManager::Get().MakeDirectory(*Dir, true);
	FScreenshotRequest::RequestScreenshot(Dir / (Name + TEXT(".png")), true, false);
}

void AShiftFeedbackTest::SetupBlockedCustomer()
{
	AShiftStoreGameMode* GM = GetWorld()->GetAuthGameMode<AShiftStoreGameMode>();
	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	AShiftPlayerCharacter* Clerk = Cast<AShiftPlayerCharacter>(PC->GetPawn());
	if (Customer.IsValid()) { Customer->Destroy(); }
	Clerk->SetActorLocation(FVector(1455.f, 50.f, 100.f));
	FActorSpawnParameters Spawn;
	Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	const ECustomerState States[] = {ECustomerState::Entering, ECustomerState::Browsing, ECustomerState::WalkingToCheckout, ECustomerState::Leaving};
	const FVector Starts[] = {ShiftData::OutsideDoor, ShiftData::InsideDoor, ShiftData::BrowsePoints()[1], ShiftData::CheckoutCustomerSpot};
	const FVector Goals[] = {ShiftData::InsideDoor, ShiftData::BrowsePoints()[2], ShiftData::CheckoutCustomerSpot, ShiftData::OutsideDoor};
	Customer = GetWorld()->SpawnActor<AShiftCustomer>(Starts[BlockCase], FRotator::ZeroRotator, Spawn);
	if (!Customer.IsValid())
	{
		Check(TEXT("block_fixture_spawned"), false);
		Finish();
		return;
	}
	// Exercise a disguised customer as well as ordinary shoppers.
	Customer->Init(BlockCase == 1 ? ShiftData::Nights()[1].Customers[2] : ShiftData::Nights()[0].Customers[0]);
	Customer->State = States[BlockCase];
	Customer->TargetPos = Goals[BlockCase];
	SavedState = Customer->State;
	SavedCustomerGoal = Customer->TargetPos;
	SavedLocation = Customer->GetActorLocation();
	GM->ActiveCustomer = Customer;
	// Give the customer time to start walking before placing the clerk in its path.
	Step = 29;
	NextStepTime = FPlatformTime::Seconds() + 0.25;
}

void AShiftFeedbackTest::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (FParse::Param(FCommandLine::Get(), TEXT("ShiftPlaythroughTest")))
	{
		TickPlaythrough(DeltaSeconds);
		return;
	}
	const double Now = FPlatformTime::Seconds();
	if (StartedAt == 0.) { StartedAt = Now; NextStepTime = Now + 1.; }
	if (Now - StartedAt > 75.) { Check(TEXT("probe_timeout"), false); Finish(); return; }
	if (Now < NextStepTime) { return; }
	NextStepTime = Now + 0.35;
	AShiftStoreGameMode* GM = GetWorld()->GetAuthGameMode<AShiftStoreGameMode>();
	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	AShiftPlayerCharacter* Clerk = PC ? Cast<AShiftPlayerCharacter>(PC->GetPawn()) : nullptr;
	AShiftHUD* HUD = PC ? Cast<AShiftHUD>(PC->GetHUD()) : nullptr;
	if (!GM || !Clerk || !GM->GuideRenderer || !HUD) { Check(TEXT("probe_world_ready"), false); Finish(); return; }
	AShiftGuideActor* Guide = GM->GuideRenderer;
	const auto Key = [PC](FKey InKey, bool bDown) {
		PC->InputKey(FInputKeyEventArgs::CreateSimulated(InKey, bDown ? IE_Pressed : IE_Released, bDown ? 1.f : 0.f));
	};
	const auto ClearTasks = [GM]() {
		for (const TWeakObjectPtr<AShiftTaskTarget>& Task : GM->ActiveTasks) { if (Task.IsValid()) { Task->Destroy(); } }
		GM->ActiveTasks.Empty();
	};
	switch (Step++)
	{
	case 0:
		GM->Phase = EShiftPhase::Title;
		GM->OnAdvanceScreenKey();
		GM->OnAdvanceScreenKey();
		Check(TEXT("opening_subtitle_triggered"), GM->SubtitleText == TEXT("Let's get the store ready."));
		Check(TEXT("opening_subtitle_not_repeated"), !GM->RequestDialogue(EShiftDialogueEvent::WorkStart));
		NextStepTime = Now + 0.7;
		break;
	case 1:
	{
		FShiftTaskGuidance G;
		GM->GetTaskGuidance(Clerk, G);
		Check(TEXT("selected_task_shared_with_guide"), G.Task == GM->ActiveTasks[0] && Guide->Current.Task == G.Task);
		Check(TEXT("reachable_route_has_floor_arrows"), Guide->Status == EShiftRouteStatus::Reachable && Guide->Arrows->GetInstanceCount() > 0);
		Check(TEXT("floor_route_limited_to_five_metres"), Guide->FloorRouteLength > 0.f && Guide->FloorRouteLength <= 500.f);
		Check(TEXT("one_objective_row_per_task"), HUD->ObjectiveTaskRows == GM->ActiveTasks.Num());
		Check(TEXT("objective_panel_fits_viewport"), HUD->bObjectiveFitsViewport);
		Check(TEXT("subtitle_is_at_most_two_lines"), HUD->SubtitleLines > 0 && HUD->SubtitleLines <= 2);
		Screenshot(TEXT("Work"));
		PC->SetControlRotation(FRotator(0.f, -90.f, 0.f));
		break;
	}
	case 2:
		Screenshot(TEXT("Behind"));
		GM->StartNight(1);
		GM->Phase = EShiftPhase::Working;
		NextStepTime = Now + 0.7;
		break;
	case 3:
		Check(TEXT("restock_first_step_targets_carton_source"), Guide->Current.Action == EShiftGuideAction::CollectCarton && Guide->Current.Target == GM->CartonSource);
		if (Guide->Route.IsEmpty()) { Check(TEXT("warehouse_route_exists"), false); Finish(); return; }
		Clerk->SetActorLocation(Guide->Route.Last());
		PC->SetControlRotation((GM->CartonSource->GetActorLocation() - Clerk->FirstPersonCamera->GetComponentLocation()).Rotation());
		NextStepTime = Now + 0.7;
		break;
	case 4:
		Check(TEXT("arrival_replaces_arrows_with_target_highlight"), Guide->Status == EShiftRouteStatus::Arrived && Guide->Arrows->GetInstanceCount() == 0 && Guide->Highlight->GetInstanceCount() > 0);
		Screenshot(TEXT("Target"));
		Key(EKeys::E, true);
		SavedTimer = GetWorld()->GetTimeSeconds();
		break;
	case 5:
		if (!Clerk->HeldItem.IsValid() && GetWorld()->GetTimeSeconds() - SavedTimer < 1.f)
		{
			--Step;
			NextStepTime = Now;
			break;
		}
		Key(EKeys::E, false);
		Check(TEXT("real_pickup_takes_carton"), Clerk->HeldItem.IsValid() && Clerk->HeldItem->Kind == EShiftItemKind::Carton);
		NextStepTime = Now + 0.7;
		break;
	case 6:
		Check(TEXT("pickup_immediately_changes_destination"), Guide->Current.Action == EShiftGuideAction::DeliverCarton && Guide->Current.Target == Guide->Current.Task);
		Screenshot(TEXT("Deliver"));
		Item = Clerk->HeldItem;
		Clerk->DropHeldItem();
		NextStepTime = Now + 0.7;
		break;
	case 7:
		Check(TEXT("dropped_carton_restores_collection_step"), Guide->Current.Action == EShiftGuideAction::CollectCarton && Guide->Current.Target == GM->CartonSource);
		if (Item.IsValid()) { Item->Destroy(); }
		GM->CycleGuidedTask();
		NextStepTime = Now + 0.7;
		break;
	case 8:
		Check(TEXT("tab_selection_updates_task_and_route"), Guide->Current.Task == GM->ActiveTasks[1]);
		ClearTasks();
		{
			AShiftTaskTarget* Spill = GetWorld()->SpawnActor<AShiftTaskTarget>(FVector(800.f, 320.f, 40.f), FRotator::ZeroRotator);
			Spill->Setup(EShiftTaskType::Spill, ShiftLoc::Format(TEXT("Mop floor residue #%d"), {TEXT("1")}), 240.f);
			GM->ActiveTasks.Add(Spill);
		}
		NextStepTime = Now + 0.7;
		break;
	case 9:
		Check(TEXT("spill_guides_to_mop_first"), Guide->Current.Action == EShiftGuideAction::CollectMop);
		Item = GetWorld()->SpawnActor<AShiftItem>(Clerk->GetActorLocation(), FRotator::ZeroRotator);
		Item->InitKind(EShiftItemKind::Mop);
		Clerk->PickupItem(Item.Get());
		NextStepTime = Now + 0.7;
		break;
	case 10:
		Check(TEXT("held_mop_switches_to_spill"), Guide->Current.Action == EShiftGuideAction::MopFloor && Guide->Current.Target == Guide->Current.Task);
		Clerk->DropHeldItem();
		NextStepTime = Now + 0.7;
		break;
	case 11:
		Check(TEXT("dropped_mop_becomes_collection_target"), Guide->Current.Action == EShiftGuideAction::CollectMop && Guide->Current.Target == Item);
		if (Item.IsValid()) { Item->Destroy(); }
		GM->ActiveTasks[0]->SetActorLocation(FVector(0.f, 800.f, 160.f));
		Clerk->SetActorLocation(FVector(800.f, 300.f, 100.f));
		NextStepTime = Now + 0.7;
		break;
	case 12:
	{
		const FShiftRouteResult Invalid = ShiftGuidance::FindRoute(GetWorld(), Clerk, GM->ActiveTasks[0].Get(), GM->ActiveTasks[0]->GetActorLocation());
		Check(TEXT("unreachable_not_confused_with_arrival"), Invalid.Status == EShiftRouteStatus::Unreachable && Invalid.Waypoints.IsEmpty());
		// Use a work task so that the invalid task, rather than the mop source, is the destination.
		GM->ActiveTasks[0]->Setup(EShiftTaskType::Count, ShiftData::TaskSpots()[0].Label, 240.f);
		NextStepTime = Now + 0.7;
		break;
	}
	case 13:
		Check(TEXT("unreachable_has_no_misleading_arrows"), Guide->Status == EShiftRouteStatus::Unreachable && Guide->Route.IsEmpty() && Guide->Arrows->GetInstanceCount() == 0 && Guide->Highlight->GetInstanceCount() == 0);
		Screenshot(TEXT("BlockedRoute"));
		GM->StartNight(1);
		GM->Phase = EShiftPhase::Working;
		GM->Director->SetShifted(true);
		SavedPlanCount = Guide->ReplanCount;
		NextStepTime = Now + 1.6;
		break;
	case 14:
	{
		Check(TEXT("shift_layout_replans_without_spam"), Guide->ReplanCount > SavedPlanCount && Guide->ReplanCount - SavedPlanCount <= 4);
		Check(TEXT("shift_layout_route_exists"), Guide->Status == EShiftRouteStatus::Reachable && !Guide->Route.IsEmpty());
		FVector Previous = Clerk->GetActorLocation();
		bool bClear = true;
		for (const FVector& Point : Guide->Route) { bClear &= ShiftGuidance::CanWalkSegment(GetWorld(), Clerk, Guide->Current.Target.Get(), Previous, Point); Previous = Point; }
		Check(TEXT("shift_layout_route_does_not_cross_shelves"), bClear);
		Screenshot(TEXT("ShiftRoute"));
		GM->StartNight(0);
		GM->Phase = EShiftPhase::Working;
		ClearTasks();
		SetupBlockedCustomer();
		break;
	}
	case 29:
	{
		const FString Prefix = FString::Printf(TEXT("block_state_%d_"), BlockCase);
		if (!Customer.IsValid()) { Check(Prefix + TEXT("fixture_survived"), false); Finish(); return; }
		const FVector Position = Customer->GetActorLocation();
		const FShiftRouteResult Route = ShiftGuidance::FindRoute(GetWorld(), Customer.Get(), nullptr, SavedCustomerGoal, true);
		const bool bWalking = Customer->State == SavedState && FVector::Dist2D(Position, SavedLocation) > 6.f
			&& !Customer->IsBlockedByPlayer() && !Route.Waypoints.IsEmpty();
		Check(Prefix + TEXT("walks_unobstructed"), bWalking);
		if (!bWalking) { Finish(); return; }
		const FVector Direction = Customer->GetVelocity().GetSafeNormal2D();
		const FVector Blocker = Position + Direction * 104.f;
		const bool bClear = !Direction.IsNearlyZero() && ShiftGuidance::CanWalkSegment(GetWorld(), Clerk, nullptr, Position, Blocker);
		Check(Prefix + TEXT("player_placed_on_clear_segment"), bClear);
		if (!bClear) { Finish(); return; }
		Clerk->SetActorLocation(FVector(Blocker.X, Blocker.Y, 100.f));
		PC->SetControlRotation((Position - Blocker).Rotation());
		NextStepTime = Now + 0.18;
		break;
	}
	case 30:
	{
		const bool bStopped = Customer.IsValid() && Customer->IsBlockedByPlayer() && Customer->GetVelocity().Size2D() < 1.f;
		Check(FString::Printf(TEXT("block_state_%d_stops_promptly"), BlockCase), bStopped);
		if (!bStopped) { Finish(); return; }
		SavedLocation = Customer->GetActorLocation();
		SavedTimer = Customer->StateTimer;
		Step = 15;
		NextStepTime = Now + 0.9;
		break;
	}
	case 15:
	{
		const FString Prefix = FString::Printf(TEXT("block_state_%d_"), BlockCase);
		Check(Prefix + TEXT("stops_and_keeps_goal"), Customer->IsBlockedByPlayer() && Customer->State == SavedState && Customer->TargetPos.Equals(SavedCustomerGoal));
		Check(Prefix + TEXT("stays_still"), Customer->GetVelocity().Size2D() < 1.f && FVector::Dist2D(Customer->GetActorLocation(), SavedLocation) < 3.f);
		Check(Prefix + TEXT("pauses_state_timeout"), FMath::IsNearlyEqual(Customer->StateTimer, SavedTimer, 0.05f));
		Check(Prefix + TEXT("courtesy_once"), Customer->CourtesyLineCount() == 1 && Customer->Speech->Text.ToString() == TEXT("Excuse me, could I get through?"));
		if (BlockCase == 1) { Screenshot(TEXT("Courtesy")); }
		SavedCourtesyCount = Customer->CourtesyLineCount();
		NextStepTime = Now + 0.8;
		break;
	}
	case 16:
		Check(FString::Printf(TEXT("block_state_%d_no_courtesy_spam"), BlockCase), Customer->CourtesyLineCount() == SavedCourtesyCount);
		Clerk->SetActorLocation(FVector(1455.f, 50.f, 100.f));
		NextStepTime = Now + 0.12;
		break;
	case 17:
		Check(FString::Printf(TEXT("block_state_%d_clear_hysteresis"), BlockCase), Customer->IsBlockedByPlayer());
		NextStepTime = Now + 0.45;
		break;
	case 18:
		Check(FString::Printf(TEXT("block_state_%d_resumes_original_route"), BlockCase), !Customer->IsBlockedByPlayer() && FVector::Dist2D(Customer->GetActorLocation(), SavedLocation) > 8.f);
		if (++BlockCase < 4) { SetupBlockedCustomer(); }
		else
		{
			Customer->Destroy();
			GM->StartNight(0);
			GM->Phase = EShiftPhase::Working;
			Clerk->SetActorLocation(FVector(800.f, 130.f, 100.f));
			PC->SetControlRotation(FRotator(0.f, -90.f, 0.f));
			Customer = GetWorld()->SpawnActor<AShiftCustomer>(FVector(800.f, 210.f, 100.f), FRotator(0.f, -90.f, 0.f));
			if (!Customer.IsValid()) { Check(TEXT("grab_fixture_spawned"), false); Finish(); return; }
			FShiftCustomerSpec Spec = ShiftData::Nights()[1].Customers[2];
			Spec.MonsterSku = ShiftData::Products()[0].Sku;
			Customer->Init(Spec);
			Customer->State = ECustomerState::WaitingForHelp;
			Customer->StateTimer = 4.3f;
			GM->ActiveCustomer = Customer;
			SavedLocation = Clerk->GetActorLocation();
			NextStepTime = Now + 0.5;
		}
		break;
	case 19:
	{
		const FVector Focus = Customer->GrabFocusLocation();
		Check(TEXT("grab_focus_uses_head_bone"), Customer->GetMesh()->GetBoneIndex(TEXT("head")) != INDEX_NONE && Focus.Z > Customer->GetActorLocation().Z + 55.f);
		Check(TEXT("grab_fov_reaches_seventy"), FMath::IsNearlyEqual(Clerk->FirstPersonCamera->FieldOfView, 70.f, 0.1f));
		Check(TEXT("grab_camera_faces_head"), FVector::DotProduct(Clerk->FirstPersonCamera->GetForwardVector(), (Focus - Clerk->FirstPersonCamera->GetComponentLocation()).GetSafeNormal()) > 0.98f);
		Check(TEXT("grab_does_not_teleport_player_or_camera"), FVector::Dist2D(SavedLocation, Clerk->GetActorLocation()) < 0.1f && Clerk->FirstPersonCamera->GetRelativeLocation().Equals(FVector(0.f, 0.f, 66.f), 0.1f));
		Screenshot(TEXT("Grab"));
		Key(EKeys::E, true);
		NextStepTime = Now + 3.05;
		break;
	}
	case 20:
		Key(EKeys::E, false);
		Check(TEXT("hold_E_escapes_during_grab_camera"), !Clerk->IsGrabbed() && Clerk->FirstPersonCamera->FieldOfView == 85.f);
		Check(TEXT("escape_subtitle_triggered"), GM->SubtitleText == TEXT("I need some distance..."));
		GM->Sanity = 100.f;
		Customer->State = ECustomerState::MonsterGrabbing;
		Clerk->OnGrabbedByMonster(Customer.Get(), false);
		Item = GetWorld()->SpawnActor<AShiftItem>(Clerk->GetActorLocation(), FRotator::ZeroRotator);
		Item->InitProduct(ShiftData::Products()[0].Sku);
		Clerk->PickupItem(Item.Get());
		SavedLosses = GM->Losses;
		Key(EKeys::F, true);
		break;
	case 21:
		Key(EKeys::F, false);
		Check(TEXT("item_escape_during_camera_transition"), !Clerk->IsGrabbed() && Clerk->FirstPersonCamera->FieldOfView == 85.f && Customer->State == ECustomerState::MonsterStunned && GM->Losses > SavedLosses);
		GM->Sanity = 100.f;
		Customer->State = ECustomerState::MonsterGrabbing;
		Clerk->OnGrabbedByMonster(Customer.Get(), false);
		Key(EKeys::Escape, true);
		break;
	case 22:
		Key(EKeys::Escape, false);
		SavedFOV = Clerk->FirstPersonCamera->FieldOfView;
		SavedSanity = GM->Sanity;
		break;
	case 23:
		Check(TEXT("pause_freezes_grab_camera_and_sanity"), PC->IsPaused() && Clerk->FirstPersonCamera->FieldOfView == SavedFOV && GM->Sanity == SavedSanity);
		Key(EKeys::Escape, true);
		NextStepTime = Now + 0.5;
		break;
	case 24:
		Key(EKeys::Escape, false);
		Check(TEXT("resume_continues_grab_camera"), !PC->IsPaused() && FMath::IsNearlyEqual(Clerk->FirstPersonCamera->FieldOfView, 70.f, 0.1f));
		Customer->Destroy();
		break;
	case 25:
		Check(TEXT("destroyed_monster_restores_camera"), !Clerk->IsGrabbed() && Clerk->FirstPersonCamera->FieldOfView == 85.f);
		GM->StartNight(0);
		GM->Phase = EShiftPhase::Working;
		GM->RequestDialogue(EShiftDialogueEvent::WorkStart);
		Check(TEXT("urgent_dialogue_interrupts_work"), GM->RequestDialogue(EShiftDialogueEvent::Grabbed) && GM->SubtitleText == TEXT("Let go of me!"));
		Check(TEXT("lower_priority_dialogue_discarded"), !GM->RequestDialogue(EShiftDialogueEvent::LowSanity));
		Check(TEXT("same_event_cooldown"), !GM->RequestDialogue(EShiftDialogueEvent::Grabbed));
		Check(TEXT("escape_interrupts_grab_dialogue"), GM->RequestDialogue(EShiftDialogueEvent::Escaped));
		NextStepTime = Now + 3.2;
		break;
	case 26:
		Check(TEXT("expired_dialogue_has_no_backlog"), GM->SubtitleText.IsEmpty() && GM->SubtitleTime == 0.f);
		GM->ModifySanity(-66.f);
		Check(TEXT("low_sanity_crossing_triggers_once"), GM->SubtitleText == TEXT("Stay calm. Don't panic."));
		GM->SubtitleTime = 1.f;
		GM->ModifySanity(20.f);
		GM->ModifySanity(-25.f);
		Check(TEXT("low_sanity_recovery_does_not_repeat_line"), GM->SubtitleTime == 1.f);
		GM->StartNight(0);
		GM->Phase = EShiftPhase::Working;
		Customer = GetWorld()->SpawnActor<AShiftCustomer>(FVector(800.f, 240.f, 100.f), FRotator(0.f, -90.f, 0.f));
		if (!Customer.IsValid()) { Check(TEXT("reveal_fixture_spawned"), false); Finish(); return; }
		{
			FShiftCustomerSpec Spec = ShiftData::Nights()[1].Customers.Last();
			Spec.bMonster = true;
			Customer->Init(Spec);
			Customer->State = ECustomerState::MonsterStalking;
			GM->ActiveCustomer = Customer;
			GM->OnMonsterRevealed(Customer.Get(), false);
			Check(TEXT("unseen_reveal_has_no_spoiler_dialogue"), GM->SubtitleText.IsEmpty());
			GM->OnMonsterRevealed(Customer.Get(), true);
			Check(TEXT("witnessed_reveal_triggers_reaction"), GM->SubtitleText == TEXT("What... was that?"));
			Customer->State = ECustomerState::MonsterGrabbing;
			Clerk->OnGrabbedByMonster(Customer.Get(), false);
		}
		NextStepTime = Now + 0.4;
		break;
	case 27:
		GM->ModifySanity(-100.f);
		Check(TEXT("death_restores_grab_camera"), GM->Phase == EShiftPhase::GameOver && !Clerk->IsGrabbed() && Clerk->FirstPersonCamera->FieldOfView == 85.f && GM->SubtitleText.IsEmpty());
		GM->RestartCurrentNight();
		Check(TEXT("restart_clears_camera_and_dialogue"), Clerk->FirstPersonCamera->FieldOfView == 85.f && GM->SubtitleText.IsEmpty());
		GM->ReturnToTitle();
		break;
	case 28:
		Check(TEXT("title_clears_guidance_and_subtitles"), GM->Phase == EShiftPhase::Title && !Guide->bActive && Guide->Arrows->GetInstanceCount() == 0 && GM->SubtitleText.IsEmpty() && Clerk->FirstPersonCamera->FieldOfView == 85.f);
		Finish();
		break;
	default: break;
	}
}

void AShiftFeedbackTest::TickPlaythrough(float DeltaSeconds)
{
	AShiftStoreGameMode* Game = GetWorld()->GetAuthGameMode<AShiftStoreGameMode>();
	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	AShiftPlayerCharacter* Clerk = PC ? Cast<AShiftPlayerCharacter>(PC->GetPawn()) : nullptr;
	const double Now = FPlatformTime::Seconds();
	if (!Game || !Clerk) { return; }
	if (StartedAt == 0.)
	{
		FString UserDir;
		if (!FParse::Value(FCommandLine::Get(), TEXT("UserDir="), UserDir)
			|| FPaths::IsRelative(UserDir) || !FPaths::GetCleanFilename(UserDir).StartsWith(TEXT("ShiftStorePlaythrough-")))
		{
			Check(TEXT("playthrough_requires_isolated_user_dir"), false);
			Finish();
			return;
		}
		StartedAt = LastProgressAt = Now;
		FMath::RandInit(24);
		Game->ConfirmLanguage();
		Game->OnAdvanceScreenKey();
		Check(TEXT("starts_at_night_one"), Game->Phase == EShiftPhase::NightIntro && Game->NightIndex == 0);
	}
	const AShiftCustomer* ActiveCustomer = Game->ActiveCustomer.Get();
	const int32 CustomerState = ActiveCustomer ? int32(ActiveCustomer->State) : 15;
	const int32 Beat = Game->NightIndex * 100000 + Game->NextCustomerIdx * 1000 + Game->CustomersServed * 128
		+ int32(Game->Phase) * 16 + CustomerState;
	if (Beat != PlaythroughBeat)
	{
		LastProgressAt = Now;
		PlaythroughBeat = Beat;
	}
	if (Now - LastProgressAt > 25. || Now - StartedAt > 270. || Game->Phase == EShiftPhase::GameOver)
	{
		UE_LOG(LogTemp, Error, TEXT("Playthrough stalled: night %d phase %d customer %d state %d at %s going to %s"),
			Game->NightIndex + 1, int32(Game->Phase), Game->NextCustomerIdx, CustomerState,
			ActiveCustomer ? *ActiveCustomer->GetActorLocation().ToString() : TEXT("-"), ActiveCustomer ? *ActiveCustomer->TargetPos.ToString() : TEXT("-"));
		Check(TEXT("playthrough_reaches_ending_without_stalling"), false);
		Finish();
		return;
	}
	if (Game->Phase == EShiftPhase::NightIntro)
	{
		Check(FString::Printf(TEXT("night_%d_has_opening_tasks"), Game->NightIndex + 1),
			Game->ActiveTasks.Num() == Game->CurrentNightSpec().OpeningTasks.Num() && !Game->ActiveTasks.IsEmpty());
		// Give departing/entering customers room to walk through the normal entrance.
		Clerk->SetActorLocation(FVector(1250.f, 50.f, 100.f));
		Game->OnAdvanceScreenKey();
	}
	else if (Game->Phase == EShiftPhase::Dawn)
	{
		Check(FString::Printf(TEXT("night_%d_dawn_after_all_customers_and_cleanup"), Game->NightIndex + 1),
			Game->CustomersServed == Game->CurrentNightSpec().Customers.Num() && Game->ActiveTasks.IsEmpty() && !Game->Director->IsShifted());
		Game->OnAdvanceScreenKey();
	}
	else if (Game->Phase == EShiftPhase::Ending)
	{
		Check(TEXT("playthrough_reaches_ending_without_stalling"), Game->NightIndex + 1 == ShiftData::Nights().Num());
		Check(TEXT("walk_records_first_reveal"), bBenchmarkFinished && bSampledShift && RevealFrameMs > 0.);
		Finish();
	}
	else if (AShiftCustomer* Active = Game->ActiveCustomer.Get())
	{
		if (Game->NightIndex == 1 && Active->Spec.bMonster && !bBenchmarkFinished
			&& (Active->State == ECustomerState::WaitingForHelp || bBenchmarkStarted))
		{
			if (RunBenchmarkRoute(*Game, *Clerk, DeltaSeconds)) { return; }
		}
		if (Active->State == ECustomerState::WaitingForHelp && !Active->Spec.bMonster) { Game->OnCustomerHelped(Active); }
		else if (Active->State == ECustomerState::WaitingAtCheckout) { Game->OnCheckoutCompleted(Active); }
		else if (Active->IsMonsterActive())
		{
			const AShiftItem* Demand = Game->ActiveLostItem.Get();
			Check(FString::Printf(TEXT("night_%d_customer_%d_reveals_and_spawns_demand"), Game->NightIndex + 1, Game->NextCustomerIdx),
				Game->Director->IsShifted() && Demand && Demand->bLostItem);
			Clerk->SetActorLocation(FVector(1250.f, 50.f, 100.f));
			Game->OnMonsterDemandDelivered(Active);
		}
	}
	else if (!Game->ActiveTasks.IsEmpty() && (Game->Phase == EShiftPhase::Working || Game->Phase == EShiftPhase::Cleanup))
	{
		// Exercise the full scheduling and save flow. Input and hold duration are covered in the core self-test.
		Game->OnTaskCompleted(Game->ActiveTasks[0].Get());
	}
}

bool AShiftFeedbackTest::RunBenchmarkRoute(AShiftStoreGameMode& Game, AShiftPlayerCharacter& Clerk, float DeltaSeconds)
{
	const FVector Destination(395.f, 1380.f, 100.f);
	const double Now = FPlatformTime::Seconds();
	const bool bShifted = Game.Director->IsShifted();
	if (!bBenchmarkStarted || bShifted != bSampledShift)
	{
		if (bBenchmarkStarted) { RevealFrameMs = (Now - LastFrameTime) * 1000.; }
		else { Clerk.SetActorLocation(FVector(1250.f, 50.f, 100.f)); }
		bBenchmarkStarted = true;
		bSampledShift = bShifted;
		BenchmarkRoute = ShiftGuidance::FindRoute(GetWorld(), &Clerk, nullptr, Destination, true).Waypoints;
		BenchmarkPoint = 0;
	}
	if (LastFrameTime > 0.) { FrameTimes.Add((Now - LastFrameTime) * 1000.); }
	LastFrameTime = Now;
	const FVector Position = Clerk.GetActorLocation();
	// The walk measures frame time through the Shift transition, not monster pursuit: keep a close monster stunned.
	if (AShiftCustomer* Pursuer = Game.ActiveCustomer.Get(); Pursuer && Pursuer->IsMonsterActive()
		&& FVector::Dist2D(Pursuer->GetActorLocation(), Position) < 260.f)
	{
		Pursuer->Stun(1.5f);
	}
	while (BenchmarkRoute.IsValidIndex(BenchmarkPoint) && FVector::Dist2D(Position, BenchmarkRoute[BenchmarkPoint]) < 14.f) { ++BenchmarkPoint; }
	if (BenchmarkRoute.IsValidIndex(BenchmarkPoint) && !Clerk.IsGrabbed())
	{
		const FVector Offset = BenchmarkRoute[BenchmarkPoint] - Position;
		const FVector Direction = Offset.GetSafeNormal2D();
		Clerk.GetController()->SetControlRotation(FMath::RInterpConstantTo(Clerk.GetControlRotation(), Direction.Rotation(), DeltaSeconds, 270.f));
		Clerk.AddMovementInput(Direction, Offset.Size2D() < 35.f ? 0.5f : 1.f);
		return true;
	}
	Clerk.GetCharacterMovement()->StopMovementImmediately();
	bBenchmarkFinished = true;
	const bool bReached = FVector::Dist2D(Position, Destination) < 30.f && bShifted && !FrameTimes.IsEmpty();
	if (!bReached)
	{
		UE_LOG(LogTemp, Display, TEXT("BENCHMARK_FAIL pos=%s grabbed=%d shifted=%d route=%d point=%d"),
			*Position.ToString(), Clerk.IsGrabbed() ? 1 : 0, bShifted ? 1 : 0, BenchmarkRoute.Num(), BenchmarkPoint);
	}
	Check(TEXT("benchmark_walk_reaches_back_room_after_shift"), bReached);
	if (bReached)
	{
		double TotalMs = 0.;
		for (double Ms : FrameTimes) { TotalMs += Ms; }
		FrameTimes.Sort();
		const int32 P95Index = FMath::Clamp(FMath::CeilToInt(FrameTimes.Num() * 0.95) - 1, 0, FrameTimes.Num() - 1);
		UE_LOG(LogTemp, Display, TEXT("SHIFT_WALK_METRICS frames=%d avg_fps=%.2f p95_ms=%.2f reveal_ms=%.2f max_ms=%.2f"),
			FrameTimes.Num(), 1000. * FrameTimes.Num() / TotalMs, FrameTimes[P95Index], RevealFrameMs, FrameTimes.Last());
	}
	return false;
}

void AShiftFeedbackTest::Finish()
{
	bool bPassed = !Checks.IsEmpty();
	TSharedRef<FJsonObject> Results = MakeShared<FJsonObject>();
	for (const auto& Pair : Checks) { Results->SetBoolField(Pair.Key, Pair.Value); bPassed &= Pair.Value; }
	TSharedRef<FJsonObject> Report = MakeShared<FJsonObject>();
	Report->SetBoolField(TEXT("passed"), bPassed);
	Report->SetObjectField(TEXT("checks"), Results);
	Report->SetStringField(TEXT("language"), ShiftLoc::LanguageCode(ShiftLoc::CurrentLanguage()));
	FString Json;
	FJsonSerializer::Serialize(Report, TJsonWriterFactory<>::Create(&Json));
	const FString Dir = FPaths::ProjectSavedDir() / TEXT("Feedback") / ShiftLoc::LanguageCode(ShiftLoc::CurrentLanguage());
	IFileManager::Get().MakeDirectory(*Dir, true);
	FFileHelper::SaveStringToFile(Json, *(Dir / TEXT("report.json")), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
	FPlatformMisc::RequestExitWithStatus(!bPassed, bPassed ? 0 : 1);
	SetActorTickEnabled(false);
}
