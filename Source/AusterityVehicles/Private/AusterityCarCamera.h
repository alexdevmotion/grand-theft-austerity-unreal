#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "AusterityCarCamera.generated.h"

class AAusterityCar;
struct FMinimalViewInfo;

/** A weight on a spring. Exact for any frame time. */
struct FAusteritySpring
{
	FVector Value = FVector::ZeroVector;
	FVector Rate = FVector::ZeroVector;
	/** Damping 1 settles without overshoot. */
	void Follow(const FVector& Goal, double Hz, double Damping, double Dt);
};

/** Chase, cockpit and bonnet views. Each answers the road in its own way. */
UCLASS()
class UAusterityCarCamera : public UActorComponent
{
	GENERATED_BODY()

public:
	void Look(const AAusterityCar& Car, float Dt, FMinimalViewInfo& Out);
	/** Mouse or stick movement. */
	void Turn(const FVector2D& By, bool bStick);
	void Jolt(const FVector& Direction, float Speed);
	/** Forget the past after a teleport or a change of view. */
	void Snap() { bFresh = true; }

	bool bLookBack = false;
	/** Player settings, 0 to 1 or more. */
	float Movement = 1;
	float Stabilise = 0.65f;
	float Distance = 1;
	float FieldOfView = 78;
	float MouseSpeed = 1;
	bool bInvert = false;

private:
	bool bFresh = true;
	FVector2D Offset = FVector2D::ZeroVector;
	float Idle = 0;
	double Orbit = 0;
	double Pitch = 0;
	double Reach = 0;
	double Lead = 0;
	double Fast = 0;
	double Behind = 0;
	double Height = 0;
	double HeightRate = 0;
	FAusteritySpring Head;
	FAusteritySpring Nod;
	FAusteritySpring Shake;

	void Chase(const AAusterityCar& Car, float Dt, FMinimalViewInfo& Out);
	void Inside(const AAusterityCar& Car, float Dt, FMinimalViewInfo& Out, bool bBonnet);
};
