#pragma once

#include "Parking.h"
#include "Traffic.h"

namespace Streets
{
	enum class Trouble : uint8_t { Crash, Queue };

	/** Something the city came up with by itself. It takes the kerb lane and leaves the other one open. */
	struct Incident
	{
		Trouble kind = Trouble::Crash;
		int link = -1;
		Pose at;
		double length = 0, left = 0;
		/** Indices into Parking::cars of the two that hit each other. */
		int cars[2] = { -1, -1 };
	};

	/** Accidents and queues on the road, and the help that keeps the story reachable through them. */
	class Incidents
	{
	public:
		Incidents(const StreetMap& streets, Traffic& cars, Parking& kerb) : map(streets), traffic(cars), parking(kerb) {}

		std::vector<Incident> active;
		/** Where the story wants the player next. */
		bool hasGoal = false;
		Vec goal;
		/** Shops people queue at. */
		std::vector<Vec> shops;
		std::function<bool(const Vec&, double)> hidden;
		std::function<void(const Incident&)> onStart, onEnd;
		Random random;
		/** Seconds until the city has its next idea. */
		double next = 70;
		/** Nothing new while the Miliția are busy. Old trouble stays. */
		bool quiet = false;

		void step(double dt);
		/** Look for a place now. False when none is safe to use. */
		bool start(Trouble kind);
		/** Ends everything, seen or not, for a story that needs the street. */
		void clear();

		/** The player is at the wheel. Drivers in their way pull over, and in the end the jam goes. Returns how stuck they are, 0 to 1. */
		double assist(double dt, const Pose& player, double speed, bool trying);
		int helped = 0, dissolved = 0;

		/** Every lane-by-lane way from one place to another with the closed lanes taken out. */
		bool reachable(const Vec& from, const Vec& to) const;

	private:
		const StreetMap& map;
		Traffic& traffic;
		Parking& parking;
		double stuck = 0;
		bool usable(int link, double s, double length) const;
		void end(size_t i);
	};
}
