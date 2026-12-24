#pragma once

#include "Core/Fleet.h"
#include "Core/Traffic.h"
#include "CoreMinimal.h"
#include "StreetCar.h"

class AAusterityStreetsView;
class UWorld;

/** A lane slot with a real car standing in for it. */
struct FStreetBody
{
	FStreetCar Car;
	uint32 Serial = 0;
	bool bManned = true;
};

/** The running city. Owned by UAusterityStreets. */
struct FStreets
{
	explicit FStreets(UWorld* InWorld) : World(InWorld), Traffic(Map) {}

	UWorld* World;
	Streets::StreetMap Map;
	Streets::Traffic Traffic;
	Streets::Json FleetData;
	TWeakObjectPtr<AAusterityStreetsView> View;
	TMap<int32, FStreetBody> Bodies;
	Streets::District District = Streets::District::City;
	int32 Year = 2039;
	bool bTraffic = true;
	/** Most cars with real physics at once, and where they take over from the instances. */
	int32 MaxBodies = 12;
	double BodyRange = 50, BodyRelease = 78;

	bool Load();
	void Tick(float Dt);
	void Clear();
	void SetFleet();

	/** The car the player drives, or the player on foot. */
	AActor* PlayerActor() const;
	bool IsHidden(const Streets::Vec& Where, double Height) const;
	const Streets::Shape* ShapeOf(int32 Style) const;

private:
	struct FOther
	{
		TWeakObjectPtr<AActor> Actor;
		bool bPerson = false;
	};
	TArray<FOther> Others;
	double NextSurvey = 0;
	bool bFilled = false;
	std::vector<Streets::Shape> Everything;
	FVector Eye = FVector::ZeroVector;
	FVector Look = FVector::ForwardVector;
	double ViewCosine = 0.5;
	bool bHasEye = false;

	void Survey();
	void See();
	void CollectObstacles(const AActor* Player);
	void SwapBodies();
	void DriveBodies();
	void Release(int32 Slot, bool bKeepCar);
};
