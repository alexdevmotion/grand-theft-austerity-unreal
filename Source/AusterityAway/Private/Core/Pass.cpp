#include "Pass.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace Away
{
	namespace
	{
		constexpr double Pi = 3.14159265358979323846, Tau = 2 * Pi;
		constexpr double Wake = 172, Rest = 214;
		/** Just under a sprint. Jogging away is not enough. */
		constexpr double Gallop = 7.15;
		/** The swipe lands here in its animation. */
		constexpr double Contact = 0.46;
		/** They smell a walker from much farther off than they notice a car. */
		constexpr double Scent = 56, Earshot = 32, Patience = 15, Reach = 2.5, Stand = 1.95;
		constexpr int Party = 7;

		double Lerp(double a, double b, double t) { return a + (b - a) * t; }
		double Step(double v, double lo, double hi) { return Smooth(Clamp((v - lo) / (hi - lo), 0, 1)); }

		/** The nearest point of the bodywork, not the middle of a lorry. */
		Point Bodywork(const Prey& Car, Point From)
		{
			const double c = std::cos(Car.yaw), s = std::sin(Car.yaw), dx = From.x - Car.at.x, dz = From.z - Car.at.z;
			const double x = Clamp(dx * c - dz * s, -Car.width / 2, Car.width / 2), z = Clamp(dx * s + dz * c, -Car.length / 2, Car.length / 2);
			return {Car.at.x + x * c + z * s, Car.at.z - x * s + z * c};
		}

		double PadGap(Point P, const Terrace& T)
		{
			const double dx = P.x - T.x, dz = P.z - T.z, c = std::cos(T.yaw), s = std::sin(T.yaw), deep = -s * dx - c * dz;
			return std::max({std::fabs(dx * c - dz * s) - T.w / 2, -deep - 11.4, deep - T.d});
		}
	}

	double Hash(int X, int Z)
	{
		uint32_t k = uint32_t(X) * 11959u ^ uint32_t(Z) * 57859u;
		k = (k ^ (k >> 15)) * 0x2c1b3c6du;
		k = (k ^ (k >> 12)) * 0x297a2d39u;
		return double(k ^ (k >> 15)) / 2147483648.0 - 1;
	}

	double Turn(double Radians)
	{
		Radians = std::fmod(Radians + Pi, Tau);
		return Radians < 0 ? Radians + Pi : Radians - Pi;
	}

	// ---- The mountain ----

	bool Mountain::Load(const Json& Roads, const Json& Sheet, const std::string& Heights)
	{
		knots.clear();
		dens.clear();
		terraces.clear();
		const Json& Road = Roads["pass"];
		length = Road["length"].num();
		half = Road["half"].num(half);
		for (const Json& K : Road["knots"].items) knots.push_back({K["s"].num(), K["x"].num(), K["y"].num(), K["z"].num(), K["yaw"].num()});
		tunnelStart = Sheet["tunnel"]["start"].num();
		tunnelEnd = Sheet["tunnel"]["end"].num();
		for (const Json& D : Sheet["dens"].items) dens.push_back({{D.at(0).num(), D.at(1).num()}, D.at(2).integer()});
		for (const auto& T : Sheet["terraces"].fields)
			terraces.push_back({T.first, T.second["x"].num(), T.second["z"].num(), T.second["yaw"].num(), T.second["y"].num(), T.second["w"].num(), T.second["d"].num(), T.second["s"].num()});
		const Json& H = Sheet["heights"];
		fieldX = H["x"].num();
		fieldZ = H["z"].num();
		step = H["step"].num(1);
		wide = H["w"].integer();
		deep = H["d"].integer();
		field.clear();
		if (Heights.size() == size_t(wide) * size_t(deep) * 4)
		{
			field.resize(size_t(wide) * size_t(deep) * 2);
			std::memcpy(field.data(), Heights.data(), Heights.size());
		}
		return knots.size() > 2 && !dens.empty() && !terraces.empty();
	}

	bool Mountain::Contains(Point P)
	{
		return P.x < -480 && P.z < -480 && (P.x < -785 || P.z < -785 || (P.x < -607 && P.z < -607 && P.x + P.z < -1368));
	}

	double Mountain::Sample(double X, double Z, int Layer) const
	{
		if (field.empty()) return Layer ? -5 : 0;
		const double u = Clamp((X - fieldX) / step, 0, wide - 1.001), v = Clamp((Z - fieldZ) / step, 0, deep - 1.001);
		const int i = int(u), j = int(v);
		const auto At = [&](int a, int b) { return field[(size_t(b) * size_t(wide) + size_t(a)) * 2 + size_t(Layer)] / 10.0; };
		return Lerp(Lerp(At(i, j), At(i + 1, j), u - i), Lerp(At(i, j + 1), At(i + 1, j + 1), u - i), v - j);
	}

	Spot Mountain::Nearest(Point P) const
	{
		Spot best;
		for (size_t i = 0; i + 1 < knots.size(); i++)
		{
			const Knot &A = knots[i], &B = knots[i + 1];
			const double x = B.x - A.x, z = B.z - A.z, long2 = x * x + z * z;
			if (long2 < 1e-9) continue;
			// Twelve metres a piece: most are far away.
			if (std::fabs(P.x - A.x) > best.distance + 13 || std::fabs(P.z - A.z) > best.distance + 13) continue;
			const double t = Clamp(((P.x - A.x) * x + (P.z - A.z) * z) / long2, 0, 1), gap = std::hypot(P.x - A.x - x * t, P.z - A.z - z * t);
			if (gap < best.distance) best = {A.s + (B.s - A.s) * t, gap};
		}
		return best;
	}

	Point Mountain::On(double S, double Side, double* Yaw, double* Y) const
	{
		S = Clamp(S, knots.front().s, knots.back().s);
		size_t i = 0, hi = knots.size() - 1;
		while (i + 1 < hi)
		{
			const size_t mid = (i + hi) / 2;
			(knots[mid].s <= S ? i : hi) = mid;
		}
		const Knot &A = knots[i], &B = knots[std::min(i + 1, knots.size() - 1)];
		const double t = B.s > A.s ? (S - A.s) / (B.s - A.s) : 0, yaw = A.yaw + Turn(B.yaw - A.yaw) * t;
		if (Yaw) *Yaw = yaw;
		if (Y) *Y = Lerp(A.y, B.y, t);
		return {Lerp(A.x, B.x, t) + std::cos(yaw) * Side, Lerp(A.z, B.z, t) - std::sin(yaw) * Side};
	}

	const Terrace* Mountain::Find(const char* Name) const
	{
		for (const Terrace& T : terraces)
			if (T.name == Name) return &T;
		return nullptr;
	}

	bool Mountain::InHaven(Point P) const
	{
		for (const Terrace& T : terraces)
			if ((T.name == "gate" || T.name == "village") && PadGap(P, T) < 5) return true;
		return false;
	}

	bool Mountain::InTunnel(Point P) const
	{
		const Spot Here = Nearest(P);
		return Here.distance < 7 && Here.s > tunnelStart - 6 && Here.s < tunnelEnd + 6;
	}

	// ---- The bears ----

	Pack::Pack(Mountain& Where) : where(Where)
	{
		for (int i = 0; i < Size; i++) bears[size_t(i)].slot = i;
	}

	int Pack::Awake() const { return int(std::count_if(bears.begin(), bears.end(), [](const Bear& B) { return B.active; })); }
	int Pack::Hunting() const
	{
		return int(std::count_if(bears.begin(), bears.end(), [](const Bear& B) { return B.active && !B.Dead() && (B.mood == Mood::Warn || B.mood == Mood::Charge); }));
	}

	void Pack::Reset()
	{
		for (Bear& B : bears) B.active = false, B.den = -1;
		for (auto& D : where.dens) D.quiet = 0;
		nextStrike = nextRoar = nextSnarl = nextDisplay = nextProwl = survey = 0;
		settled = false;
	}

	void Pack::Rescue()
	{
		for (Bear& B : bears)
			if (B.active && !B.Dead()) Set(B, Mood::Flee, 9);
	}

	void Pack::Scare(int Which, double Seconds) { Set(bears[size_t(Which)], Mood::Flee, Seconds); }

	void Pack::Stun(int Which, double Seconds)
	{
		Bear& B = bears[size_t(Which)];
		B.stunned = std::max(B.stunned, Seconds);
		B.punch = 0;
		B.reaction = 1;
	}

	bool Pack::Hurt(int Which, double Damage, double Vx, double Vz, double Seconds)
	{
		Bear& B = bears[size_t(Which)];
		if (!B.active || B.Dead()) return false;
		B.health = std::max(0.0, B.health - Damage);
		B.reaction = 1;
		B.vx += Vx;
		B.vz += Vz;
		if (B.Dead())
		{
			Set(B, Mood::Flee, 26);
			return true;
		}
		B.stunned = std::max(B.stunned, Seconds);
		if (B.mood == Mood::Roam) Set(B, Mood::Charge, Patience);
		return false;
	}

	void Pack::Set(Bear& B, Mood Next, double Seconds)
	{
		B.mood = Next;
		B.since = time;
		B.until = time + Seconds;
		if (Next != Mood::Charge) B.punch = 0;
	}

	bool Pack::Passable(Point A, double Yaw) const
	{
		const double x = A.x - std::sin(Yaw) * 1.8, z = A.z - std::cos(Yaw) * 1.8;
		return where.Water(x, z) < -0.7 && std::fabs(where.Height(x, z) - where.Height(A.x, A.z)) < 3.4;
	}

	void Pack::Stream(const Prey& Who)
	{
		// A cable car or a rescue lands in a new valley, already populated.
		if (Range(Who.at, seen) > 90) settled = false;
		seen = Who.at;
		for (Bear& B : bears)
		{
			if (!B.active) continue;
			const double d = Range(B.at, Who.at);
			if (d <= Rest && !(B.Dead() && (d > 90 || (d > 25 && time > B.until)))) continue;
			if (B.Dead() && B.den >= 0) where.dens[size_t(B.den)].quiet = time + 75;
			B.active = false;
			B.den = -1;
		}
		std::vector<std::pair<double, int>> near;
		for (int i = 0; i < int(where.dens.size()); i++)
		{
			const Mountain::Den& D = where.dens[size_t(i)];
			const double d = Range(D.at, Who.at);
			if (d < Wake && d >= (settled ? 74 : 27) && D.quiet <= time && std::none_of(bears.begin(), bears.end(), [i](const Bear& B) { return B.active && B.den == i; })) near.push_back({d, i});
		}
		std::sort(near.begin(), near.end());
		for (const auto& [d, i] : near)
		{
			const auto Free = std::find_if(bears.begin(), bears.end(), [](const Bear& B) { return !B.active; });
			if (Free == bears.end()) break;
			const Mountain::Den& D = where.dens[size_t(i)];
			const int Slot = Free->slot;
			*Free = Bear();
			Free->slot = Slot;
			Free->active = true;
			Free->den = i;
			Free->at = Free->goal = D.at;
			Free->yaw = Hash(D.id, 29) * Tau;
			Set(*Free, Mood::Roam, Hash(D.id, 31) * 4);
		}
		settled = true;
	}

	void Pack::Seek(Bear& B, double Vx, double Vz, double Rate, double dt)
	{
		const double k = 1 - std::exp(-Rate * dt);
		B.vx += (Vx - B.vx) * k;
		B.vz += (Vz - B.vz) * k;
	}

	void Pack::Move(Bear& B, Point Goal, double Speed, double dt, bool bAway)
	{
		if (B.stunned > 0 || B.Dead()) return Seek(B, 0, 0, 9, dt);
		const double want = std::atan2(B.at.x - Goal.x, B.at.z - Goal.z) + (bAway ? Pi : 0), delta = Turn(want - B.yaw);
		// A quarter tonne cannot turn on the spot at a gallop.
		if (Speed > 0) B.yaw = Turn(B.yaw + Clamp(delta, -1, 1) * (Speed > 3 ? 4.6 : 2.3) * dt);
		if (Speed > 0 && !Passable(B.at, B.yaw)) Speed = 0;
		const double pace = Speed * Clamp(1.25 - std::fabs(delta) * 0.62, 0.18, 1);
		Seek(B, -std::sin(B.yaw) * pace, -std::cos(B.yaw) * pace, Speed > 0 ? 15 : 11, dt);
	}

	void Pack::Face(Bear& B, Point At, double dt)
	{
		// Two metres of bear need room to swing. Shuffle back from a clinch.
		const bool bFree = B.stunned <= 0 && !B.Dead();
		const double back = Range(B.at, At) < 1.6 && bFree ? 1.9 : 0;
		Seek(B, std::sin(B.yaw) * back, std::cos(B.yaw) * back, 14, dt);
		if (bFree) B.yaw = Turn(B.yaw + Clamp(Turn(std::atan2(B.at.x - At.x, B.at.z - At.z) - B.yaw), -1, 1) * 6.5 * dt);
	}

	void Pack::Browse(Bear& B, double dt)
	{
		if (B.den < 0) return;
		const Mountain::Den& D = where.dens[size_t(B.den)];
		if (time > B.until)
		{
			// Graze in one spot, then amble to another within sight of the den.
			const int n = int(std::floor(time * 3.1)) + B.slot * 17;
			const double turn = Hash(n, D.id) * Tau, d = 2 + 8 * Hash(D.id, n);
			const Point goal{D.at.x + std::sin(turn) * d, D.at.z + std::cos(turn) * d};
			if (where.Nearest(goal).distance > 11) B.goal = goal;
			B.until = time + 5 + 9 * std::fabs(Hash(n, 7));
		}
		const double gap = Range(B.at, B.goal);
		Move(B, B.goal, gap > 1.1 ? (gap > 16 ? 3.1 : 1.15) : 0, dt);
	}

	void Pack::Roar(const Bear& B)
	{
		nextRoar = time + 2.2;
		sounds.push_back({Growl::Roar, B.slot, 1, B.at});
	}

	void Pack::Apart(double dt)
	{
		for (size_t i = 0; i < bears.size(); i++)
			for (size_t j = i + 1; j < bears.size(); j++)
			{
				Bear &A = bears[i], &B = bears[j];
				if (!A.active || !B.active || A.Dead() || B.Dead()) continue;
				const double gap = Range(A.at, B.at);
				if (gap > 1.5 || gap < 1e-6) continue;
				const double push = (1.5 - gap) * 5 * dt / gap;
				A.at.x += (A.at.x - B.at.x) * push;
				A.at.z += (A.at.z - B.at.z) * push;
				B.at.x -= (A.at.x - B.at.x) * push;
				B.at.z -= (A.at.z - B.at.z) * push;
			}
	}

	void Pack::Step(double dt, const Prey& Who)
	{
		time += dt;
		if (!Mountain::Contains(Who.at))
		{
			if (settled) Reset();
			return;
		}
		if ((survey -= dt) <= 0)
		{
			survey = 0.4;
			Stream(Who);
		}
		const bool quarry = !Who.excused && !where.InHaven(Who.at) && !where.InTunnel(Who.at) && !(where.Water(Who.at.x, Who.at.z) > 0.3);
		const auto strikers = std::count_if(bears.begin(), bears.end(), [](const Bear& B) { return B.active && B.punch > 0; });
		int hunters = Hunting();
		// Nobody rests for long on foot. The next one picks up the trail.
		if (quarry && !Who.driving && hunters < 3 && time > nextProwl)
		{
			nextProwl = time + 7;
			Bear* next = nullptr;
			double nearest = 125;
			for (Bear& B : bears)
			{
				const double gap = Range(B.at, Who.at);
				if (B.mood != Mood::Roam || !B.active || B.Dead() || gap > nearest) continue;
				next = &B;
				nearest = gap;
			}
			if (next)
			{
				hunters++;
				Set(*next, Mood::Charge, Patience + 14);
			}
		}
		for (Bear& B : bears)
		{
			if (!B.active) continue;
			B.reaction = std::max(0.0, B.reaction - dt * 2.4);
			if (B.Dead())
			{
				B.fall = std::min(1.0, B.fall + dt * 2.3);
				Seek(B, 0, 0, 9, dt);
				continue;
			}
			if (B.stunned > 0)
			{
				B.stunned = std::max(0.0, B.stunned - dt);
				B.punch = 0;
				Move(B, B.at, 0, dt);
				continue;
			}
			const Point target = Who.driving ? Bodywork(Who, B.at) : Who.at;
			const double gap = Range(B.at, target);
			if (B.mood == Mood::Flee)
			{
				Move(B, Who.at, 6.4, dt, true);
				if (time > B.until || (!quarry && gap > 60)) Set(B, Mood::Roam);
				continue;
			}
			if (B.health < 24 && B.mood == Mood::Charge && B.punch <= 0)
			{
				Set(B, Mood::Flee, 8);
				continue;
			}
			const double notice = B.mood == Mood::Roam ? (Who.driving ? Earshot : Scent) : Who.driving ? 64 : 135;
			if (!quarry || gap > notice || (B.den >= 0 && Range(B.at, where.dens[size_t(B.den)].at) > 170))
			{
				if (B.mood != Mood::Roam) Set(B, Mood::Roam);
				B.punch = 0;
				Browse(B, dt);
				continue;
			}
			if (B.mood == Mood::Roam)
			{
				// A fast car has gone before they are on their feet.
				if (hunters >= Party || (Who.driving && Who.speed > 12))
				{
					Browse(B, dt);
					continue;
				}
				hunters++;
				Set(B, Mood::Warn, 0.75 + 0.5 * std::fabs(Hash(B.slot, int(time))));
				Roar(B);
				if (!warned)
				{
					warned = true;
					sounds.push_back({Growl::Warned, B.slot, Who.driving ? 1.0 : 0.0, B.at});
				}
			}
			if (B.mood == Mood::Warn)
			{
				Face(B, target, dt);
				if (time > B.until) Set(B, Mood::Charge, Patience);
				continue;
			}
			if (B.punch > 0)
			{
				const double before = B.punch;
				B.punch += dt * 1.24;
				Face(B, target, dt);
				if (before < Contact && B.punch >= Contact)
				{
					sounds.push_back({Growl::Swipe, B.slot, 1, B.at});
					if (gap < Reach) sounds.push_back({Who.driving ? Growl::Bodywork : Growl::Maul, B.slot, Who.driving ? (Who.heavy ? 0.045 : 0.115) : 16, target});
				}
				if (B.punch >= 1) B.punch = 0;
				continue;
			}
			if (gap < Stand)
			{
				const bool facing = std::fabs(Turn(std::atan2(B.at.x - target.x, B.at.z - target.z) - B.yaw)) < 0.7;
				if (facing && strikers < 3 && time > nextStrike && time > B.nextAttack && Who.lift < 0.9)
				{
					B.punch = 0.001;
					nextStrike = time + 0.52;
					B.nextAttack = time + 1.25 + 0.6 * std::fabs(Hash(B.slot, int(time * 7)));
					if (time > nextRoar) Roar(B);
				}
				else Face(B, target, dt);
				continue;
			}
			// A cliff or a parapet is in the way. Leave the chase to another.
			if (time > B.until && gap > 5)
			{
				Set(B, Mood::Flee, 7);
				continue;
			}
			// One that trails breaks off to display within sight. The leader never waits.
			if (!Who.driving && time > nextDisplay && gap > 13 && gap < 17 && std::any_of(bears.begin(), bears.end(), [&](const Bear& Other) {
					return Other.mood == Mood::Charge && Other.active && !Other.Dead() && Other.stunned <= 0 && Range(Other.at, Who.at) < gap - 1;
				}))
			{
				nextDisplay = time + 12;
				Set(B, Mood::Warn, 1.06);
				Face(B, target, dt);
				Roar(B);
				continue;
			}
			if (gap < 13 && gap > 5 && time > nextSnarl)
			{
				nextSnarl = time + 3;
				sounds.push_back({Growl::Snarl, B.slot, 1, B.at});
			}
			// Spread around him instead of queuing nose to tail.
			const double flank = gap > 5 ? (B.slot % 5 - 2) * std::min(1.7, gap * 0.1) : 0, line = std::atan2(B.at.x - target.x, B.at.z - target.z);
			// Brake in time to stand over him, not on him.
			Move(B, {target.x + std::cos(line) * flank, target.z - std::sin(line) * flank}, std::min(B.health < 60 ? Gallop * 0.86 : Gallop, 1.2 + std::sqrt(18 * std::max(0.0, gap - Stand))), dt);
		}
		for (Bear& B : bears)
			if (B.active) B.at.x += B.vx * dt, B.at.z += B.vz * dt;
		Apart(dt);
	}

	bool Spray::Catches(Point Nozzle, double Yaw, double Age, Point Target, double HalfWidth)
	{
		if (Age > Jet) return false;
		const double gap = Range(Nozzle, Target);
		if (gap - HalfWidth > Reach * std::min(1.0, Age / 0.24)) return false;
		return std::fabs(Turn(std::atan2(Nozzle.x - Target.x, Nozzle.z - Target.z) - Yaw)) <= Spread + std::atan2(HalfWidth, std::max(0.5, gap));
	}

	// ---- The body ----

	namespace
	{
		struct Limb { int first; double side; bool front; double hip[3], bend[3], foot[3]; };
		const Limb Limbs[4] = {
			{Skeleton::ForeL, -1, true, {-0.215, 0.9, -0.43}, {-0.235, 0.52, -0.34}, {-0.225, 0.1, -0.44}},
			{Skeleton::HindL, -1, false, {-0.19, 0.82, 0.54}, {-0.225, 0.46, 0.41}, {-0.215, 0.1, 0.6}},
			{Skeleton::ForeR, 1, true, {0.215, 0.9, -0.43}, {0.235, 0.52, -0.34}, {0.225, 0.1, -0.44}},
			{Skeleton::HindR, 1, false, {0.19, 0.82, 0.54}, {0.225, 0.46, 0.41}, {0.215, 0.1, 0.6}},
		};
		const double RestAt[Skeleton::Count][3] = {
			{0, 0.84, 0.5}, {0, 0.04, -0.74}, {0, 0.07, -0.42}, {0, 0.05, -0.31}, {0, -0.055, -0.11}, {0, -0.086, -0.41}, {-0.163, 0.107, -0.088}, {0.163, 0.107, -0.088},
			{-0.111, 0.04, -0.256}, {0.111, 0.04, -0.256}, {-0.215, 0.02, -0.19}, {-0.02, -0.38, 0.09}, {0.01, -0.42, -0.1}, {-0.19, -0.02, 0.04}, {-0.035, -0.36, -0.13},
			{0.01, -0.36, 0.19}, {0.215, 0.02, -0.19}, {0.02, -0.38, 0.09}, {-0.01, -0.42, -0.1}, {0.19, -0.02, 0.04}, {0.035, -0.36, -0.13}, {-0.01, -0.36, 0.19}};
	}

	Skeleton::Skeleton()
	{
		for (int i = 0; i < Count; i++)
		{
			Bone& B = bones[size_t(i)];
			B.x = RestAt[i][0];
			B.y = RestAt[i][1];
			B.z = RestAt[i][2];
		}
		// A broad skull is what reads as a bear from across a valley.
		bones[Head].sx = bones[Head].sy = bones[Head].sz = 1.08;
	}

	void Skeleton::Plant(int Which, bool bFront, double Y, double Z, double Toe)
	{
		const Limb& L = Limbs[Which];
		Bone &upper = bones[size_t(L.first)], &lower = bones[size_t(L.first + 1)], &paw = bones[size_t(L.first + 2)];
		const double a0 = std::atan2(L.bend[2] - L.hip[2], L.hip[1] - L.bend[1]), b0 = std::atan2(L.foot[2] - L.bend[2], L.bend[1] - L.foot[1]);
		const double l1 = std::hypot(L.hip[1] - L.bend[1], L.bend[2] - L.hip[2]), l2 = std::hypot(L.bend[1] - L.foot[1], L.foot[2] - L.bend[2]);
		double py = bones[Pelvis].y, pz = bones[Pelvis].z, pitch = bones[Pelvis].rx;
		if (bFront)
		{
			const double c = std::cos(pitch), s = std::sin(pitch);
			py += bones[Chest].y * c - bones[Chest].z * s;
			pz += bones[Chest].y * s + bones[Chest].z * c;
			pitch += bones[Chest].rx;
		}
		const double c = std::cos(pitch), s = std::sin(pitch), dy = (Y - py) * c + (Z - pz) * s - upper.y, dz = -(Y - py) * s + (Z - pz) * c - upper.z;
		const double d = Clamp(std::hypot(dy, dz), std::fabs(l1 - l2) + 0.02, l1 + l2 - 0.002), side = a0 - b0 < 0 ? -1 : 1;
		const double thigh = std::atan2(dz, -dy) + side * std::acos(Clamp((l1 * l1 + d * d - l2 * l2) / (2 * l1 * d), -1, 1)), k = d / std::hypot(dy, dz);
		const double calf = std::atan2(dz * k - l1 * std::sin(thigh), -dy * k - l1 * std::cos(thigh));
		upper.rx = a0 - thigh;
		lower.rx = b0 - calf - upper.rx;
		paw.rx = calf - b0 - pitch + Toe;
	}

	void Skeleton::Pose(double Time, double dt, const Stance& How, int Seed)
	{
		const double punch = How.punch, fall = Smooth(Clamp(How.fall, 0, 1)), up = 1 - fall, speed = std::fabs(How.speed);
		const double move = Step(speed, 0.12, 0.7) * up, run = Step(speed, 2.2, 6) * up;
		cycle = std::fmod(cycle + dt * speed / (1.12 + 0.3 * speed), 1.0);
		const double wind = punch > 0 ? Step(punch, 0, 0.27) * (1 - Step(punch, 0.3, 0.47)) : 0, hit = punch > 0 ? Step(punch, 0.3, 0.47) * (1 - Step(punch, 0.56, 1)) : 0;
		const double strike = punch > 0 ? Step(punch, 0, 0.2) * (1 - Step(punch, 0.66, 1)) : 0, rear = std::max(How.rear, 0.46 * strike) * up;
		const double breath = std::sin(Time * 2.1 + Seed), sway = std::sin(Time * 1.3 + Seed * 2), stride = cycle * Tau, bound = std::sin(stride + 0.9) * run;
		const double shake = How.daze * std::sin(Time * 17) * up, roar = std::max({How.roar, strike * 0.8, How.hurt * 0.6}) * up, nose = How.browse * (1 - move * 0.55) * (1 - rear) * up;
		const auto Set = [this](int Which, double X, double Y, double Z) { Bone& B = bones[size_t(Which)]; B.rx = X; B.ry = Y; B.rz = Z; };

		bones[Pelvis].x = 0;
		bones[Pelvis].y = Lerp(0.84 + 0.008 * breath * (1 - run) - 0.05 * run + 0.04 * bound + 0.05 * rear, 0.36, fall);
		bones[Pelvis].z = 0.5 + 0.09 * rear - 0.05 * wind - 0.13 * hit;
		Set(Pelvis, 1.02 * rear + 0.105 * bound * (1 - rear) - 0.1 * hit, 0.045 * std::sin(stride) * move * (1 - run) + shake * 0.04, 1.46 * fall + 0.045 * std::cos(stride) * move * (1 - run) + 0.03 * sway * rear);
		Set(Chest, 0.24 * rear - 0.18 * bound - 0.03 * nose + 0.012 * breath, -0.06 * std::sin(stride) * move * (1 - run) + How.paw * (0.32 * wind - 0.38 * hit), shake * 0.05);
		Set(Neck, -0.64 * rear - 0.53 * nose - 0.18 * run + 0.1 * bound + 0.08 * roar * (1 - rear) - 0.42 * How.daze * up + 0.3 * fall, 0.16 * sway * (1 - run) * up + 0.34 * shake, 0.1 * shake);
		Set(Head, -0.57 * rear + 0.14 * run + 0.05 * nose * std::sin(Time * 5) + 0.12 * roar - 0.09 * bound - 0.2 * How.daze * up, 0.1 * sway * up + 0.3 * shake - How.paw * 0.2 * hit, 0.14 * sway * nose + 0.22 * shake);
		bones[Jaw].rx = -0.62 * roar * (0.88 + 0.12 * std::sin(Time * 31)) - (0.39 + 0.065 * std::sin(stride - 0.6)) * run * (1 - roar) - 0.07 * nose * (1 + std::sin(Time * 8)) - 0.18 * fall;
		// The upper lip draws back as the jaw drops.
		bones[Teeth].sy = Step(-bones[Jaw].rx, 0.035, 0.32) * 0.98 + 0.02;
		for (int i = 0; i < 2; i++)
		{
			const double flick = Step(std::sin(Time * 1.7 + i * 2.1 + Seed), 0.94, 1) * std::sin(Time * 34);
			Set(EarL + i, 0.69 * std::max(roar, run) + 0.2 * flick, 0, (i ? 1 : -1) * 0.16 * flick);
			bones[size_t(EyeL + i)].sy = std::max(0.08, 1 - 0.92 * std::max({How.daze, fall, Step(std::sin(Time * 1.1 + Seed), 0.99, 1)}));
		}
		const double duty = Lerp(0.64, 0.33, run), span = (1.12 + 0.3 * speed) * duty * Lerp(1, 0.86, run) / 2;
		for (int i = 0; i < 4; i++)
		{
			const Limb& L = Limbs[i];
			const double walk = (L.front ? 0.25 : 0) + (L.side > 0 ? 0.5 : 0), gallop = (L.front ? 0.46 : 0) + (L.side > 0 ? 0.13 : 0), p = std::fmod(cycle + Lerp(walk, gallop, run), 1.0);
			const double swing = p < duty ? 0 : (p - duty) / (1 - duty), arch = std::sin(Pi * swing), place = p < duty ? 2 * p / duty - 1 : 1 - 2 * Smooth(swing);
			Plant(i, L.front, L.foot[1] + Lerp(0.1, 0.25, run) * arch * move, L.foot[2] + Clamp(span, 0, 0.46) * place * move + (L.front ? 0 : 0.07 * rear), -0.75 * arch * move * run - 0.3 * arch * move);
			Bone &upper = bones[size_t(L.first)], &lower = bones[size_t(L.first + 1)], &toes = bones[size_t(L.first + 2)];
			upper.rz = lower.rz = 0;
			if (L.front && rear > 0)
			{
				// Off the ground the forelegs hang from the chest, claws forward.
				const double active = L.side == How.paw ? strike : 0, k = Step(rear, 0.05, 0.42);
				const double reach = 0.37 - 0.62 * How.rear + 0.06 * std::sin(Time * 3.1 + L.side) + active * (0.95 * wind + 0.75 * hit);
				upper.rx = Lerp(upper.rx, reach, k);
				lower.rx = Lerp(lower.rx, 0.48 - active * 0.45 * hit, k);
				toes.rx = Lerp(toes.rx, -0.5 + active * (1.1 * wind - 0.5 * hit), k);
				upper.rz = L.side * k * (0.1 + active * (0.95 * wind - 0.62 * hit));
			}
			if (fall > 0)
			{
				upper.rx = Lerp(upper.rx, (L.front ? 0.36 : -0.3) + L.side * 0.14, fall);
				lower.rx = Lerp(lower.rx, L.front ? -0.3 : 0.34, fall);
				toes.rx = Lerp(toes.rx, -0.3, fall);
			}
		}
	}
}
