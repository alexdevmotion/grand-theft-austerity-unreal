#pragma once

#include "Core/Parking.h"
#include "CoreMinimal.h"
#include "StreetCar.h"

struct FStreets;
class UWorld;

/** The cars parked along the streets: drawn from afar, real within reach, and gone for good once somebody drives one away. */
class FKerb
{
public:
	FKerb(UWorld* InWorld, FStreets& InStreets) : World(InWorld), Streets(InStreets) {}
	~FKerb();

	Streets::Parking Lot;
	/** Parked cars to draw, by index in Lot.cars. */
	std::vector<int> Shown;
	/** Counts up when `Shown` or a car in it changes. */
	uint32 Version = 1;

	void Load(uint32 Seed);
	void Tick();
	void Clear();
	bool Owns(const AActor* Actor) const;
	/** The lot changed: look again. */
	void Refresh() { Gathered = { 1e9, 1e9, 0 }; }
	/** A car the player has taken. It stays wherever they leave it while anybody could notice. */
	void Adopt(AActor* Car) { Abandoned.AddUnique(Car); }
	int32 RealCars() const { return Real.Num(); }

private:
	struct FReal
	{
		TWeakObjectPtr<APawn> Actor;
		FVector Left = FVector::ZeroVector;
	};
	UWorld* World;
	FStreets& Streets;
	TMap<int32, FReal> Real;
	TArray<TWeakObjectPtr<AActor>> Abandoned;
	Streets::Vec Gathered{ 1e9, 1e9, 0 };
	double Next = 0;
};
