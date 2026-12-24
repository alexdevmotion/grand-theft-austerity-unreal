#pragma once

#include "Core/Walls.h"
#include "Core/Wheelman.h"

/** A small car for street tests: power, grip and a steering lock, no suspension. The game uses the real vehicle rules. */
struct TestCar
{
	const char* name = "Dacia 1300";
	int style = 8;
	double length = 4.34, width = 1.64, base = 2.44;
	double mass = 950, power = 40000, top = 38, grip = 7.6, brakes = 7.5, lock = 0.6;

	Streets::Pose pose;
	double v = 0, yawRate = 0;
	/** Hardest wall or car hit since the last look, m/s. */
	double crash = 0;
	Streets::Wheelman hands;

	Streets::Vec velocity() const { return Streets::heading(pose.yaw) * v; }
	Streets::Box box() const { return { pose.at, pose.yaw, length, width }; }

	void drive(const Streets::Pedals& p, double dt)
	{
		using namespace Streets;
		const double pull = std::min(grip * 0.55, power * 0.8 / (mass * std::max(2.0, std::fabs(v)))) * (1 - std::pow(clamp(v / top, 0, 1), 3));
		const double drag = 0.12 + v * std::fabs(v) * 0.0007 * sign(v);
		double a = p.throttle * pull - drag * (std::fabs(v) > 0.05 ? sign(v) : 0);
		if (p.brake > 0)
		{
			if (v > 0.3) a -= p.brake * brakes;
			else a = v > -5 ? -p.brake * 2.2 : 0;
		}
		const double before = v;
		v += a * dt;
		if (p.handbrake) v = std::fabs(v) < 5 * dt ? 0 : v - sign(v) * 5 * dt;
		if (before > 0.3 && v < 0) v = 0;
		// Understeer: the front washes out at the limit of grip.
		const double limit = grip / std::max(1.0, std::fabs(v));
		const double want = clamp(v * std::tan(p.steer * lock) / base, -limit, limit);
		yawRate += (want - yawRate) * std::min(1.0, dt * 9);
		const Vec rear = local(pose, -base * 0.5, 0) + heading(pose.yaw) * (v * dt);
		pose.yaw = wrap(pose.yaw + yawRate * dt);
		pose.at = rear + heading(pose.yaw) * (base * 0.5);
	}

	void bounce(const Streets::Walls& walls)
	{
		using namespace Streets;
		for (const double along : { length * 0.5 - width * 0.5, 0.0, width * 0.5 - length * 0.5 })
		{
			const Vec p = local(pose, along, 0), q = walls.slide(p, width * 0.5);
			const Vec push = q - p;
			const double depth = std::sqrt(dot(push, push));
			if (depth < 1e-4) continue;
			pose.at = pose.at + push;
			const Vec n = push * (1 / depth);
			const double into = -dot(velocity(), n);
			if (into <= 0) continue;
			crash = std::max(crash, into);
			v *= std::max(0.0, 1 - into / std::max(1.0, std::fabs(v)) * 1.1);
			// The nose is turned along the wall.
			pose.yaw = wrap(pose.yaw + clamp(dot(n, rightOf(pose.yaw)), -1, 1) * std::min(0.05, into * 0.01));
		}
	}
};

/** Three discs along each car. Returns the closing speed if they touch. */
inline double collide(TestCar& a, TestCar& b)
{
	using namespace Streets;
	if (dist2(a.pose.at, b.pose.at) > 80) return 0;
	double hit = 0;
	const auto discs = [](const TestCar& c, int i) { return local(c.pose, (i - 1) * (c.length - c.width) * 0.5, 0); };
	for (int i = 0; i < 3; i++)
		for (int k = 0; k < 3; k++)
		{
			const Vec p = discs(a, i), q = discs(b, k), d = q - p;
			const double gap = std::sqrt(dot(d, d)), reach = (a.width + b.width) * 0.5;
			if (gap >= reach || gap < 1e-6) continue;
			const Vec n = d * (1 / gap);
			const double share = b.mass / (a.mass + b.mass), depth = reach - gap;
			a.pose.at = a.pose.at - n * (depth * share);
			b.pose.at = b.pose.at + n * (depth * (1 - share));
			const double closing = dot(a.velocity() - b.velocity(), n);
			if (closing <= 0) continue;
			hit = std::max(hit, closing);
			const double impulse = 1.15 * closing;
			a.v -= impulse * share * dot(heading(a.pose.yaw), n);
			b.v += impulse * (1 - share) * dot(heading(b.pose.yaw), n);
		}
	return hit;
}
