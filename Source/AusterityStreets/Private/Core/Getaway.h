#pragma once

#include "Militia.h"

namespace Streets
{
	/** A scripted driver who runs from the Miliția, for the automated chases. Knows the roads and the car, nothing else. */
	class Getaway
	{
	public:
		double grip = 7, braking = 5, top = 38;
		/** Off after this many seconds: stops at the kerb and waits. */
		double giveUp = Far;
		/** Keep inside this square, m from the origin. */
		double bounds = 420;
		Random random;

		// Orders for a Wheelman.
		Vec aim;
		double wish = 0, push = 0;

		void begin(const StreetMap& map, const Pose& at);
		void think(const StreetMap& map, const Militia& militia, const Pose& at, double v, double length, double width, double dt);

	private:
		Route route;
		double lane = 0, time = 0;
		struct Threat
		{
			double gap, side, half, speed;
		};
		std::vector<Threat> threats;
	};
}
