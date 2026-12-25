#pragma once

#include "AusterityMix.h"
#include "CoreMinimal.h"

/** Where the player hears from, and what stands around them. */
struct FAusterityEars
{
	FVector At = FVector::ZeroVector;
	FVector Ahead = FVector::ForwardVector;
	FVector Right = FVector::RightVector;
	/** Centimetres per second. */
	FVector Velocity = FVector::ZeroVector;
	TWeakObjectPtr<AActor> Body;
	TWeakObjectPtr<AActor> Car;
	bool bDriving = false;
	/** At the wheel rather than behind the car. */
	bool bCockpit = false;
	bool bRoof = false;
	bool bIndoors = false;
	/** Highest frequency that reaches us from the street. */
	float Outside = 15500;
	FAusterityRoom Room;

	void Tick(UWorld& World, float Dt);
	/** `acoustics` and `pipes.floor` events win over what the probes find. */
	void Force(FName Kind, bool bEnter);
	/** 0 clear, 1 behind a wall. */
	float Blocked(UWorld& World, const FVector& Source, const AActor* Owner) const;
	double Metres(const FVector& Source) const { return FVector::Dist(Source, At) / 100; }

private:
	TArray<FName> Forced;
	FAusterityRoom Goal;
	float ProbeAt = 0;
	bool bPlaced = false;
	FName Probe(UWorld& World);
	FCollisionQueryParams Ignore(const AActor* Owner = nullptr) const;
};
