#pragma once

#include "CoreMinimal.h"

class UWorld;
class APawn;
class AActor;

enum class EShiftRouteStatus : uint8 { Reachable, Arrived, Unreachable };

struct FShiftRouteResult
{
	EShiftRouteStatus Status = EShiftRouteStatus::Unreachable;
	TArray<FVector> Waypoints;
};

namespace ShiftGuidance
{
	// Store aisle/door anchors, joined only when a player-sized capsule can walk between them.
	SHIFTSTORE_API FShiftRouteResult FindRoute(UWorld* World, APawn* Player, AActor* TargetActor, const FVector& Target, bool bRequireExactGoal = false);
	SHIFTSTORE_API bool CanWalkSegment(UWorld* World, APawn* Player, AActor* TargetActor, const FVector& Start, const FVector& End);
}

