#pragma once

#include "Geometry.h"
#include "Json.h"

namespace Streets
{
	enum class Turn : uint8_t { Straight, Left, Right, UTurn };
	enum class Light : uint8_t { None, Green, Amber, Red };

	/** Two paths through one junction that cannot be used at the same time. Distances are along each path. */
	struct Conflict
	{
		int other = -1;
		double enter = 0, exit = 0;
		double theirEnter = 0, theirExit = 0;
	};

	/** A lane between junctions, or the curve that joins two lanes. */
	struct Link
	{
		Curve curve;
		/** Fastest a relaxed driver takes each segment. */
		std::vector<double> comfortable;
		double slowest = Far;
		bool turn = false;
		/** Rails. Only trams use them. */
		bool tram = false;
		int cls = 0;
		double speed = 13.9;
		/** Lanes: junctions at either end. Turns: `end` is the junction, `from` and `to` are lanes. */
		int start = -1, end = -1;
		int from = -1, to = -1;
		Turn kind = Turn::Straight;
		/** Lane number from the centreline, and how many run this way. */
		int index = 0, count = 1;
		/** Neighbouring lanes in the same direction, or -1. */
		int inner = -1, outer = -1;
		/** The nearest oncoming lane, or -1. */
		int oncoming = -1;
		int edge = -1;
		double offset = 0;
		std::vector<int> next;
		std::vector<Conflict> conflicts;
		/** The approach runs north to south. */
		bool northSouth = false;
		/** Yields at a junction without lights to anyone with a lower number. */
		int rank = 0;
	};

	struct Node
	{
		Vec at;
		bool lights = false;
		double reach = 0;
		double phase = 0;
		std::vector<int> turns;
		std::vector<int> edges;
	};

	struct Edge
	{
		Curve curve;
		int a = -1, b = -1, cls = 0;
		double half = 6, speed = 13.9;
		bool tram = false;
	};

	struct RoadClass
	{
		std::string name;
		double half = 6;
		int rank = 0;
		/** Cars per kilometre of lane at density 1. */
		double density = 1;
	};

	struct Stop
	{
		int link = -1;
		double at = 0;
	};

	/** Where a line calls, and how far every lane and turn is from it, m. */
	struct BusStop
	{
		Stop stop;
		int line = 0;
		Vec at;
		std::vector<float> away;
	};

	class StreetMap
	{
	public:
		std::vector<Link> links;
		std::vector<Node> nodes;
		std::vector<Edge> edges;
		std::vector<RoadClass> classes;
		std::vector<Stop> tramStops;
		std::vector<BusStop> busStops;

		/** Reads Data/world/roads.json. Converts from the original's axes. */
		bool load(const Json& roads);
		/** Reads the bays of Data/world/transit.json. */
		void addBuses(const Json& transit);

		static Vec fromRef(double x, double y, double z) { return { -z, x, y }; }

		/** The original's 20 s cycle and offsets. Its amber lasted 1 s, too short to stop a heavy car in, so ours takes 2 s. */
		static constexpr double cycle = 20, green = 8;
		/** Lights are dead in a blackout and the junction falls back to give way. */
		Light light(int node, bool northSouth, double time) const;
		/** Seconds until this approach next turns green. */
		double untilGreen(int node, bool northSouth, double time) const;

		/** Lane or turn nearest a point and heading. Rails are ignored. Returns -1 when nothing is near. */
		int nearest(const Vec& p, double yaw, double reach, double* along = nullptr, double* side = nullptr) const;
		int nearestNode(const Vec& p) const;
		/** Nearest carriageway, its distance along the centreline and the signed offset to its right. */
		int nearestEdge(const Vec& p, double* along = nullptr, double* side = nullptr) const;
		/** Junctions from one to another, both included. Empty when there is no way through. */
		std::vector<int> route(int from, int to, int avoidEdge = -1) const;
		int edgeBetween(int a, int b) const;

		/** Links with a point inside a radius, for spawning. */
		void around(const Vec& p, double radius, std::vector<int>& out) const;

		bool blackout = false;

	private:
		void addTram(const Json& tram);
		void addConflicts();
		void grade(Link& link) const;
		void indexCells();
		static uint64_t cell(double x, double y);
		/** Links by 64 m cell. */
		std::vector<std::pair<uint64_t, int>> cells;
	};
}
