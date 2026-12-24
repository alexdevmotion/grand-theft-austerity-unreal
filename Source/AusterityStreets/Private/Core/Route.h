#pragma once

#include <functional>

#include "StreetMap.h"

namespace Streets
{
	/** A line to drive along, joined from lanes and turns, for anyone in a hurry. */
	struct Route
	{
		std::vector<int> links;
		Curve line;
		/** Sharpness of the bend at each point, 1/m. */
		std::vector<double> bend;
		/** Half the carriageway at each point, and where its centre lies to the left of the line. */
		std::vector<double> half, centre;
		/** Distance covered so far. */
		double s = 0;

		bool valid() const { return line.pts.size() > 1; }
		void clear() { links.clear(); line = {}; s = 0; }
		/** Follow the point that is nearest now. Returns metres off the line, to the right. */
		double follow(const Vec& p);
		/** Highest speed here if the car can pull `grip` m/s2 sideways and brake at `braking`. */
		double speed(double grip, double braking, double look) const;
		void room(double at, double& left, double& right) const;
	};

	/** Fastest way over the lanes. `turnRound` is the cost in metres of starting off in the other direction. Rails are not used. */
	bool plan(const StreetMap& map, const Pose& from, const Vec& to, double turnRound, Route& out);
	/** Keep going from a lane, choosing at each junction with `pick`, which gets the options and returns one. */
	void extend(const StreetMap& map, Route& route, double length, const std::function<int(const std::vector<int>&)>& pick);
	void begin(const StreetMap& map, Route& route, int link, double s);
}
