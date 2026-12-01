#include "ShiftResidentActor.h"
#include "ShiftStoreGameMode.h"
#include "ShiftDirector.h"
#include "ShiftPlayerCharacter.h"
#include "ShiftLocalization.h"
#include "Components/PoseableMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Kismet/GameplayStatics.h"
#include "Camera/CameraComponent.h"
#include "UObject/ConstructorHelpers.h"

AShiftResidentActor::AShiftResidentActor()
{
	PrimaryActorTick.bCanEverTick = true;

	USceneComponent* Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);

	BodyPose = CreateDefaultSubobject<UPoseableMeshComponent>(TEXT("BodyPose"));
	BodyPose->SetupAttachment(Root);
	BodyPose->SetRelativeRotation(FRotator(0.f, -90.f, 0.f));
	BodyPose->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	BodyPose->SetCastShadow(false);

	AuraLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("AuraLight"));
	AuraLight->SetupAttachment(Root);
	AuraLight->SetRelativeLocation(FVector(0.f, 0.f, 138.f));
	AuraLight->SetIntensityUnits(ELightUnits::Lumens);
	AuraLight->SetIntensity(0.f);
	AuraLight->SetAttenuationRadius(320.f);
	AuraLight->SetCastShadows(false);

	static ConstructorHelpers::FObjectFinder<USkeletalMesh> MannyFinder(TEXT("/Game/Characters/Mannequins/Meshes/SKM_Manny_Simple.SKM_Manny_Simple"));
	if (MannyFinder.Succeeded())
	{
		BodyPose->SetSkinnedAssetAndUpdate(MannyFinder.Object);
	}

	// Hollow dark eye sockets, pinpoint crimson pupils & wide black mouth for close-up horror silhouette
	static ConstructorHelpers::FObjectFinder<UStaticMesh> SphereFinder(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	auto MakeFacePart = [&](const TCHAR* Name) -> UStaticMeshComponent*
	{
		UStaticMeshComponent* C = CreateDefaultSubobject<UStaticMeshComponent>(Name);
		C->SetupAttachment(BodyPose, TEXT("head"));
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->SetCastShadow(false);
		C->SetVisibility(false);
		if (SphereFinder.Succeeded()) { C->SetStaticMesh(SphereFinder.Object); }
		return C;
	};
	LeftSocketMesh = MakeFacePart(TEXT("LeftSocket"));
	RightSocketMesh = MakeFacePart(TEXT("RightSocket"));
	LeftPupilMesh = MakeFacePart(TEXT("LeftPupil"));
	RightPupilMesh = MakeFacePart(TEXT("RightPupil"));
	MouthMesh = MakeFacePart(TEXT("Mouth"));
}

void AShiftResidentActor::Configure(EShiftResidentKind InKind)
{
	Kind = InKind;
	ApplyPoseAndMaterials();
	SetResidentVisible(false);
}

void AShiftResidentActor::ApplyPoseAndMaterials()
{
	if (!BodyPose) { return; }

	UMaterialInterface* BaseMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	if (BaseMat)
	{
		FLinearColor TorsoCol(0.06f, 0.02f, 0.02f, 1.f);
		FLinearColor HeadCol(0.74f, 0.72f, 0.68f, 1.f);
		if (Kind == EShiftResidentKind::Steward)
		{
			TorsoCol = FLinearColor(0.14f, 0.02f, 0.02f, 1.f); // Deep lacquer-crimson funerary robe
			HeadCol = FLinearColor(0.84f, 0.80f, 0.72f, 1.f);  // Pale paper-effigy face
			AuraLight->SetLightColor(FLinearColor(0.95f, 0.12f, 0.08f, 1.f));
		}
		else if (Kind == EShiftResidentKind::WellLady)
		{
			TorsoCol = FLinearColor(0.08f, 0.14f, 0.12f, 1.f); // Soaked jade-charcoal shroud
			HeadCol = FLinearColor(0.68f, 0.86f, 0.76f, 1.f);  // Ghostly pale green skin
			AuraLight->SetLightColor(FLinearColor(0.18f, 0.96f, 0.56f, 1.f));
		}
		else if (Kind == EShiftResidentKind::LinMoEcho)
		{
			TorsoCol = FLinearColor(0.10f, 0.24f, 0.28f, 1.f); // Faded clerk apron blue-cyan echo
			HeadCol = FLinearColor(0.66f, 0.78f, 0.80f, 1.f);
			AuraLight->SetLightColor(FLinearColor(0.26f, 0.86f, 0.92f, 1.f));
		}
		else
		{
			TorsoCol = FLinearColor(0.03f, 0.03f, 0.035f, 1.f); // Stark midnight silhouette
			HeadCol = FLinearColor(0.28f, 0.26f, 0.24f, 1.f);
			AuraLight->SetLightColor(FLinearColor(0.85f, 0.18f, 0.12f, 1.f));
		}

		if (UMaterialInstanceDynamic* Mat0 = UMaterialInstanceDynamic::Create(BaseMat, this))
		{
			Mat0->SetVectorParameterValue(TEXT("Color"), TorsoCol);
			BodyPose->SetMaterial(0, Mat0);
		}
		if (UMaterialInstanceDynamic* Mat1 = UMaterialInstanceDynamic::Create(BaseMat, this))
		{
			Mat1->SetVectorParameterValue(TEXT("Color"), HeadCol);
			if (BodyPose->GetNumMaterials() > 1) { BodyPose->SetMaterial(1, Mat1); }
		}
	}

	// Distinct unsettling skeletal silhouettes via UPoseableMeshComponent
	if (Kind == EShiftResidentKind::Steward)
	{
		BodyPose->SetBoneRotationByName(TEXT("neck_01"), FRotator(8.f, 0.f, 22.f), EBoneSpaces::ComponentSpace);
		BodyPose->SetBoneRotationByName(TEXT("head"), FRotator(10.f, 0.f, 26.f), EBoneSpaces::ComponentSpace);

		// Position sunken black eye sockets, glowing red pinpoint pupils & gaping dark mouth on Manny's head
		if (BaseMat && LeftSocketMesh && RightSocketMesh && LeftPupilMesh && RightPupilMesh && MouthMesh)
		{
			UMaterialInstanceDynamic* PitchBlack = UMaterialInstanceDynamic::Create(BaseMat, this);
			UMaterialInstanceDynamic* BloodPupil = UMaterialInstanceDynamic::Create(BaseMat, this);
			if (PitchBlack) { PitchBlack->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.005f, 0.002f, 0.002f, 1.f)); }
			if (BloodPupil) { BloodPupil->SetVectorParameterValue(TEXT("Color"), FLinearColor(6.0f, 0.12f, 0.06f, 1.f)); }

			// Head bone local axes on SKM_Manny_Simple: X=up along skull, Y=forward(face), Z=left/right
			LeftSocketMesh->SetRelativeLocation(FVector(7.5f, 10.2f, -3.4f));
			LeftSocketMesh->SetRelativeScale3D(FVector(0.036f, 0.018f, 0.042f));
			RightSocketMesh->SetRelativeLocation(FVector(7.5f, 10.2f, 3.4f));
			RightSocketMesh->SetRelativeScale3D(FVector(0.036f, 0.018f, 0.042f));

			LeftPupilMesh->SetRelativeLocation(FVector(7.5f, 11.2f, -3.3f));
			LeftPupilMesh->SetRelativeScale3D(FVector(0.010f, 0.010f, 0.010f));
			RightPupilMesh->SetRelativeLocation(FVector(7.5f, 11.2f, 3.3f));
			RightPupilMesh->SetRelativeScale3D(FVector(0.010f, 0.010f, 0.010f));

			MouthMesh->SetRelativeLocation(FVector(0.5f, 9.8f, 0.f));
			MouthMesh->SetRelativeScale3D(FVector(0.055f, 0.022f, 0.068f));

			for (UStaticMeshComponent* C : { LeftSocketMesh.Get(), RightSocketMesh.Get(), MouthMesh.Get() })
			{
				if (PitchBlack) { C->SetMaterial(0, PitchBlack); }
				C->SetVisibility(true);
			}
			for (UStaticMeshComponent* C : { LeftPupilMesh.Get(), RightPupilMesh.Get() })
			{
				if (BloodPupil) { C->SetMaterial(0, BloodPupil); }
				C->SetVisibility(true);
			}
		}
	}
	else if (Kind == EShiftResidentKind::WellLady)
	{
		BodyPose->SetBoneRotationByName(TEXT("neck_01"), FRotator(-32.f, 0.f, 0.f), EBoneSpaces::ComponentSpace);
		BodyPose->SetBoneRotationByName(TEXT("head"), FRotator(-44.f, 0.f, 0.f), EBoneSpaces::ComponentSpace);
	}
	else if (Kind == EShiftResidentKind::LinMoEcho)
	{
		BodyPose->SetBoneRotationByName(TEXT("upperarm_r"), FRotator(38.f, -20.f, -55.f), EBoneSpaces::ComponentSpace);
		BodyPose->SetBoneRotationByName(TEXT("lowerarm_r"), FRotator(0.f, 0.f, -18.f), EBoneSpaces::ComponentSpace);
	}
}

void AShiftResidentActor::SetResidentVisible(bool bVisible)
{
	if (bVisibleNow == bVisible) { return; }
	bVisibleNow = bVisible;
	SetActorHiddenInGame(!bVisible);
	if (AuraLight)
	{
		float TargetInt = 0.f;
		if (bVisible)
		{
			TargetInt = (Kind == EShiftResidentKind::WindowPeeker) ? 45.f : 140.f;
		}
		AuraLight->SetIntensity(TargetInt);
	}
}

void AShiftResidentActor::ResetForNight(int32 NightIndex)
{
	ActiveNightIndex = FMath::Clamp(NightIndex, 0, 2);
	bTriggeredThisNight = false;
	bOfficeLinMoPending = false;
	StewardStareTime = 0.f;
	StewardCreepCooldown = 2.6f;
	StewardVanishCooldown = 0.f;
	StewardSpotIdx = ActiveNightIndex % 3;
	WellHeadLiftAlpha = 0.f;
	PeekerNextAppearTimer = FMath::FRandRange(16.f, 26.f);
	PeekerActiveTimer = 0.f;
	PeekerSpottedTime = 0.f;
	bPeekerSlidingOut = false;

	if (Kind == EShiftResidentKind::Steward)
	{
		static const FVector StewardSpots[] = {
			FVector(1420.f, 940.f, 0.f),   // Back-corridor threshold
			FVector(420.f, 1340.f, 0.f),   // Warehouse under crimson lantern
			FVector(220.f, 580.f, 0.f)     // West aisle shadow
		};
		SetActorLocation(StewardSpots[StewardSpotIdx]);
	}
	else if (Kind == EShiftResidentKind::WellLady)
	{
		// Rising waist-up from the cursed stone well inside the Staff Restroom
		SetActorLocationAndRotation(FVector(1475.f, 1445.f, -26.f), FRotator(0.f, -120.f, 0.f));
		ApplyPoseAndMaterials();
	}
	else if (Kind == EShiftResidentKind::LinMoEcho)
	{
		if (ActiveNightIndex == 0)
		{
			// Night 1: standing beside the warehouse newspaper clipping
			SetActorLocationAndRotation(FVector(360.f, 1495.f, 0.f), FRotator(0.f, -90.f, 0.f));
		}
		else if (ActiveNightIndex == 1)
		{
			// Night 2: waits in Manager's Office after phone is answered
			SetActorLocationAndRotation(FVector(1070.f, 1550.f, 0.f), FRotator(0.f, -90.f, 0.f));
		}
		else
		{
			// Night 3: standing beside the overturned center coffin
			SetActorLocationAndRotation(FVector(800.f, 535.f, 0.f), FRotator(0.f, -90.f, 0.f));
		}
	}
	SetResidentVisible(false);
}

void AShiftResidentActor::TriggerOfficeLinMoAppearance()
{
	if (Kind != EShiftResidentKind::LinMoEcho) { return; }
	bOfficeLinMoPending = true;
	bTriggeredThisNight = false;
	SetActorLocationAndRotation(FVector(1070.f, 1550.f, 0.f), FRotator(0.f, -90.f, 0.f));
}

void AShiftResidentActor::FaceLocation(const FVector& TargetLoc, float DeltaSeconds, bool bInstant)
{
	FVector Dir = TargetLoc - GetActorLocation();
	Dir.Z = 0.f;
	if (Dir.SizeSquared2D() < 4.f) { return; }
	const FRotator Desired = Dir.Rotation();
	if (bInstant)
	{
		SetActorRotation(Desired);
	}
	else
	{
		SetActorRotation(FMath::RInterpTo(GetActorRotation(), Desired, DeltaSeconds, 5.5f));
	}
}

bool AShiftResidentActor::IsPlayerLookingAtMe(const APawn* Player, float CosThreshold, float MaxDist) const
{
	if (!Player) { return false; }
	FVector EyeLoc = Player->GetActorLocation() + FVector(0.f, 0.f, 64.f);
	FVector EyeFwd = Player->GetActorForwardVector();
	if (const UCameraComponent* Cam = Player->FindComponentByClass<UCameraComponent>())
	{
		EyeLoc = Cam->GetComponentLocation();
		EyeFwd = Cam->GetForwardVector();
	}
	const FVector ToMe = (GetActorLocation() + FVector(0.f, 0.f, 130.f)) - EyeLoc;
	const float Dist = ToMe.Size();
	if (Dist > MaxDist || Dist < 1.f) { return false; }
	return FVector::DotProduct(EyeFwd, ToMe / Dist) >= CosThreshold;
}

void AShiftResidentActor::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	AShiftStoreGameMode* GM = GetWorld() ? GetWorld()->GetAuthGameMode<AShiftStoreGameMode>() : nullptr;
	if (!GM) { return; }

	const bool bPlayable = (GM->Phase == EShiftPhase::Working || GM->Phase == EShiftPhase::Cleanup);
	const bool bOtherworld = GM->Director && GM->Director->IsEffectiveShifted();
	const bool bMonsterChase = GM->ActiveCustomer.IsValid() && GM->Director && GM->Director->IsMonsterShifted();
	APawn* Player = UGameplayStatics::GetPlayerPawn(this, 0);

	if (!bPlayable || !Player)
	{
		SetResidentVisible(false);
		return;
	}

	if (Kind == EShiftResidentKind::Steward)
	{
		AShiftPlayerCharacter* PlayerChar = Cast<AShiftPlayerCharacter>(Player);
		// During the 0.85s close-up + 0.30s blackout jumpscare: lunge into camera, twitch head & raise clawing arms!
		if (PlayerChar && PlayerChar->IsInResidentJumpscare())
		{
			if (PlayerChar->ResidentBlackoutAlpha > 0.5f)
			{
				SetResidentVisible(false);
				StewardVanishCooldown = 16.f;
				static const FVector StewardSpots[] = {
					FVector(1420.f, 940.f, 0.f),
					FVector(420.f, 1340.f, 0.f),
					FVector(220.f, 580.f, 0.f)
				};
				StewardSpotIdx = (StewardSpotIdx + 1) % 3;
				SetActorLocation(StewardSpots[StewardSpotIdx]);
				ApplyPoseAndMaterials();
			}
			else
			{
				JumpscareElapsed += DeltaSeconds;
				const float LungeAlpha = FMath::Clamp(JumpscareElapsed / 0.28f, 0.f, 1.f);
				SetActorLocation(FMath::Lerp(JumpscareStartPos, JumpscareEndPos, FMath::InterpEaseOut(0.f, 1.f, LungeAlpha, 2.2f)));
				FaceLocation(Player->GetActorLocation(), DeltaSeconds, true);
				SetResidentVisible(true);
				if (AuraLight)
				{
					// Harsh under-chin hellish strobe light for dramatic facial shadows
					AuraLight->SetRelativeLocation(FVector(22.f, 0.f, 118.f));
					const float Strobe = (FMath::Fmod(JumpscareElapsed, 0.11f) < 0.055f) ? 1100.f : 480.f;
					AuraLight->SetIntensity(Strobe);
				}
				if (BodyPose)
				{
					// Violent head twitch & both arms lunging forward toward the camera!
					const float TwitchRoll = FMath::Sin(JumpscareElapsed * 74.f) * 28.f;
					const float TwitchPitch = FMath::Cos(JumpscareElapsed * 58.f) * 14.f;
					BodyPose->SetBoneRotationByName(TEXT("head"), FRotator(TwitchPitch, 0.f, TwitchRoll), EBoneSpaces::ComponentSpace);
					BodyPose->SetBoneRotationByName(TEXT("upperarm_l"), FRotator(-72.f, 25.f, 18.f), EBoneSpaces::ComponentSpace);
					BodyPose->SetBoneRotationByName(TEXT("upperarm_r"), FRotator(-72.f, -25.f, -18.f), EBoneSpaces::ComponentSpace);
				}
				if (MouthMesh)
				{
					// Gaping screaming mouth snaps wide open!
					MouthMesh->SetRelativeScale3D(FVector(0.088f, 0.028f, 0.082f));
				}
			}
			return;
		}

		if (!bOtherworld || bMonsterChase)
		{
			SetResidentVisible(false);
			StewardStareTime = 0.f;
			return;
		}
		if (StewardVanishCooldown > 0.f)
		{
			StewardVanishCooldown = FMath::Max(0.f, StewardVanishCooldown - DeltaSeconds);
			SetResidentVisible(false);
			return;
		}
		SetResidentVisible(true);
		const bool bLookedAt = IsPlayerLookingAtMe(Player, 0.70f, 1250.f);
		const float Dist = FVector::Dist2D(Player->GetActorLocation(), GetActorLocation());

		// One-time signature first-exploration Otherworld jumpscare (0.85s lunge close-up + 0.30s blackout eject)
		if (!bFirstJumpscareDone && !GM->IsAutomatedSession() && PlayerChar && !PlayerChar->IsGrabbed())
		{
			OtherworldExploreTimer += DeltaSeconds;
			if (OtherworldExploreTimer >= 5.5f || Dist < 290.f)
			{
				bFirstJumpscareDone = true;
				JumpscareElapsed = 0.f;
				const FVector CamLoc = PlayerChar->FirstPersonCamera ? PlayerChar->FirstPersonCamera->GetComponentLocation() : (Player->GetActorLocation() + FVector(0.f, 0.f, 64.f));
				FVector CamFwd = PlayerChar->FirstPersonCamera ? PlayerChar->FirstPersonCamera->GetForwardVector() : Player->GetActorForwardVector();
				CamFwd.Z = 0.f;
				if (!CamFwd.Normalize()) { CamFwd = FVector(0.f, 1.f, 0.f); }
				// Align Steward's face (Z ~ +150 above root) directly with player's eye height!
				const float RootZ = CamLoc.Z - 150.f;
				JumpscareStartPos = FVector(CamLoc.X, CamLoc.Y, RootZ) + CamFwd * 56.f;
				JumpscareEndPos = FVector(CamLoc.X, CamLoc.Y, RootZ) + CamFwd * 36.f;
				SetActorLocation(JumpscareStartPos);
				FaceLocation(Player->GetActorLocation(), DeltaSeconds, true);
				if (AuraLight)
				{
					AuraLight->SetRelativeLocation(FVector(22.f, 0.f, 118.f));
					AuraLight->SetIntensity(1100.f);
				}
				const FVector FaceLoc = FVector(JumpscareEndPos.X, JumpscareEndPos.Y, CamLoc.Z + 2.f);
				PlayerChar->StartResidentJumpscare(FaceLoc, 1.15f);
				GM->HeartbeatPulseAlpha = 1.f;
				GM->ModifySanity(-10.f);
				// Layer the REAL high-impact jumpscare_reveal.wav + synthesized dissonant shriek & sub-bass slam!
				GM->PlayExternalOrSynthesizedCue(TEXT("jumpscare_reveal.wav"), 125.f, 0.85f, 1.15f, true);
				GM->PlayJumpscareStinger();
				GM->SubtitleText = ShiftLoc::Text(TEXT("...Yin-Yang Eye? Get out of the Shen ancestral hall!!"));
				GM->SubtitleTime = 4.8f;
				GM->SetStatusBanner(TEXT("Your Yin-Yang Eye suffered backlash! Forced shut back into the normal store..."), 4.6f);
				return;
			}
		}

		if (!bLookedAt)
		{
			StewardStareTime = FMath::Max(0.f, StewardStareTime - DeltaSeconds * 1.5f);
			FaceLocation(Player->GetActorLocation(), DeltaSeconds, true);
			if (!GM->IsAutomatedSession())
			{
				StewardCreepCooldown -= DeltaSeconds;
				if (StewardCreepCooldown <= 0.f && Dist > 210.f && Dist < 1200.f)
				{
					StewardCreepCooldown = FMath::FRandRange(2.4f, 3.8f);
					FVector StepDir = Player->GetActorLocation() - GetActorLocation();
					StepDir.Z = 0.f;
					if (StepDir.Normalize())
					{
						SetActorLocation(GetActorLocation() + StepDir * FMath::Min(135.f, Dist - 190.f));
						const FVector SoundLoc = GetActorLocation();
						GM->PlayFootstepCue(&SoundLoc, 0.34f);
					}
				}
			}
		}
		else if (!GM->IsAutomatedSession())
		{
			// Frozen in place while staring back; staring too long or getting too close triggers vanish scare
			StewardStareTime += DeltaSeconds;
			if (StewardStareTime > 2.0f || Dist < 175.f)
			{
				StewardStareTime = 0.f;
				StewardVanishCooldown = 14.f;
				StewardSpotIdx = (StewardSpotIdx + 1) % 3;
				static const FVector StewardSpots[] = {
					FVector(1420.f, 940.f, 0.f),
					FVector(420.f, 1340.f, 0.f),
					FVector(220.f, 580.f, 0.f)
				};
				SetActorLocation(StewardSpots[StewardSpotIdx]);
				SetResidentVisible(false);
				GM->HeartbeatPulseAlpha = FMath::Max(GM->HeartbeatPulseAlpha, 0.72f);
				GM->ModifySanity(-6.f);
				GM->PlayExternalOrSynthesizedCue(TEXT("heartbeat_reverb.wav"), 115.f, 0.45f, 0.42f, true);
				GM->SubtitleText = ShiftLoc::Text(TEXT("...Who let an outsider into the Shen hall?"));
				GM->SubtitleTime = 4.2f;
			}
		}
		return;
	}

	if (Kind == EShiftResidentKind::WellLady)
	{
		if (ActiveNightIndex < 1 || !bOtherworld)
		{
			SetResidentVisible(false);
			return;
		}
		SetResidentVisible(true);
		FaceLocation(Player->GetActorLocation(), DeltaSeconds, false);
		const float Dist = FVector::Dist2D(Player->GetActorLocation(), GetActorLocation());
		const bool bClose = Dist < 235.f;
		WellHeadLiftAlpha = FMath::FInterpConstantTo(WellHeadLiftAlpha, bClose ? 1.f : 0.f, DeltaSeconds, 2.2f);
		if (BodyPose)
		{
			const float Pitch = FMath::Lerp(-44.f, 6.f, WellHeadLiftAlpha);
			BodyPose->SetBoneRotationByName(TEXT("head"), FRotator(Pitch, 0.f, 0.f), EBoneSpaces::ComponentSpace);
		}
		if (bClose && !bTriggeredThisNight && !GM->IsAutomatedSession())
		{
			bTriggeredThisNight = true;
			GM->HeartbeatPulseAlpha = FMath::Max(GM->HeartbeatPulseAlpha, 0.85f);
			GM->ModifySanity(-5.f);
			GM->PlayExternalOrSynthesizedCue(TEXT("heartbeat_fast.wav"), 185.f, 0.55f, 0.48f, true);
			GM->SubtitleText = ShiftLoc::Text(TEXT("...It burns... who bolted the hall doors from outside?!"));
			GM->SubtitleTime = 5.2f;
		}
		return;
	}

	if (Kind == EShiftResidentKind::LinMoEcho)
	{
		const bool bNightAllowed = (ActiveNightIndex == 0) || (ActiveNightIndex == 1 && bOfficeLinMoPending) || (ActiveNightIndex == 2);
		if (!bOtherworld || !bNightAllowed || bTriggeredThisNight)
		{
			SetResidentVisible(false);
			return;
		}
		SetResidentVisible(true);
		FaceLocation(Player->GetActorLocation(), DeltaSeconds, false);
		const float Dist = FVector::Dist2D(Player->GetActorLocation(), GetActorLocation());
		if (Dist < 255.f && !GM->IsAutomatedSession())
		{
			bTriggeredThisNight = true;
			bOfficeLinMoPending = false;
			SetResidentVisible(false);
			GM->HeartbeatPulseAlpha = FMath::Max(GM->HeartbeatPulseAlpha, 0.55f);
			GM->PlayExternalOrSynthesizedCue(TEXT("cloth_rustle.wav"), 240.f, 0.35f, 0.36f, true);
			if (ActiveNightIndex == 0)
			{
				GM->SubtitleText = ShiftLoc::Text(TEXT("Lin Mo: ...Look at the old newspaper on the floor. Don't trust the manager."));
			}
			else if (ActiveNightIndex == 1)
			{
				GM->SubtitleText = ShiftLoc::Text(TEXT("Lin Mo: ...I never quit. The ledger on his desk has all our names..."));
			}
			else
			{
				GM->SubtitleText = ShiftLoc::Text(TEXT("Lin Mo: ...The manager started the fire 18 years ago! Grab his brass key and burn the deed!"));
			}
			GM->SubtitleTime = 6.0f;
		}
		return;
	}

	if (Kind == EShiftResidentKind::WindowPeeker)
	{
		if (GM->IsAutomatedSession() || bOtherworld || bMonsterChase)
		{
			SetResidentVisible(false);
			bPeekerSlidingOut = false;
			return;
		}
		if (!bVisibleNow)
		{
			PeekerNextAppearTimer -= DeltaSeconds;
			if (PeekerNextAppearTimer <= 0.f)
			{
				PeekerNextAppearTimer = FMath::FRandRange(28.f, 44.f);
				PeekerActiveTimer = 11.f;
				PeekerSpottedTime = 0.f;
				bPeekerSlidingOut = false;
				if (PeekerSpotToggle % 2 == 0)
				{
					// Peeking through the front glass storefront window from outside
					SetActorLocationAndRotation(FVector(660.f, -46.f, 0.f), FRotator(0.f, 90.f, 0.f));
					PeekerSlideDir = FVector(-1.f, 0.f, 0.f);
				}
				else
				{
					// Peeking around the backroom corridor doorway into the sales floor
					SetActorLocationAndRotation(FVector(1395.f, 1078.f, 0.f), FRotator(0.f, -90.f, 0.f));
					PeekerSlideDir = FVector(1.f, 0.f, 0.f);
				}
				++PeekerSpotToggle;
				SetResidentVisible(true);
			}
			return;
		}

		PeekerActiveTimer -= DeltaSeconds;
		const float Dist = FVector::Dist2D(Player->GetActorLocation(), GetActorLocation());
		if (!bPeekerSlidingOut && (IsPlayerLookingAtMe(Player, 0.80f, 1150.f) || Dist < 290.f))
		{
			PeekerSpottedTime += DeltaSeconds;
			if (PeekerSpottedTime >= 0.85f || Dist < 260.f)
			{
				bPeekerSlidingOut = true;
				GM->HeartbeatPulseAlpha = FMath::Max(GM->HeartbeatPulseAlpha, 0.45f);
				GM->PlayExternalOrSynthesizedCue(TEXT("cloth_rustle.wav"), 150.f, 0.22f, 0.28f, true);
			}
		}
		if (bPeekerSlidingOut)
		{
			SetActorLocation(GetActorLocation() + PeekerSlideDir * 240.f * DeltaSeconds);
			if (PeekerActiveTimer <= 9.5f || PeekerSpottedTime > 1.7f)
			{
				SetResidentVisible(false);
				bPeekerSlidingOut = false;
			}
			PeekerSpottedTime += DeltaSeconds;
		}
		else if (PeekerActiveTimer <= 0.f)
		{
			SetResidentVisible(false);
		}
	}
}
