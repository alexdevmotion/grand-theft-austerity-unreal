#pragma once

#include "CoreMinimal.h"
#include "AusterityInterfaces.h"

class AAusterityCar;

/**
 * One person getting in or out of a car: src/motor.ts Transfer and src/takeover.ts in Unreal axes.
 * The walk around the car is physical. Only the short movement through the open doorway follows the car.
 */
class FAusterityTransfer
{
public:
	enum class EStep : uint8 { Going, Seated, Outside, Cancelled };

	FAusterityTransfer(AAusterityCar& InCar, AActor* InPerson, bool bInEntering, int32 InSide, AActor* InDriver, bool bInOccupied);

	/** Choose a door and a way to it. False when both are blocked. */
	bool Plan();
	EStep Tick(float Dt);
	void Pose(FAusterityBoardingPose& Out) const;
	void DriverPose(FAusterityBoardingPose& Out) const;

	/** Doors 0 to 1. */
	float Opening() const;
	/** Still possible to change one's mind. */
	bool IsApproaching() const { return bStopping || Path.Num() > 0; }
	bool IsPulling() const { return bOccupied && Pull < 1; }
	/** The driver has both feet on the ground. */
	bool IsDriverOut() const { return bOccupied && Pull >= 0.74; }
	FTransform Stand() const;

	TWeakObjectPtr<AActor> Person, Driver;
	const bool bEntering;
	/** Somebody else sits at the wheel. */
	const bool bOccupied;
	int32 Side;
	bool bStopping = true;
	/** The player's own empty car. Nobody is left standing beside it. */
	bool bOwn = false;
	/** World time by which the player sits in the own car, whatever is in the way. */
	double Deadline = 0;
	/** Why it ended badly. */
	const TCHAR* Trouble = nullptr;

private:
	AAusterityCar& Car;
	/** Where the walk goes, in the car's frame, centimetres. */
	TArray<FVector> Path;
	const int32 Wanted;
	double Elapsed = 0;
	double Pull = 0;
	double Waiting = 0;
	double Pace = 375;
	double Closest = TNumericLimits<double>::Max();
	double SinceProgress = 0;
	/** How far from the ideal spot the walk ended. Faded out during the reach. */
	FVector Start = FVector::ZeroVector;
	double StartYaw = 0;
	/** The first door did not open far enough, so this is the other one. */
	bool bTurned = false;
	/** The way being walked, and all those that led nowhere, one bit each. */
	int32 Way = 0;
	uint32 Tried = 0;
	/** Seconds on foot so far. */
	double Walked = 0;

	double T() const { return bStopping ? (bEntering ? 0 : 1) : bEntering ? Elapsed : 1 - Elapsed; }
	bool DoorClear(int32 At, bool bCountPeople, double Slack) const;
	bool Route(int32 At, TArray<FVector>& Out, double& Length, int32& Kind) const;
	/** This way leads nowhere. Take another one, or in the end the seat itself. */
	EStep Otherwise(const TCHAR* Why);
	bool PathFree(const FVector& From, const FVector& To) const;
	FTransform World(double X, double Y, double Z, double Yaw) const;
	FTransform Through(double At) const;
	FVector StandAt(int32 At) const;
	double GroundUnder(const FVector& Local) const;
};
