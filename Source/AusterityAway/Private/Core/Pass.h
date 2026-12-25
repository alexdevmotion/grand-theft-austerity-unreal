#pragma once

#include "Metro.h"

#include <cstdint>

/** The mountain without the engine: the road as a chain of points, the ground beside it, where the bears sleep and how they move their joints. What they do is the simulation's. */
namespace Away
{
	double Turn(double Radians);

	struct Terrace { std::string name; double x, z, yaw, y, w, d, s; };
	struct Spot { double s = 0, distance = 1e9; };

	class Mountain
	{
	public:
		/** Heights may be empty: then everything is flat and dry. */
		bool Load(const Json& Roads, const Json& Sheet, const std::string& Heights);
		static bool Contains(Point P);
		Spot Nearest(Point P) const;
		/** A point on the road, `side` metres right of the middle. Yaw as in the original. */
		Point On(double S, double Side = 0, double* Yaw = nullptr, double* Y = nullptr) const;
		double Height(double X, double Z) const { return Sample(X, Z, 0); }
		/** Below zero is dry. */
		double Water(double X, double Z) const { return Sample(X, Z, 1); }
		const Terrace* Find(const char* Name) const;
		/** The fenced yards at the gate and in the village, where bears do not come. */
		bool InHaven(Point P) const;
		bool InTunnel(Point P) const;

		double length = 0, half = 5.8, tunnelStart = 0, tunnelEnd = 0;
		struct Den { Point at; int id; double quiet = 0; };
		std::vector<Den> dens;
		std::vector<Terrace> terraces;

	private:
		struct Knot { double s, x, y, z, yaw; };
		std::vector<Knot> knots;
		std::vector<int16_t> field;
		double fieldX = 0, fieldZ = 0, step = 1;
		int wide = 0, deep = 0;
		double Sample(double X, double Z, int Layer) const;
	};

	/** How far a spray reaches and how wide, and what an arrow does. */
	struct Spray
	{
		static constexpr double Reach = 7.2, Spread = 0.46, Jet = 0.42, StunTime = 1.5;
		/** Whether a bear of this half width is in the mist after `age` seconds. */
		static bool Catches(Point Nozzle, double Yaw, double Age, Point Bear, double HalfWidth = 0.45);
	};

	/** Joint angles of the skinned bear, ported from the original's model. */
	struct Stance { double speed = 0, rear = 0, punch = 0, paw = 1, roar = 0, daze = 0, hurt = 0, fall = 0, browse = 1; };
	struct Bone { double x = 0, y = 0, z = 0, rx = 0, ry = 0, rz = 0, sx = 1, sy = 1, sz = 1; bool moved = false; };
	class Skeleton
	{
	public:
		enum { Pelvis, Chest, Neck, Head, Jaw, Teeth, EarL, EarR, EyeL, EyeR, ForeL, ForeLKnee, ForeLFoot, HindL, HindLKnee, HindLFoot, ForeR, ForeRKnee, ForeRFoot, HindR, HindRKnee, HindRFoot, Count };
		/** Relative to the parent. Rotations are XYZ Euler, as three.js applies them. */
		std::array<Bone, Count> bones;
		Skeleton();
		void Pose(double Time, double dt, const Stance& How, int Seed);

	private:
		double cycle = 0;
		void Plant(int First, bool bFront, double Y, double Z, double Toe);
	};
}
