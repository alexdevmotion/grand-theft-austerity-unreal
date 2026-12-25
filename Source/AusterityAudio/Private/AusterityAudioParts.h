#pragma once

#include "AusterityPlaces.h"
#include "AusterityRadio.h"
#include "AusterityRig.h"
#include "AusteritySpeech.h"
#include "AusterityStreet.h"

struct FAusterityAudioParts
{
	FAusterityRig Rig;
	FAusteritySpeech Speech{ Rig };
	FAusterityRadio Radio{ Rig };
	FAusterityPlaces Places{ Rig };
	FAusterityStreet Street{ Rig };

	/** Impatient drivers lean on it: a second blast after the first. */
	struct FHorn
	{
		TWeakObjectPtr<AActor> Car;
		int32 Style;
		FVector At;
		double When;
	};
	TArray<FHorn> LongHorns;
	double PartyUntil = 0, DoorAt = -100;
	double LastDispatch = -100, LastHit = -100, LastSplash = -100;
	float LastForce = 0;

	FAusterityAudioParts() { Rig.Speech = &Speech; }

	void Dispatch(FName What);
	void Impact(FName Event, FName Id, double Speed, const FVector& At, AActor* With);
};
