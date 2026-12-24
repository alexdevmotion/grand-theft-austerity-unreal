#pragma once

#include "Geometry.h"

namespace Streets
{
	struct Pedals
	{
		double steer = 0, throttle = 0, brake = 0;
		bool handbrake = false;
	};

	/** Hands and feet for a real car: a point to aim at and a speed become a wheel and two pedals. */
	class Wheelman
	{
	public:
		/** Road-wheel angle at full lock, radians. */
		double lock = 0.6;
		/** Seconds with the nose against something before backing off, and how long to back. */
		double patience = 2.6, backFor = 1.5;
		/** Hardest braking expected of the car, m/s2. */
		double brakes = 8;

		bool backing() const { return back > 0; }
		void reverse(double seconds) { back = std::max(back, seconds); }
		void reset() { back = pushing = wheel = 0; }

		/** `push` is the wanted acceleration, m/s2. `base` is the wheelbase. */
		Pedals drive(const Pose& at, double v, const Vec& aim, double wish, double push, double base, double dt)
		{
			Pedals out;
			const Vec tail = local(at, -base * 0.5, 0);
			const double off = wrap(bearing(tail, aim) - at.yaw);
			// Pure pursuit: the arc through the rear axle and the aim.
			const double range = std::max(1.0, dist(tail, aim));
			const double angle = std::fabs(off) > Pi / 2 ? sign(off) * lock : std::atan(2 * base * std::sin(off) / range);
			back = std::max(0.0, back - dt);
			double want = clamp(angle / lock, -1, 1);
			if (back > 0) want = off > 0 ? -1 : 1;
			wheel += clamp(want - wheel, -4.5 * dt, 4.5 * dt);
			out.steer = wheel;
			if (back > 0)
			{
				// The automatic box takes reverse from the brake pedal at a standstill.
				out.brake = v > -4 ? 0.6 : 0;
				pushing = 0;
				return out;
			}
			if (wish < 0.05 && v < 0.5)
			{
				// Holding the foot brake here would select reverse.
				out.handbrake = true;
				pushing = 0;
				return out;
			}
			const double error = wish - v;
			if (v < -0.4) out.throttle = 0.6;
			else if (push < -0.4 || error < -0.8) out.brake = clamp(std::max(-push / brakes, (-error - 0.5) * 0.09), 0, 1);
			else out.throttle = clamp(0.1 + 0.3 * error + 0.18 * std::max(0.0, push), 0, 1);
			pushing = out.throttle > 0.3 && std::fabs(v) < 0.35 ? pushing + dt : 0;
			calm += dt;
			if (pushing > patience)
			{
				// Still there after the last try: go back further.
				tries = calm < 7 ? std::min(3, tries + 1) : 0;
				calm = 0;
				reverse(backFor * (1 + 0.5 * tries));
			}
			return out;
		}

	private:
		double back = 0, pushing = 0, wheel = 0, calm = 10;
		int tries = 0;
	};
}
