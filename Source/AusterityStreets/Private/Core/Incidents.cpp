#include "Incidents.h"

#include "Route.h"

namespace Streets
{
	namespace
	{
		constexpr double Near = 80, Range = 250, Kept = 340;
	}

	bool Incidents::usable(int id, double s, double length) const
	{
		const Link& l = map.links[id];
		// Never the only lane, never at a crossing.
		if (l.turn || l.tram || l.outer >= 0 || l.inner < 0 || s < 24 + length * 0.5 || s > l.curve.length - 22 - length * 0.5) return false;
		const Vec p = l.curve.sample(s).at;
		const double range = dist(p, traffic.focus);
		if (range < Near || range > Range) return false;
		// The story keeps its doorsteps.
		if (hasGoal && dist(p, goal) < 70) return false;
		for (const BusStop& b : map.busStops) if (b.stop.link == id && std::fabs(b.stop.at - s) < 30) return false;
		for (const Incident& i : active) if (dist(i.at.at, p) < 120) return false;
		return traffic.roomAt(id, s, length, 7) && (!hidden || hidden(p, 2));
	}

	bool Incidents::reachable(const Vec& from, const Vec& to) const
	{
		const int a = map.nearest(from, 0, 60), b = map.nearest(to, 0, 60);
		if (a < 0 || b < 0) return false;
		std::vector<uint8_t> closed(map.links.size(), 0);
		for (const Incident& i : active) closed[i.link] = 1;
		std::vector<int> open{ a };
		std::vector<uint8_t> seen(map.links.size(), 0);
		const auto visit = [&](int l) { if (l >= 0 && !seen[l] && !closed[l]) seen[l] = 1, open.push_back(l); };
		seen[a] = 1;
		// A driver can turn in the road, so either direction will do at both ends.
		visit(map.links[a].oncoming);
		while (!open.empty())
		{
			const int at = open.back();
			open.pop_back();
			const Link& l = map.links[at];
			if (at == b || l.edge == map.links[b].edge) return true;
			for (const int n : l.next) visit(n);
			visit(l.inner);
			visit(l.outer);
		}
		return false;
	}

	bool Incidents::start(Trouble kind)
	{
		Incident made;
		made.kind = kind;
		if (kind == Trouble::Queue)
		{
			made.length = 9;
			for (int attempt = 0; attempt < 8 && made.link < 0 && !shops.empty(); attempt++)
			{
				const Vec& shop = shops[static_cast<size_t>(random.next() * static_cast<double>(shops.size())) % shops.size()];
				for (const double yaw : { 0.0, Pi / 2, Pi, -Pi / 2 })
				{
					double s = 0;
					int l = map.nearest(shop, yaw, 24, &s);
					while (l >= 0 && map.links[l].outer >= 0) l = map.links[l].outer;
					if (l < 0 || !usable(l, s, made.length)) continue;
					made.link = l;
					made.at = map.links[l].curve.sample(s);
					break;
				}
			}
		}
		else
		{
			made.length = 10.5;
			std::vector<int> close;
			map.around(traffic.focus, Range, close);
			for (int attempt = 0; attempt < 40 && made.link < 0 && !close.empty(); attempt++)
			{
				const int l = close[static_cast<size_t>(random.next() * static_cast<double>(close.size())) % close.size()];
				const double s = random.range(0, map.links[l].curve.length);
				if (!usable(l, s, made.length)) continue;
				made.link = l;
				made.at = map.links[l].curve.sample(s);
			}
		}
		if (made.link < 0) return false;
		made.left = random.range(150, 260);
		active.push_back(made);
		// Whatever happens here, there has to be a way to where the story goes on.
		if (hasGoal && !reachable(traffic.focus, goal))
		{
			active.pop_back();
			return false;
		}
		Incident& i = active.back();
		if (kind == Trouble::Crash)
		{
			// One ran into the back of the other and both turned a little.
			double total = 0;
			for (const Shape& f : traffic.fleet) total += f.kind == Kind::Car ? f.weight : 0;
			double front = 0;
			for (int k = 0; k < 2; k++)
			{
				double pick = random.next() * total;
				Parked car;
				for (const Shape& f : traffic.fleet)
				{
					if (f.kind != Kind::Car) continue;
					car.shape = f;
					if ((pick -= f.weight) <= 0) break;
				}
				car.paint = static_cast<uint32_t>(random.next() * 1e6);
				const double along = k == 0 ? car.shape.length * 0.5 + 0.1 : -car.shape.length * 0.5;
				front = k == 0 ? car.shape.length : front;
				car.pose = { local(i.at, along, k == 0 ? 0.35 : -0.05), wrap(i.at.yaw + (k == 0 ? 0.3 : -0.12)) };
				car.wreck = true;
				car.dent = k == 0 ? -1 : 1;
				i.cars[k] = parking.add(car);
			}
		}
		if (onStart) onStart(i);
		return true;
	}

	void Incidents::end(size_t n)
	{
		const Incident done = active[n];
		for (const int c : done.cars) if (c >= 0) parking.cars[c].gone = true;
		active.erase(active.begin() + static_cast<long>(n));
		if (onEnd) onEnd(done);
	}

	void Incidents::clear()
	{
		while (!active.empty()) end(active.size() - 1);
	}

	void Incidents::step(double dt)
	{
		for (size_t n = active.size(); n-- > 0;)
		{
			Incident& i = active[n];
			i.left -= dt;
			const double range = dist(i.at.at, traffic.focus);
			const bool unseen = !hidden || hidden(i.at.at, 2);
			// It is over when somebody has sorted it out and nobody watches it vanish, or when the story moves next to it.
			const bool wanted = hasGoal && dist(i.at.at, goal) < 60;
			if ((unseen && (i.left < 0 || range > Kept || wanted)) || range > Kept * 1.6) end(n);
		}
		if (quiet) return;
		next -= dt;
		if (next > 0 || !active.empty()) return;
		next = start(random.next() < 0.55 || shops.empty() ? Trouble::Crash : Trouble::Queue) ? random.range(140, 280) : 12;
	}

	double Incidents::assist(double dt, const Pose& player, double speed, bool trying)
	{
		const bool held = trying && std::fabs(speed) < 1.6;
		stuck = held ? stuck + dt : std::max(0.0, stuck - dt * (std::fabs(speed) > 4 ? 6 : 1));
		if (stuck > 12)
		{
			if (stuck - dt <= 12) helped++;
			// As good as a siren: whoever is in front moves over.
			traffic.sirens.push_back({ player, 6 });
		}
		if (stuck > 32)
		{
			// Nobody could move. Take the jam away rather than the player's evening.
			dissolved++;
			traffic.clearRoad(player.at, 26);
			for (size_t n = active.size(); n-- > 0;) if (dist(active[n].at.at, player.at) < 45) end(n);
			stuck = 8;
		}
		return std::min(1.0, stuck / 32);
	}
}
