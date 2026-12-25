#pragma once

#include "Metro.h"

#include <cstdint>
#include <functional>

/** The mountain without the engine: the road as a chain of points, the ground beside it, and the bears that live there. */
namespace Away
{
	/** The original's -1 to 1 noise from two whole numbers. The same den always has the same bear. */
	double Hash(int X, int Z);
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

	enum class Mood { Roam, Warn, Charge, Flee };

	struct Bear
	{
		int slot = 0;
		bool active = false;
		/** Index in Mountain::dens, or -1. */
		int den = -1;
		Point at, goal;
		double yaw = 0, vx = 0, vz = 0;
		double health = 100, punch = 0, stunned = 0, fall = 0, reaction = 0, nextAttack = 0;
		Mood mood = Mood::Roam;
		double since = 0, until = 0;
		bool Dead() const { return health <= 0; }
	};

	/** Whom they are after. */
	struct Prey
	{
		Point at;
		bool driving = false;
		/** m/s */
		double speed = 0;
		/** Of the car. */
		double yaw = 0, width = 1.6, length = 4.3;
		bool heavy = false;
		/** Indoors, in a cable car, on a timed stage or just rescued. */
		bool excused = false;
		/** Feet above the ground. */
		double lift = 0;
	};

	struct Growl
	{
		enum Kind { Roar, Snarl, Swipe, Maul, Bodywork, Warned } kind;
		int bear;
		/** Damage for Maul and Bodywork. */
		double value = 0;
		Point at;
	};

	class Pack
	{
	public:
		static constexpr int Size = 36;
		static constexpr double StunTime = 1.5;
		explicit Pack(Mountain& Where);
		void Step(double dt, const Prey& Who);
		/** Back to the dens, and everybody forgets. */
		void Reset();
		/** He was knocked down. Give him room to get up. */
		void Rescue();
		/** A flare or a hard blow sends it home. */
		void Scare(int Which, double Seconds = 11);
		void Stun(int Which, double Seconds);
		/** True when it goes down. Pain gives it away and it turns on whoever did it. */
		bool Hurt(int Which, double Damage, double Vx, double Vz, double Seconds);
		int Hunting() const;
		int Awake() const;

		std::array<Bear, Size> bears;
		std::vector<Growl> sounds;
		double time = 0;

	private:
		Mountain& where;
		double nextStrike = 0, nextRoar = 0, nextSnarl = 0, nextDisplay = 0, nextProwl = 0, survey = 0;
		bool settled = false, warned = false;
		Point seen;
		void Set(Bear& B, Mood Next, double Seconds = 0);
		void Stream(const Prey& Who);
		void Browse(Bear& B, double dt);
		void Move(Bear& B, Point Goal, double Speed, double dt, bool bAway = false);
		void Face(Bear& B, Point At, double dt);
		void Seek(Bear& B, double Vx, double Vz, double Rate, double dt);
		void Apart(double dt);
		void Roar(const Bear& B);
		bool Passable(Point A, double Yaw) const;
	};

	/** How far a spray reaches and how wide, and what an arrow does. */
	struct Spray
	{
		static constexpr double Reach = 7.2, Spread = 0.46, Jet = 0.42;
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
