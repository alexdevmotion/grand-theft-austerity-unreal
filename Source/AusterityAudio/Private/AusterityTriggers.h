#pragma once

#include "CoreMinimal.h"

/** One recording in an answer to an event. */
struct FAusterityLayer
{
	TArray<FName> Cues;
	float Level = 1;
	float Pitch = 1, Spread = 0;
	float Delay = 0, Duration = 0;
	/** Only between these values of the event. */
	double Min = -MAX_dbl, Max = MAX_dbl;
	/** Louder with a harder hit, as the original does it. */
	bool bForce = false;
	/** Metres. */
	float Range = 60;
	/** Heard at the listener. */
	bool bFlat = false;

	FName Pick() const;
	float Vary() const;
};

/** A repeated sound inside a place: gulls, a cuckoo, a drip. */
struct FAusterityShot
{
	FAusterityLayer Sound;
	float Least = 5, Most = 10;
	bool bInOrder = false;
};

/** A place that hums. */
struct FAusterityBed
{
	FName Cue;
	float Level = 0.2f, Radius = 30, Pitch = 1;
	TArray<FAusterityShot> Shots;
	/** Opening hours, from and to. Always open if there are none. */
	TArray<FVector2f> Open;
	bool IsOpen(float Hour) const;
	float Reach() const;
};

struct FAusteritySong
{
	FString Title;
	FName Music, Link;
};

/** A few notes for a character's entrance. */
struct FAusterityMotif
{
	FName Instrument;
	float Root = 60;
	TArray<float> Notes;
	float Step = 0.1f;
};

/** Data/audio/triggers.json: what every event plays. */
struct FAusterityTriggers
{
	bool Load();
	/** Falls back to the row called `*`. */
	const TArray<FAusterityLayer>* Find(FName Event, FName Id) const;

	TMap<FName, TMap<FName, TArray<FAusterityLayer>>> Events;
	TMap<FName, FAusterityBed> Beds;
	TMap<FString, FAusterityMotif> Motifs;
	TArray<FAusteritySong> Songs;
	TArray<FName> Pirate;
};
