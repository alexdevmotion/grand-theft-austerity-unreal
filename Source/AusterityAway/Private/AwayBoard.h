#pragma once

#include "CoreMinimal.h"

/** A strip at the top of the screen for whatever the player is doing here: a ride, a race, a match. Empty Title hides it. */
struct FAwayBoard
{
	FString Badge;
	FLinearColor Colour = FLinearColor(0.004f, 0.07f, 0.24f);
	FString Over, Title, Value, Hint;
	/** Two short lines on the right, such as the boards of both tracks. */
	FString Right, RightUnder;
	/** Stops along a line, with where we are between them. */
	TArray<FString> Stops;
	float At = -1;
	/** 0 to 1, or negative for none. */
	float Progress = -1;
	/** Seconds to a start, 0 on "Start", negative otherwise. */
	int32 Count = -1;
	/** What the co-driver reads next: `straight` `right` `tight` `hairpin`, to the left or not, and how far. */
	FString Bend, Said, English;
	bool bLeft = false;
	int32 Metres = 0;

	bool operator==(const FAwayBoard&) const = default;
};

/** Something is coming. Degrees to the right of the view, 0 to 1 for how near, and whether it runs. */
struct FAwayThreat
{
	float Angle = 0, Near = 0;
	bool bCharging = false;
};

namespace AwayBoard
{
	void Threats(const UObject* Context, const TArray<FAwayThreat>& Next);
	/** Each owner has its own strip. The last one with a title is seen. */
	void Show(const UObject* Owner, const FAwayBoard& Board);
	void Hide(const UObject* Owner);
	void Close(const UWorld* World);
}
