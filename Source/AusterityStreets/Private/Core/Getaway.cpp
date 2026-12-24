#include "Getaway.h"

namespace Streets
{
	void Getaway::begin(const StreetMap& map, const Pose& at)
	{
		double s = 0;
		const int link = map.nearest(at.at, at.yaw, 30, &s);
		if (link >= 0) Streets::begin(map, route, link, s);
		lane = time = 0;
	}

	void Getaway::think(const StreetMap& map, const Militia& militia, const Pose& at, double v, double length, double width, double dt)
	{
		time += dt;
		if (!route.valid())
		{
			begin(map, at);
			if (!route.valid()) return;
		}
		extend(map, route, 140, [&](const std::vector<int>& options)
		{
			int best = options[0];
			double score = -Far;
			for (const int o : options)
			{
				const Link& l = map.links[o];
				if (l.kind == Turn::UTurn) continue;
				const Vec out = l.curve.pts.back();
				double s = random.range(0, 14) + (l.kind == Turn::Straight ? 10 : 0) + std::min(60.0, map.links[l.to].curve.length) * 0.2;
				for (const Patrol& p : militia.units) if (p.out() && p.motor()) s -= std::max(0.0, 60 - dist(p.pose.at, out)) * 0.5;
				if (std::fabs(out.x) > bounds || std::fabs(out.y) > bounds) s -= 40;
				if (s > score) score = s, best = o;
			}
			return best;
		});
		const double side = route.follow(at.at);
		const double ahead = clamp(4 + 0.5 * v, 6, 20);
		threats.clear();
		const auto threat = [&](const Box& b, const Vec& velocity)
		{
			if (dist2(b.at, at.at) > 70 * 70) return;
			double off = 0;
			const double s = route.line.project(b.at, route.s, route.s + 70, &off);
			if (s - route.s < 0.5 || std::fabs(off) > 14) return;
			const double around = route.line.sample(s).yaw, c = std::fabs(std::cos(b.yaw - around)), k = std::fabs(std::sin(b.yaw - around));
			threats.push_back({ s - route.s - (b.length * c + b.width * k) * 0.5 - length * 0.5, off, (b.length * k + b.width * c) * 0.5, dot(velocity, heading(around)) });
		};
		for (const Bystander& o : militia.others) threat(o.box, o.velocity);
		for (const Patrol& p : militia.units) if (p.out() && p.motor()) threat(p.box(), p.velocity);
		double left, right;
		route.room(route.s + ahead, left, right);
		double best = Far, choice = lane, free = Far;
		for (const double t : { lane, 0.0, -1.8, 1.8, -3.6, 3.6, -5.4, 5.4, -7.2 })
		{
			const double c = clamp(t, -std::max(0.0, left), std::max(0.0, right));
			double cost = std::fabs(c - lane) + std::fabs(c) * 0.4, clear = Far;
			for (const Threat& h : threats)
			{
				if (std::fabs(h.side - c) > h.half + width * 0.5 + 0.35) continue;
				const double theirs = std::max(0.0, h.speed);
				clear = std::min(clear, std::sqrt(theirs * theirs + 2 * 6 * std::max(0.0, h.gap - 1)));
				cost += 40 * clamp(1 - h.gap / 60, 0, 1) * clamp((v - h.speed) / std::max(5.0, v) + 0.3, 0, 2);
			}
			if (cost < best) best = cost, choice = c, free = clear;
		}
		lane = choice;
		wish = std::min({ top, free, route.speed(grip, braking, 90) });
		if (std::fabs(side - lane) > 6) wish = std::min(wish, 9.0);
		if (time > giveUp) wish = 0;
		aim = local(route.line.sample(route.s + ahead), 0, lane);
		push = clamp((wish - v) * 1.6, -8, 4);
	}
}
