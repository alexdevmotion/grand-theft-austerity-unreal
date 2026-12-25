#pragma once

#include "Core/Fleet.h"
#include "Core/Traffic.h"
#include "Core/Walls.h"
#include "CoreMinimal.h"
#include "Kerb.h"
#include "StreetCar.h"

class AAusterityCoach;
class AAusterityStreetsView;
class FPatrols;
class FTrouble;
class UWorld;
struct FStreamableHandle;

/** A lane slot with a real car standing in for it. */
struct FStreetBody
{
	FStreetCar Car;
	uint32 Serial = 0;
};

/** The running city. Owned by UAusterityStreets. */
struct FAusterityEvent;

struct FStreets
{
	explicit FStreets(UWorld* InWorld);
	~FStreets();

	/** Obstacles from here on are the Miliția's. */
	static constexpr int32 PatrolIds = 1000;
	static Streets::Json ReadJson(const FString& Relative);

	UWorld* World;
	Streets::StreetMap Map;
	Streets::Walls Walls;
	Streets::Traffic Traffic;
	FKerb Kerb;
	Streets::Json FleetData;
	TWeakObjectPtr<AAusterityStreetsView> View;
	TMap<int32, FStreetBody> Bodies;
	/** Solid stand-ins for whatever is near without being a real car, by slot. */
	TMap<int32, TWeakObjectPtr<AAusterityCoach>> Coaches;
	TUniquePtr<FPatrols> Patrols;
	TUniquePtr<FTrouble> Trouble;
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
	/** 1989 has its own cars. */
	void SetYear(int32 NewYear);

	/** The car the player drives, or the player on foot. */
	AActor* PlayerActor() const;
	bool IsHidden(const Streets::Vec& Where, double Height) const;
	const Streets::Shape* ShapeOf(int32 Style) const;
	/** Take a car out of the traffic. Its body, if it has one, goes to the caller. */
	APawn* Enlist(int32 Slot);
	/** A car that belongs to the traffic and still has its driver. */
	bool IsTraffic(const AActor* Actor) const;

private:
	struct FOther
	{
		TWeakObjectPtr<AActor> Actor;
		bool bPerson = false;
	};
	TArray<FOther> Others;
	double NextSurvey = 0, NextHum = 0;
	/** Meshes of every car in the mix, so the first of a kind does not stop the game. */
	TSharedPtr<FStreamableHandle> Showroom;
	bool bFilled = false;
	uint32 Pictured = 0;
	std::vector<Streets::Shape> Everything;
	FVector Eye = FVector::ZeroVector;
	FVector Look = FVector::ForwardVector;
	double ViewCosine = 0.5;
	bool bHasEye = false;

	void Survey();
	void Fetch();
	/** The mix for the road the player is on: town, outskirts or mountains. */
	Streets::District DistrictHere() const;
	void See();
	void CollectObstacles(const AActor* Player);
	void SwapBodies();
	void DriveBodies(double Dt);
	void MoveCoaches();
	/** Trams and buses are drawn without an actor, so their sound needs to be told where they are. */
	void Hum();
	bool GiveBack(int32 Slot, FStreetBody& Body);
	void OnTakeover(const FAusterityEvent& Event);
	void OnDriverOut(const FAusterityEvent& Event);
	void OnSession(const FAusterityEvent& Event);
	void OnPower(const FAusterityEvent& Event);
	void Lose(int32 Slot);
};
