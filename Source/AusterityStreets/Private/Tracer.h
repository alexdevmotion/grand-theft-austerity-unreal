#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Tracer.generated.h"

/** A pistol shot as a short streak of light. */
UCLASS(NotPlaceable, Transient)
class AAusterityTracer : public AActor
{
	GENERATED_BODY()

public:
	static void Draw(UWorld* World, const FVector& From, const FVector& To, const FLinearColor& Colour, float Seconds);
};
