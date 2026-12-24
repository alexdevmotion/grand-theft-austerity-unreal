#pragma once

#include <string>

#include "Core/Walls.h"
#include "Core/Wheelman.h"
#include "austerity_sim.h"

/** One of the fleet on the reference chassis of the vehicle rules: the same engine, gearbox and tyres as in the game. */
struct TestCar
{
	std::string name;
	int style = 8;
	double length = 4.34, width = 1.64, base = 2.44, mass = 950;
	AusVehicleParams params;
	AusVehicleState state;
	AusVehicleOutput out;
	AusRig rig;

	Streets::Pose pose;
	double v = 0;
	/** Hardest wall or car hit since the last look, m/s. */
	double crash = 0;
	Streets::Wheelman hands;

	bool load(const std::string& fleet, int registration, double long_, double wide)
	{
		style = registration;
		length = long_;
		width = wide;
		aus_vehicle_params_init(&params);
		if (aus_fleet_load(reinterpret_cast<const uint8_t*>(fleet.data()), fleet.size(), style, &params) != AUS_OK) return false;
		mass = params.mass;
		base = params.axle_x[0] - params.axle_x[params.wheel_count > 4 ? 2 : 1];
		hands.lock = params.steer_lock;
		reset();
		return true;
	}
	/** Rolling already, in a gear that suits. */
	void reset()
	{
		aus_vehicle_state_init(&params, &state);
		aus_vehicle_output_init(&out);
		aus_rig_init(&params, &rig);
		state.engine_on = 1;
		rig.x = pose.at.x;
		rig.y = pose.at.y;
		rig.yaw = pose.yaw;
		rig.velocity_x = v;
		for (uint32_t i = 0; i < params.wheel_count; i++) state.wheel_speed[i] = v / params.wheel_radius[i < 2 ? 0 : 1];
		state.gear = v > 14 ? 3 : v > 7 ? 2 : 1;
		state.rpm = 2200;
		state.clutch = 1;
		hands.reset();
	}

	Streets::Vec velocity() const { return Streets::heading(pose.yaw) * v + Streets::rightOf(pose.yaw) * rig.velocity_y; }
	Streets::Box box() const { return { pose.at, pose.yaw, length, width }; }

	void drive(const Streets::Pedals& p, double dt)
	{
		AusDriverInput in;
		aus_driver_input_init(&in);
		in.flags = AUS_IN_IGNITION | AUS_IN_BRAKE_REVERSES | (p.handbrake ? AUS_IN_HANDBRAKE : 0u);
		in.steer = p.steer;
		in.throttle = p.throttle;
		in.brake = p.brake;
		in.aid_steer = in.aid_traction = in.aid_brake = 1;
		rig.x = pose.at.x;
		rig.y = pose.at.y;
		rig.yaw = pose.yaw;
		rig.velocity_x = v;
		for (int i = 0; i < 2; i++) aus_rig_step(&params, &in, &state, &rig, &out, dt / 2);
		pose.at.x = rig.x;
		pose.at.y = rig.y;
		pose.yaw = Streets::wrap(rig.yaw);
		v = rig.velocity_x;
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
