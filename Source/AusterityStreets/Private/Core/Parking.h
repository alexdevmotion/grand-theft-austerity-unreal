#pragma once

#include "Fleet.h"
#include "Walls.h"

namespace Streets
{
	/** A car left at the kerb. Two wheels on the pavement where the street is narrow, as everybody does. */
	struct Parked
	{
		Pose pose;
		/** Leans away from the pavement, radians. */
		double lean = 0;
		Shape shape;
		uint32_t paint = 0;
		/** Driven off. */
		bool gone = false;
		/** Standing in the road after an accident. */
		bool wreck = false;
		/** Which end was hit: -1 the boot, 1 the bonnet. */
		int dent = 0;
	};

	class Parking
	{
	public:
		std::vector<Parked> cars;
		struct Spot
		{
			Vec at;
			double radius = 0;
		};
		/** Lamp posts, trees and whatever else stands on the pavement. */
		std::vector<Spot> posts;
		/** Doors, stops and mission places that nobody blocks. */
		std::vector<Spot> clearings;

		/** Reads both from Data/world: anchors, transit, landmarks, props and lamps. */
		void mind(const Json& anchors, const Json& transit, const Json& landmarks, const Json& props, const Json& lamps);
		void lay(const StreetMap& map, const Walls& walls, const std::vector<Shape>& fleet, uint32_t seed);
		/** One more car. Returns its index. */
		int add(const Parked& car);
		/** Indices of the cars within a distance. */
		void near(const Vec& p, double range, std::vector<int>& out) const;

	private:
		static constexpr double Cell = 60;
		std::unordered_map<int64_t, std::vector<int>> cells;
		static int64_t key(double x, double y) { return (static_cast<int64_t>(std::floor(x / Cell)) << 32) ^ static_cast<uint32_t>(static_cast<int>(std::floor(y / Cell))); }
	};
}
