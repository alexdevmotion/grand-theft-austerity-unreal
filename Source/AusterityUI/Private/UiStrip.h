#pragma once

#include "AusterityEvents.h"
#include "UiPainter.h"

class UUiStage;

/**
 * Whatever is being ridden, raced or played away from the city's streets: the line of Magistrala II, the A.C.R. chronometer with the
 * co-driver's next bend, the cable car, the score on the sand. Also which way the bears are. The event `strip` carries the words.
 */
class FUiStrip
{
public:
	void Attach(const TSharedRef<class FUiHud>& Hud, UUiStage* InStage);
	void Tick(float Seconds);
	/** `Slip` is what the objective takes in the top left corner. */
	void Paint(FUi& Ui, float Edge, const FBox2f& Slip);
	/** Lower edge of the plate, 0 when there is none. */
	float Bottom() const { return Under; }

	struct FBoard
	{
		FName Owner;
		FString Badge, Over, Title, Value, Right, RightUnder, Hint;
		FLinearColor Tone = Ink(0x0f2a56);
		TArray<FString> Stops;
		/** Between the stops, and along the way from 0 to 1. Below zero when there is none. */
		float At = -1, Progress = -1;
		/** Seconds to the start, 0 on "Start", below zero otherwise. */
		int32 Count = -1;
		/** `straight` `right` `tight` `hairpin`, or `None`. */
		FName Bend;
		bool bLeft = false;
		float Metres = 0;
		FString Said, English;
		float Age = 0, BendAge = 0, CountAge = 0;
	};
	TArray<FBoard> Boards;
	static FBoard Read(const FString& Json);

	struct FThreat
	{
		/** Degrees right of the view, and 0 to 1 for how near. */
		float Angle = 0, Near = 0;
		bool bRuns = false;
	};
	TArray<FThreat> Threats;

private:
	UUiStage* Stage = nullptr;
	float Under = 0;

	void PaintPlate(FUi& Ui, const FBoard& Now, float Edge, const FBox2f& Slip);
	void PaintBend(FUi& Ui, const FBoard& Now) const;
	void PaintCount(FUi& Ui, const FBoard& Now) const;
	void PaintThreats(FUi& Ui) const;
};
