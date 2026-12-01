#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "ShiftResidentActor.generated.h"

class UPoseableMeshComponent;
class UPointLightComponent;

UENUM()
enum class EShiftResidentKind : uint8
{
	Steward,      // Otherworld weeping-angel ancestral steward: creeps closer when unseen, freezes when looked at
	WellLady,     // Otherworld restroom cursed-well apparition: bowed head snaps up when player nears
	LinMoEcho,    // Otherworld former clerk #04 apparition: eerie yet guides player through the arson mystery
	WindowPeeker  // Normal-world storefront glass / backroom doorway peeker: slides away when spotted
};

UCLASS()
class SHIFTSTORE_API AShiftResidentActor : public AActor
{
	GENERATED_BODY()

public:
	AShiftResidentActor();

	void Configure(EShiftResidentKind InKind);
	void ResetForNight(int32 NightIndex);
	void ResetFirstJumpscareFlag() { bFirstJumpscareDone = false; OtherworldExploreTimer = 0.f; }
	void TriggerOfficeLinMoAppearance();
	bool IsResidentVisible() const { return bVisibleNow; }
	EShiftResidentKind GetKind() const { return Kind; }

protected:
	virtual void Tick(float DeltaSeconds) override;

private:
	void ApplyPoseAndMaterials();
	void SetResidentVisible(bool bVisible);
	void FaceLocation(const FVector& TargetLoc, float DeltaSeconds, bool bInstant = false);
	bool IsPlayerLookingAtMe(const APawn* Player, float CosThreshold = 0.78f, float MaxDist = 1100.f) const;

	UPROPERTY() TObjectPtr<UPoseableMeshComponent> BodyPose;
	UPROPERTY() TObjectPtr<UPointLightComponent> AuraLight;
	UPROPERTY() TObjectPtr<class UStaticMeshComponent> LeftSocketMesh;
	UPROPERTY() TObjectPtr<class UStaticMeshComponent> RightSocketMesh;
	UPROPERTY() TObjectPtr<class UStaticMeshComponent> LeftPupilMesh;
	UPROPERTY() TObjectPtr<class UStaticMeshComponent> RightPupilMesh;
	UPROPERTY() TObjectPtr<class UStaticMeshComponent> MouthMesh;

	EShiftResidentKind Kind = EShiftResidentKind::Steward;
	bool bVisibleNow = false;
	bool bTriggeredThisNight = false;
	bool bOfficeLinMoPending = false;
	int32 ActiveNightIndex = 0;

	// Steward state
	float StewardStareTime = 0.f;
	float StewardCreepCooldown = 2.8f;
	float StewardVanishCooldown = 0.f;
	int32 StewardSpotIdx = 0;
	bool bFirstJumpscareDone = false;
	float OtherworldExploreTimer = 0.f;
	float JumpscareElapsed = 0.f;
	FVector JumpscareStartPos = FVector::ZeroVector;
	FVector JumpscareEndPos = FVector::ZeroVector;

	// WellLady state
	float WellHeadLiftAlpha = 0.f;

	// WindowPeeker state
	float PeekerNextAppearTimer = 18.f;
	float PeekerActiveTimer = 0.f;
	float PeekerSpottedTime = 0.f;
	bool bPeekerSlidingOut = false;
	FVector PeekerSlideDir = FVector::ZeroVector;
	int32 PeekerSpotToggle = 0;
};
