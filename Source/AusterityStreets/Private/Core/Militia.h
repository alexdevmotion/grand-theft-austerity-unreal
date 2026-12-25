#pragma once

#include <array>
#include <functional>

#include "Route.h"
#include "Walls.h"
#include "austerity_sim.h"

namespace Streets
{
	enum class Unit : uint8_t { Officer, Cruiser, Van };
	enum class Duty : uint8_t
	{
		/** Not on the street. */
		None,
		/** Parked and watching, until somebody is wanted. */
		Watch,
		/** Walking the pavement in a pair. */
		Beat,
		Chase,
		/** Across the road. */
		Block,
		/** Driving or walking off after the chase. */
		Leave
	};

	struct Suspect
	{
		Pose pose;
		Vec velocity;
		bool driving = false;
		double length = 0.5, width = 0.5;
		/** Indoors, on another floor, in a panel or a cutscene. */
		bool sheltered = false;
		/** Getting in or out of a car. */
		bool transfer = false;
		bool dodging = false;
		uint32_t stage = AUS_STAGE_FREE;

		double speed() const { return std::sqrt(velocity.x * velocity.x + velocity.y * velocity.y); }
	};

	/** Something solid or somebody in the way. */
	struct Bystander
	{
		Box box;
		Vec velocity;
		bool person = false;
	};

	struct Patrol
	{
		Unit kind = Unit::Officer;
		Duty duty = Duty::None;
		/** Hurt, wrecked or stolen. The slot stays empty until this pursuit is over. */
		bool lost = false;
		uint32_t serial = 0;
		double length = 4.34, width = 1.71, base = 2.44;

		Pose pose;
		Vec velocity;
		/** Along the nose. */
		double speed = 0;

		// Orders for whatever moves this unit.
		Vec aim;
		double wish = 0, push = 0;
		/** Back away for this long, s. Set for one step. */
		double back = 0;
		bool siren = false;
		/** Turn on the spot to face this way. Officers only. */
		double face = 0;

		bool sees = false;
		double pressure = 0;
		Route route;
		double routeAge = 0, planned = 0;
		/** Lateral place on the road, m to the right of the line. */
		double lane = 0, laneAge = 0;
		/** Seconds left of dropping back after a hit. */
		double regroup = 0;
		double stuck = 0, stay = 0, gone = 0;
		Vec mark;
		double markYaw = 0;
		bool arrived = false;
		/** 0 to 1 while an officer swings. */
		double swing = 0, stun = 0, rest = 0;
		double walk = 0;

		bool out() const { return duty != Duty::None; }
		bool motor() const { return kind != Unit::Officer; }
		Box box() const { return { pose.at, pose.yaw, length, width }; }
	};

	struct Roadblock
	{
		bool up = false;
		Pose at;
		/** The open side: -1 left, 1 right of the way the suspect is going. */
		int side = 1;
		double half = 6;
		bool hit = false;
		int cars[2] = { -1, -1 };
	};

	struct Helicopter
	{
		bool up = false;
		Pose pose;
		Vec velocity;
		double bank = 0, pitch = 0;
		/** Centre of the light on the ground, and whether it is on the suspect. */
		Vec light;
		bool lit = false;
		double leaving = 0;
	};

	struct MilitiaStats
	{
		int deployed = 0, hits = 0, blocks = 0, shots = 0, arrests = 0, sightings = 0, reversals = 0;
		double chased = 0, lost = 0;
	};

	/**
	 * The Miliția's side of a chase. Stars, searches, arrests, roadblock timing and pistols are the Blood rules.
	 * This class puts units on the street and tells each one where to go.
	 */
	class Militia
	{
	public:
		static constexpr int Officers = 4, Vans = 3, Cruisers = 4;
		static constexpr int FirstVan = Officers, FirstCruiser = Officers + Vans, Count = Officers + Vans + Cruisers;

		Militia(const StreetMap& streets, const Walls& city);

		const StreetMap& map;
		const Walls& walls;
		AusPursuitState rules;
		AusFireState gun;
		AusPatrolPlan plan;
		std::array<Patrol, Count> units;
		Suspect suspect;
		std::vector<Bystander> others;
		Roadblock block;
		Helicopter air;
		MilitiaStats stats;
		Random random;
		double time = 0;
		/** Dampens grip and speed in rain, 0 to 1. */
		double rain = 0;

		/** True when a unit may appear there without being seen. */
		std::function<bool(const Vec&, double)> hidden;
		/** What the rules report, in order. */
		std::function<void(const AusEvent&)> onEvent;
		/** An officer's blow lands. */
		std::function<void(int unit, double damage)> onBlow;

		/** Advance by a fixed 1/60 s. The caller has updated suspect, others and the pose of every unit that is out. */
		void step(double dt);

		void setStars(int stars);
		void offence(uint32_t crime);
		void calm(double seconds);
		/** After AUS_EV_ARREST has been dealt with. Units withdraw. */
		void detained();
		/** Five cars right behind the suspect, for the start of the big chases. */
		void lineup();
		/** The same, and they wait with their engines running until the suspect moves. */
		void grid();
		bool waiting() const { return onGrid; }
		/** A parked patrol car that joins the first chase near it. */
		void watch(const Pose& at, int unit = FirstCruiser);
		void lose(int unit);
		/** A patrol car that was driving round in the traffic joins in. Returns its unit, or -1. */
		int join(const Pose& at, double speed);
		/** An officer who was already there: thrown out of a stolen patrol car. */
		void stand(int unit, const Pose& at, double stunned);
		void dismiss();
		/** A unit and the suspect's car touched at this closing speed. */
		void bumped(int unit, double severity);
		int out(Unit kind) const;
		/** Where dispatch thinks the suspect is. */
		Vec report() const;
		bool searching() const { return rules.searching == 1; }
		/** Direction of an aimed pistol, radians, or the officer's facing. */
		double bearingOfAim = 0;
		int aiming() const { return gun.officer; }

	private:
		AusEvents events;
		double sightWait = 0, carWait = 0, footWait = 1.2, sector = 0;
		int sectorIndex = 0;
		bool seenNow = false;
		double witness = 0;
		double blockWait = 0;
		int blockNode = -1;
		bool onGrid = false;

		void drain();
		void look(double dt);
		void deploy(double dt);
		bool place(int unit);
		bool placeOfficer(int unit);
		void send(int unit, const Pose& at, double speed);
		void withdraw(int unit);
		void driveUnit(int unit, double dt);
		void walkUnit(int unit, double dt);
		void follow(Patrol& p, const Vec& to, double top, double dt);
		void chase(int unit, const Vec& to, double top, double dt);
		void formation(int unit, double top);
		double dodge(const Patrol& p, const Vec& from, double yaw, double look, double left, double right, double& free) const;
		int rank(int unit) const;
		void fire(double dt);
		int blockAhead(double lead, Pose& at) const;
		void setBlock(double lead);
		void fly(double dt);

		/** Where the pair is on its beat: a road, the pavement it is on and the way it is going. */
		struct Round
		{
			int edge = -1;
			double s = 0, side = 1, way = 1;
		};
		Round round;
		double beatWait = 4;
		Vec pavement(const Round& r, double ahead) const;
		void beat(double dt);
		void turnCorner();
	};
}
