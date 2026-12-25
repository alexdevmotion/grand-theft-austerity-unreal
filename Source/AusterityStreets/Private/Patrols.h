#pragma once

#include "Core/Militia.h"
#include "CoreMinimal.h"
#include "StreetCar.h"

struct FAusterityEvent;
struct FStreets;
class AAusterityHelicopter;
class UAusterityState;

/** Puts the Miliția's units into the world, tells the rules what happens there and passes on what they decide. */
class FPatrols
{
public:
	FPatrols(UWorld* InWorld, FStreets& InStreets);
	~FPatrols();

	const Streets::Walls& Walls;
	Streets::Militia Force;

	bool Load();
	void Tick(double Dt, AActor* Player);
	void Clear();
	/** Add the units to what traffic has to mind, and their sirens. */
	void AddToTraffic();
	bool Owns(const AActor* Actor) const;
	/** Unit driven or walked by this actor, or -1. */
	int32 UnitOf(const AActor* Actor) const;
	APawn* CarOf(int32 Unit) const { return Bodies[Unit].Car.Actor.Get(); }
	int32 RunnerCount() const { return Runners.Num(); }

	/** Somebody's car was taken by the player: they get out, shout and run. */
	void Eject(const FTransform& Door, bool bOfficer, AActor* Body = nullptr);
	/** A patrol on watch 14 m along the road, with its crew in the car. */
	void Park(const Streets::Vec& Near, double Yaw, bool bVan);
	/** Somebody is opening the door of a patrol car. */
	void Yield(const AActor* Car, AActor* Taker);
	/** A patrol car whose driver is on the pavement now. */
	void Surrender(const AActor* Car, const FTransform& Door, AActor* Officer);
	void Offence(uint32 Crime, const FVector& Where, bool bNeedsWitness);

	double LastMs = 0;

private:
	struct FBody
	{
		FStreetCar Car;
		TWeakObjectPtr<AActor> Person;
		uint32 Serial = 0;
		float Life = 100;
		bool bSiren = false;
		bool bSwinging = false;
	};
	struct FRunner
	{
		TWeakObjectPtr<AActor> Actor;
		Streets::Vec At;
		double Yaw = 0, Left = 0, Stun = 0, Call = 0;
	};

	UWorld* World;
	FStreets& Streets;
	FBody Bodies[Streets::Militia::Count];
	/** Officers who are down, and cars that have been given up. They go when nobody looks. */
	TArray<TWeakObjectPtr<AActor>> Leftovers;
	TArray<FRunner> Runners;
	TWeakObjectPtr<AAusterityHelicopter> Machine;
	double Behind = 0, NextWatch = 0, NextRound = 0;
	int32 ShownStars = 0;
	bool bShownSearching = false;
	bool bStory = false;
	bool bAnswered = false;
	/** The garage's five-star chase begins with five cars waiting on the grid. */
	bool bGridRules = false, bGridDue = false;
	/** The car whose driver was pulled out last. Worth a medal once somebody sits in it. */
	TWeakObjectPtr<AActor> Prize;
	bool bPrizePatrol = false;
	FName Stage;
	double TransferLeft = 0;
	bool bWasDriving = false;
	FVector AimPoint = FVector::ZeroVector;

	UAusterityState* State() const;
	void ReadSuspect(AActor* Player, double Dt);
	void ReadOthers();
	void ReadUnits();
	void MoveUnits(double Dt);
	void DriveUnit(int32 Unit, double Dt);
	void WalkUnit(int32 Unit, double Dt);
	void MoveRunners(double Dt);
	/** Keep a patrol car in the traffic, and send it after the first star. */
	void Rounds();
	void Tidy();
	void Heard(const AusEvent& Event);
	void Shoot(int32 Officer, double Damage);
	void Say(const TCHAR* Cue, const TCHAR* Line) const;
	void Cue(const TCHAR* Id) const;
	void Arrest();
	void OnCalm(const FAusterityEvent& Event);
	void OnStage(const FAusterityEvent& Event);
	void OnEnter(const FAusterityEvent& Event);
	void OnSession(const FAusterityEvent& Event);
	void OnImpact(const FAusterityEvent& Event);
	void OnBreak(const FAusterityEvent& Event);
	void OnAction(const FAusterityEvent& Event);
	uint32 StageCode() const;
};
