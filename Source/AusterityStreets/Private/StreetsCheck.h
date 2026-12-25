#pragma once

#include "Core/Getaway.h"
#include "CoreMinimal.h"
#include "StreetCar.h"
#include "TakeCheck.h"
#include "Templates/PimplPtr.h"

struct FStreets;
class ACameraActor;

/**
 * Scripted runs from the command line, for automated looks and measurements:
 *   -StreetsCam=x,y,z,yaw,pitch     a fixed camera, metres and degrees
 *   -StreetsShots=5,10,20           screenshots at these seconds into Saved/Streets
 *   -StreetsChase=style,stars[,s]   a scripted driver runs from the Miliția and gives up after s seconds
 *   -StreetsSuite=7:3,9:5:12        several of those, one after another
 *   -StreetsTake=car,patrol,van     somebody on foot takes one of each, with its driver still inside
 *   -StreetsAt=x,y,yaw              where that starts
 *   -StreetsPeriod=1989             the other year
 *   -StreetsBlackout                the power is out from the start
 *   -StreetsQuit=25                 leave after this long, or 4 s after the chase is decided
 * Taking comes first, then the chases, then the city is left to itself until it is time to go.
 */
class FStreetsCheck
{
public:
	/** Null without any of the options. */
	static TPimplPtr<FStreetsCheck> FromCommandLine(UWorld& World);
	void Tick(FStreets& Streets, double Dt, double StreetsMs);

private:
	TWeakObjectPtr<UWorld> World;
	TWeakObjectPtr<ACameraActor> Camera;
	TArray<double> Shots;
	double Quit = 0, Time = 0, Report = 5;
	double Sum = 0, Worst = 0, PatrolSum = 0;
	int32 Frames = 0, Taken = 0;
	double FrameSum = 0;
	int32 Year = 0;
	bool bBlackout = false;

	// The chase.
	TArray<double> Chase, At;
	FStreetCar Car;
	Streets::Getaway Driver;
	FString Trace, Soak = TEXT("time,streets_ms,worst_ms,patrols_ms,frame_ms,vehicles,near,real,parked_real,km,red_lights,collisions,stuck,longest_wait,trouble,blackout\n");
	TArray<TArray<double>> Queue;
	TPimplPtr<FTakeCheck> Take;
	bool bLitShot = false, bBlockShot = false;
	double LitAt = -1;
	double Begun = 2.5, NextNote = 0;
	double NextRow = 0, Started = -1, Decided = -1, Travelled = 0, Nearest = 1e9;
	int32 Peak = 0;
	FVector CameraAt = FVector::ZeroVector;

	void RunChase(FStreets& Streets, double Dt);
	void Begin(FStreets& Streets);
	void Fresh(FStreets& Streets);
	void Finish(FStreets& Streets, const TCHAR* Outcome);
	void Picture(const TCHAR* Name) const;
};
