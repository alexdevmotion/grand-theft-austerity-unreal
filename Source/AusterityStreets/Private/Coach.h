#pragma once

#include "Core/Traffic.h"
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Coach.generated.h"

class UBoxComponent;

/** The solid body of a tram, a bus or a far car near the player. The picture is an instance. This one is only there to be hit. */
UCLASS(NotPlaceable, Transient)
class AAusterityCoach : public AActor
{
	GENERATED_BODY()

public:
	AAusterityCoach();
	/** Moves with the vehicle, so whatever it meets is pushed at its speed. */
	void Follow(const Streets::Agent& Vehicle);
	virtual FVector GetVelocity() const override { return Velocity; }

	uint32 Serial = 0;

private:
	UPROPERTY() TObjectPtr<UBoxComponent> Box;
	FVector Velocity = FVector::ZeroVector;
};
