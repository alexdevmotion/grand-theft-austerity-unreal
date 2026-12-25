#pragma once

#include "AusterityEars.h"
#include "AusteritySoundBook.h"
#include "AusterityState.h"
#include "AusterityTriggers.h"
#include "AusterityVoices.h"
#include "CoreMinimal.h"

struct FAusteritySpeech;

/** What every part of the sound shares. */
struct FAusterityRig
{
	UWorld* World = nullptr;
	UAusterityMix* Mix = nullptr;
	UAusteritySoundBook* Book = nullptr;
	UAusterityState* State = nullptr;
	FAusterityTriggers Triggers;
	FAusterityEars Ears;
	FAusterityVoices Voices;
	FAusteritySpeech* Speech = nullptr;
	/** The campaign stage from `story.stage`. */
	FName Stage;

	/** Until then music, loudspeakers and gossip leave the street to the car, the pipes and the windows. */
	double HushUntil = 0;

	double Now() const { return Voices.Now(); }
	bool Hushed() const { return Now() < HushUntil; }
	int32 Stars() const { return State ? State->Stars() : 0; }
	bool Searching() const { return State && State->IsSearching(); }
	/** Pursuit that music and radio should feel: a search is two stars calmer. */
	int32 Heat() const { return Searching() ? FMath::Max(0, Stars() - 2) : Stars(); }

	/** Plays the row for an event. Returns the first voice. */
	int32 Fire(FName Event, FName Id, double Value, const FVector& At, AActor* With, bool bPlaced, bool bUi = false, float Boost = 1);
	/** Ask the whole game for a line, so that the subtitles show it too. */
	void Say(FName Cue, const TCHAR* Speaker, int32 Priority, AActor* From = nullptr);
	/** Subtitles for words inside a longer recording. `Last` remembers the one on screen. True when a new one starts. */
	bool Sing(FName Cue, float Head, int32& Last, const TCHAR* Speaker);
};
