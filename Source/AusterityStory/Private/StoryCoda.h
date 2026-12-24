#pragma once

#include "CoreMinimal.h"

/**
 * The end of the story: the player parks at Scara B and turns the key, the metal ticks, a window shouts that there is water,
 * and before he reaches the stairs another one shouts to close the tap. It happens once.
 */
class FStoryCoda
{
public:
	enum class EStep : uint8 { Waiting, Quiet, Called, Answered };
	enum class EBeat : uint8 { None, Parked, Water, Shut };

	struct FSeen
	{
		/** The pipes of Scara B are full. */
		bool bWater = false;
		bool bOnFoot = false;
		bool bEngineOn = false;
		double SpeedKmh = 0;
		/** Metres from the stairwell door. */
		double CarToDoor = 1e9;
		double PlayerToDoor = 1e9;
	};

	/** Near enough to be outside Scara B, still far enough for a walk. */
	static constexpr double Kerb = 60;
	/** Seconds of a cooling engine and nothing else. */
	static constexpr double Silence = 4.5;
	/** Nobody walks through the door without the first shout. */
	static constexpr double Doorstep = 15;
	static constexpr double Answer = 9;
	static constexpr double Threshold = 4;
	/** The first shout's own length, and the longest wait for the second. */
	static constexpr double Breath = 1.8;
	static constexpr double Patience = 7;

	EBeat Tick(double Seconds, const FSeen& Seen);
	bool IsDone() const { return Step == EStep::Answered; }
	EStep Now() const { return Step; }
	void Reset(bool bDone) { Step = bDone ? EStep::Answered : EStep::Waiting; Clock = 0; }

private:
	EStep Step = EStep::Waiting;
	double Clock = 0;
};
