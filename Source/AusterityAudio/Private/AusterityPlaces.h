#pragma once

#include "CoreMinimal.h"

struct FAusterityBed;
struct FAusterityRig;

/** Places that hum, talk and tick: markets, the mill, gulls, belfries, the riser in Scara B. */
struct FAusterityPlaces
{
	explicit FAusterityPlaces(FAusterityRig& InRig) : Rig(InRig) {}

	/** Data/audio/places.json, exported from the original's coordinates. */
	void Load();
	/** An actor tagged `Audio:<bed>`. */
	void Watch(AActor* Actor);
	void Add(FName Bed, const FVector& At, AActor* Actor = nullptr);
	void Tick(float Dt);
	void Close();

	/** The water comes back, floor by floor. */
	void Climb(const FVector& Bottom, float Seconds);
	bool Climbing() const { return ClimbFloor >= 0; }
	int32 Floors() const { return ClimbFloor; }
	/** Music from a kiosk or a carousel here, 0 to 1. */
	float Music = 0;
	/** A name from docs, or none: "Obor", "Cotroceni". */
	static FString District(const FVector& At);
	/** The house reacts to a bell or a good punch. */
	void Applause(bool bBell);
	void Circus(bool bOn);
	/** The ride between two stations, while the screen is dark. */
	void Metro(bool bAboard);
	void Television(bool bOn);
	/** What the old radio at home plays, or none. */
	void Wireless(FName Song);
	void Blackout(bool bOut) { bBlackout = bOut; }
	/** The dance at the disco plays the song itself, in step with the arrows. */
	void Dance(bool bOn) { bDance = bOn; }
	int32 Num() const { return Beds.Num(); }
	int32 Humming() const;

private:
	static constexpr int32 TopFloor = 4;

	struct FPlace
	{
		const FAusterityBed* Bed = nullptr;
		FName Name;
		FVector At = FVector::ZeroVector;
		TWeakObjectPtr<AActor> Actor;
		bool bActor = false;
		int32 Voice = 0;
		TArray<double> Next;
		int32 Turn = 0;
		int32 Verse = -1;
	};
	struct FTalk
	{
		FString Who;
		FVector At;
		TArray<FName> Lines;
		int32 Next = 0;
	};
	FAusterityRig& Rig;
	TArray<FPlace> Beds;
	TArray<FTalk> Talks;
	int32 Near = -1;
	double NextWord = 0, NextRoar = 0;

	int32 ClimbFloor = -1;
	FVector ClimbFrom = FVector::ZeroVector;
	float ClimbStep = 2, ClimbTime = 0;
	int32 Column = 0, Sink = 0;

	bool bTelevision = false, bBlackout = false, bCircus = false, bDance = false;
	int32 Item = 0, Gloria = 0;
	double NextItem = 0;
	FName Tuned;
	TArray<int32> Aboard;
	float RideTime = -1;

	void Talk();
	void Water(float Dt);
	void Home();
	void Ride(float Dt);
	/** Where a bed stands, or the listener if there is none. */
	FVector Where(FName Bed) const;
};
