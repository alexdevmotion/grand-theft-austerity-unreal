#pragma once

#include "CoreMinimal.h"
#include "Templates/PimplPtr.h"

struct FStreets;
class ACameraActor;

/**
 * Scripted runs from the command line, for automated looks and measurements:
 * -StreetsCam=x,y,z,yaw,pitch (metres, degrees) -StreetsShots=5,10,20 (seconds) -StreetsQuit=25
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
	double Sum = 0, Worst = 0;
	int32 Frames = 0, Taken = 0;
	double FrameSum = 0;
};
