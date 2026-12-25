#pragma once

#include <array>
#include <functional>

#include "StreetMap.h"

namespace Streets
{
	enum class Kind : uint8_t { Car, Truck, Bus, Tram };

	/** What a registration looks like to the road. Read from Data/streets/traffic.json. */
	struct Shape
	{
		int style = 0;
		Kind kind = Kind::Car;
		double length = 4.34, width = 1.71, height = 1.45, base = 2.52;
		/** Accelerating pull of an ordinary driver, m/s2, and the car's own top speed. */
		double pull = 2.0, top = 36;
		/** Share of the traffic in the current period and district. */
		double weight = 1;
	};

	Shape tramShape();
	Shape busShape();

	/** Anything on the road that this class does not drive: people, the player, patrols, wrecks. */
	struct Obstacle
	{
		int id = 0;
		Box box;
		Vec velocity;
		bool person = false;
		/** Nobody is going to move it. Drive around instead of queueing. */
		bool parked = false;
	};

	struct Siren
	{
		Pose pose;
		double speed = 0;
	};

	enum class Sound : uint8_t { Horn, LongHorn, Brakes, Bell, Shout };

	struct Agent
	{
		static constexpr int Ahead = 6;

		bool active = false;
		/** Changes each time the slot is filled, so the picture can follow. */
		uint32_t serial = 0;
		Shape shape;
		uint32_t paint = 0;

		// Temperament.
		double pace = 1, headway = 1.3, patience = 1;

		/** Centre of the vehicle along its link, m, and speed, m/s. */
		int link = -1;
		double s = 0, v = 0, a = 0;
		/** Metres to the right of the lane, now and wanted. */
		double off = 0, goal = 0, drift = 0;
		/** Lane being left during a change. */
		int shadow = -1;
		std::array<int, Ahead> plan{};
		int planned = 0;
		/** The turn this vehicle may enter, or -1. */
		int grant = -1;
		double arrived = 0, waited = 0;
		/** The far side of the junction is full. */
		bool noRoom = false;

		// The chassis. The rear axle trails the front one, so long vehicles cut in like real ones.
		Vec front, rear;
		Pose pose;
		double wheel = 0;
		bool braking = false;
		/** -1 left, 1 right. */
		int indicator = 0;

		double blocked = 0, honked = 0, anger = 0, swerve = 0, dwell = 0, standing = 0;
		int nextStop = -1;
		/** The stop a bus is on its way to, in StreetMap::busStops. */
		int target = -1;
		/** Passing a parked car through the other lane until this distance along the link. */
		double passUntil = -1;
		double laneWait = 0;

		/** The engine moves this one. The rules only steer it. */
		bool body = false;
		Pose bodyPose;
		double bodySpeed = 0;
		/** Where to aim the bonnet, how fast to go there and how hard to push. */
		Vec aim;
		double wish = 0;

		/** Has crashed or lost its driver. */
		bool dead = false;
		/** Held still on purpose: a stop, an open door, an accident being argued about. */
		bool held = false;
		/** The Miliția on their rounds, in the traffic and by its rules. */
		bool patrol = false;
		bool redCounted = false;

		double nose() const { return shape.length * 0.5; }
		Box box() const { return { pose.at, pose.yaw, shape.length, shape.width }; }
	};

	struct TrafficStats
	{
		int redLights = 0, collisions = 0, recycled = 0, horns = 0, laneChanges = 0, passes = 0, tramCalls = 0, busCalls = 0;
		double metres = 0, longestWait = 0, agentSeconds = 0, speedSum = 0;
	};

	class Traffic
	{
	public:
		explicit Traffic(const StreetMap& streets) : map(streets) {}

		const StreetMap& map;
		std::vector<Agent> agents;
		std::vector<Obstacle> obstacles;
		std::vector<Siren> sirens;
		std::vector<Shape> fleet;
		/** Metres around the focus that are populated, and how many vehicles to keep there. */
		double radius = 330;
		int population = 120;
		int trams = 2;
		int buses = 0;
		Vec focus;
		double time = 0;
		/** 0 dry to 1 heavy rain: longer gaps and gentler braking. */
		double rain = 0;
		/** The power is out: dead lights, stopped trams. */
		bool blackout = false;
		TrafficStats stats;
		Random random;

		/** True when a car may appear or vanish there without being seen. */
		std::function<bool(const Vec&, double)> hidden;
		std::function<void(const Agent&, Sound)> onSound;
		std::function<void(const Agent&, const Agent&)> onCollision;
		/** Extra weight for a link, by district. 1 when unset. */
		std::function<double(const Link&)> density;

		void reset(int slots);
		/** Fill the streets at once, before anyone is looking. */
		void fill();
		void step(double dt);

		/** Put one vehicle in a lane. Returns the slot, or -1. */
		int add(const Shape& shape, int link, double s, double v);
		void remove(int index);
		/** Follow an engine-driven chassis from now on, or take it back. */
		void setBody(int index, bool on);
		void clearRoad(const Vec& p, double range);
		/** Metres of free lane around a spot. */
		bool roomAt(int link, double s, double length, double margin, int except = -1) const;

	private:
		struct Entry
		{
			int agent;
			double s;
		};
		struct Lead
		{
			double gap = Far;
			double speed = 0;
			bool parked = false;
			bool person = false;
			bool player = false;
			bool bus = false;
			double side = 0, half = 0, length = 0;
		};

		std::vector<std::vector<Entry>> on;
		std::vector<int> touched;
		std::vector<std::vector<int>> holders;
		std::vector<int> scratch;
		double spawnWait = 0;
		uint32_t serials = 0;

		void index();
		void enter(int link, int agent, double s);
		void extendPlan(Agent& a);
		int chooseTurn(const Agent& a, int lane);
		void think(int i, double dt);
		void move(int i, double dt);
		void place(Agent& a, bool fresh);
		void report(Agent& a, Sound sound);

		Lead leader(int i, double look) const;
		Lead obstruction(const Agent& a, double look) const;
		double curveSpeed(const Agent& a, double look, double braking) const;
		bool mayEnter(int i, int turn, double toLine);
		bool stopLight(const Link& turn) const;
		bool sirenCrossing(const Agent& a, const Node& node) const;
		void release(int i);
		bool changeLane(int i, int lane, bool pushy);
		bool passThrough(int i, const Lead& lead);
		double clearTime(const Agent& a, double metres) const;

		bool spawnOne(bool initial, const Shape* only = nullptr);
		void spawnTrams();
		void spawnBus(bool initial);
		/** The next stop of a bus: along its line when it has just called somewhere. */
		void sendBus(Agent& a);
		double callAt(Agent& a, const Stop& stop, int index, double want, double dwell);
		void retire(double dt);
		void countCollisions();
		double collisionWait = 0;
		std::vector<std::pair<uint32_t, uint32_t>> touching;
	};
}
