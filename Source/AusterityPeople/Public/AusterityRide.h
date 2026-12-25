#pragma once

#include "CoreMinimal.h"
#include "AusterityInterfaces.h"

class UAusterityBody;

/**
 * How a body looks on its way into a vehicle, at the wheel and on its way out. The vehicle decides where the body is
 * (IAusterityVehicle::BoardingPose), this decides what the arms and legs do. Players and townspeople share it.
 */
struct AUSTERITYPEOPLE_API FAusterityRide
{
	/** Through: the vehicle has taken the body over and collision is off. */
	enum class EStep : uint8 { None, Approach, Through, Seated };
	EStep Step = EStep::None;
	TWeakObjectPtr<AActor> Car;

	IAusterityVehicle* Vehicle() const { return Cast<IAusterityVehicle>(Car.Get()); }
	/** Entering, Leaving and Pulled. Moves Owner and its Figure to where the vehicle wants them. */
	void Show(AActor& Owner, UAusterityBody& Figure, const FAusterityBoardingPose& Pose, float Dt);
	/** BoardingEnded with Seated: hang on to the vehicle with hands on the wheel. */
	void Sit(AActor& Owner, UAusterityBody& Figure, AActor& Vehicle, const FTransform& Where);
	void Drive(AActor& Owner, UAusterityBody& Figure);
	/** Standing on Where again, or null to keep the feet where they are. Returns the yaw to go on with. */
	float Stand(AActor& Owner, UAusterityBody& Figure, const FVector* Where);

private:
	/** Relative to the vehicle, so it leans and turns with it. */
	FTransform Place;
	FQuat Turn = FQuat::Identity;
	bool bHauling = false, bTurned = false;
	EAusterityBoarding Phase = EAusterityBoarding::Stopping;
	TWeakObjectPtr<USceneComponent> Rim;
	bool bLooked = false;
};
