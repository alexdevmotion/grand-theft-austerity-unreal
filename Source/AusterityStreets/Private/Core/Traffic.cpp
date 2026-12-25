#include "Traffic.h"

namespace Streets
{
	namespace
	{
		constexpr double standGap = 1.7;
		constexpr double lineGap = 0.7;
		constexpr double hardBrake = 8.0;

		/** Intelligent driver model: a smooth pull towards the free speed that eases off behind whatever is in front. */
		double follow(double v, double want, double gap, double closing, double headway, double pull, double ease)
		{
			const double free = want > 0.1 ? pull * (1 - std::pow(v / want, 4)) : -ease;
			if (gap > 200) return clamp(free, -hardBrake, pull);
			const double wish = standGap + std::max(0.0, v * headway + v * closing / (2 * std::sqrt(pull * ease)));
			const double near = wish / std::max(0.25, gap);
			return clamp(free - pull * near * near, -hardBrake, pull);
		}

		/** Speed from which `braking` still stops, or slows to `end`, within a distance. */
		double brakeSpeed(double gap, double end, double braking) { return std::sqrt(end * end + 2 * braking * std::max(0.0, gap)); }
	}

	Shape tramShape()
	{
		Shape s;
		s.style = -1;
		s.kind = Kind::Tram;
		s.length = 13.64;
		s.width = 2.56;
		s.height = 3.2;
		s.base = 7;
		s.pull = 1.1;
		s.top = 14;
		return s;
	}

	Shape busShape()
	{
		Shape s;
		s.style = -2;
		s.kind = Kind::Bus;
		s.length = 11.1;
		s.width = 2.5;
		s.height = 3.05;
		s.base = 5.47;
		s.pull = 1.05;
		s.top = 19;
		return s;
	}

	void Traffic::reset(int slots)
	{
		agents.assign(slots, Agent());
		on.assign(map.links.size(), {});
		holders.assign(map.links.size(), {});
		touched.clear();
		touching.clear();
		stats = TrafficStats();
		time = spawnWait = 0;
	}

	void Traffic::enter(int link, int agent, double s)
	{
		if (on[link].empty()) touched.push_back(link);
		on[link].push_back({ agent, s });
	}

	void Traffic::index()
	{
		for (int link : touched) on[link].clear();
		touched.clear();
		for (size_t i = 0; i < agents.size(); i++)
		{
			const Agent& a = agents[i];
			if (!a.active) continue;
			enter(a.link, static_cast<int>(i), a.s);
			if (a.shadow >= 0)
				enter(a.shadow, static_cast<int>(i), a.s / map.links[a.link].curve.length * map.links[a.shadow].curve.length);
		}
	}

	int Traffic::chooseTurn(const Agent& a, int lane)
	{
		const Link& from = map.links[lane];
		if (from.next.size() == 1) return from.next[0];
		if (a.target >= 0)
		{
			const std::vector<float>& away = map.busStops[a.target].away;
			const int best = *std::min_element(from.next.begin(), from.next.end(), [&](int l, int r) { return away[l] < away[r]; });
			if (away[best] < 1e8f) return best;
		}
		double total = 0;
		std::array<double, 16> weight{};
		const size_t count = std::min(from.next.size(), weight.size());
		for (size_t i = 0; i < count; i++)
		{
			const Link& turn = map.links[from.next[i]];
			const Link& to = map.links[turn.to];
			double w = turn.kind == Turn::Straight ? 1.5 : turn.kind == Turn::UTurn ? 0.01 : 0.7;
			// Most drivers stay on roads as busy as the one they are on.
			const double busy = density ? density(to) : 1;
			w *= std::max(0.02, busy);
			if (a.shape.kind == Kind::Truck && turn.slowest < 4.5) w *= 0.25;
			weight[i] = w;
			total += w;
		}
		double pick = random.next() * total;
		for (size_t i = 0; i < count; i++)
			if ((pick -= weight[i]) <= 0) return from.next[i];
		return from.next[count - 1];
	}

	void Traffic::extendPlan(Agent& a)
	{
		while (a.planned < Agent::Ahead - 1)
		{
			const int last = a.planned ? a.plan[a.planned - 1] : a.link;
			const Link& link = map.links[last];
			if (link.next.empty()) return;
			a.plan[a.planned++] = link.turn || link.tram ? link.next[0] : chooseTurn(a, last);
		}
	}

	int Traffic::add(const Shape& shape, int link, double s, double v)
	{
		int slot = -1;
		for (size_t i = 0; i < agents.size() && slot < 0; i++)
			if (!agents[i].active) slot = static_cast<int>(i);
		if (slot < 0) return -1;
		Agent& a = agents[slot];
		a = Agent();
		a.active = true;
		a.serial = ++serials;
		a.shape = shape;
		a.paint = static_cast<uint32_t>(random.next() * 4294967295.0);
		const bool heavy = shape.kind != Kind::Car;
		a.pace = random.range(0.82, 1.12) * (heavy ? 0.86 : 1);
		a.headway = random.range(1.0, 1.7);
		a.patience = random.range(0.6, 1.5);
		a.link = link;
		a.s = s;
		a.v = v;
		a.honked = time;
		extendPlan(a);
		place(a, true);
		return slot;
	}

	void Traffic::remove(int index)
	{
		release(index);
		agents[index].active = false;
	}

	void Traffic::release(int i)
	{
		Agent& a = agents[i];
		if (a.grant < 0) return;
		auto& list = holders[a.grant];
		list.erase(std::remove(list.begin(), list.end(), i), list.end());
		a.grant = -1;
	}

	void Traffic::setBody(int index, bool on_)
	{
		Agent& a = agents[index];
		a.body = on_;
		a.bodyPose = a.pose;
		a.bodySpeed = a.v;
		if (on_) return;
		// Carry on from wherever the chassis ended up.
		const Vec c = heading(a.pose.yaw) * (a.shape.base * 0.5);
		a.front = a.pose.at + c;
		a.rear = a.pose.at - c;
	}

	void Traffic::clearRoad(const Vec& p, double range)
	{
		for (size_t i = 0; i < agents.size(); i++)
			if (agents[i].active && dist2(agents[i].pose.at, p) < range * range) remove(static_cast<int>(i));
	}

	/** Set the chassis from the path. */
	void Traffic::place(Agent& a, bool fresh)
	{
		const double half = a.shape.base * 0.5;
		const auto point = [&](double ahead) {
			int link = a.link, step = 0;
			double s = a.s + ahead;
			while (s > map.links[link].curve.length && step < a.planned)
			{
				// The rails end here. The way back starts from the other cab.
				if (map.links[link].tram && !map.links[link].turn && !map.links[a.plan[step]].turn) break;
				s -= map.links[link].curve.length;
				link = a.plan[step++];
			}
			const Pose p = map.links[link].curve.sample(s);
			Vec q = local(p, 0, a.off);
			q.z = p.at.z;
			return q;
		};
		a.front = point(half);
		if (fresh) a.rear = point(-half);
		Vec d = a.rear - a.front;
		const double len = std::max(0.01, std::sqrt(d.x * d.x + d.y * d.y));
		// On a slope the axles are at different heights. Take each from the road.
		const double rise = map.links[a.link].curve.sample(a.s - half).at.z;
		a.rear = { a.front.x + d.x / len * a.shape.base, a.front.y + d.y / len * a.shape.base, rise };
		a.pose.at = (a.front + a.rear) * 0.5;
		const double yaw = bearing(a.rear, a.front);
		a.pose.yaw = yaw;
	}

	void Traffic::report(Agent& a, Sound sound)
	{
		if (sound == Sound::Horn || sound == Sound::LongHorn)
		{
			if (time < a.honked) return;
			a.honked = time + (sound == Sound::LongHorn ? 3.5 : 2.2) + random.next() * 2;
			stats.horns++;
		}
		if (onSound) onSound(a, sound);
	}

	double Traffic::clearTime(const Agent& a, double metres) const
	{
		const double pull = a.shape.pull * 0.85;
		const double reach = std::max(a.v, 7.0);
		// Accelerate to a junction speed, then hold it.
		const double ramp = (reach * reach - a.v * a.v) / (2 * pull);
		if (ramp >= metres) return (std::sqrt(a.v * a.v + 2 * pull * metres) - a.v) / pull;
		return (reach - a.v) / pull + (metres - ramp) / reach;
	}

	Traffic::Lead Traffic::leader(int i, double look) const
	{
		const Agent& a = agents[i];
		Lead lead;
		double base = -a.s;
		int link = a.link;
		const auto consider = [&](int j, double centre) {
			const Agent& b = agents[j];
			const double gap = centre - (a.nose() + b.nose());
			if (gap >= lead.gap) return;
			lead.gap = gap;
			lead.speed = b.v;
			lead.parked = b.dead || b.held || (b.shape.kind == Kind::Bus && b.dwell > 2.5);
			lead.bus = b.shape.kind == Kind::Bus;
			lead.person = false;
			lead.side = b.off;
			lead.half = b.shape.width * 0.5;
			lead.length = b.shape.length;
		};
		// Half way across, the car in the old lane still matters.
		if (a.shadow >= 0)
		{
			const double s = a.s / map.links[a.link].curve.length * map.links[a.shadow].curve.length;
			const double lane = std::fabs(map.links[a.shadow].offset - map.links[a.link].offset);
			for (const Entry& e : on[a.shadow])
				if (e.agent != i && e.s > s && lane - std::fabs(a.off) < (a.shape.width + agents[e.agent].shape.width) * 0.5 + 0.25) consider(e.agent, e.s - s);
		}
		for (int step = 0; step <= a.planned; step++)
		{
			for (const Entry& e : on[link])
			{
				if (e.agent == i) continue;
				const double ahead = base + e.s;
				if (ahead > 0 || (step == 0 && ahead == 0 && e.agent < i)) consider(e.agent, ahead);
			}
			// Someone who has just taken another way out still has their tail in our lane.
			if (!map.links[link].turn)
				for (int turn : map.links[link].next)
				{
					if (step < a.planned && turn == a.plan[step]) continue;
					for (const Entry& e : on[turn])
						if (e.s - agents[e.agent].nose() < 5) consider(e.agent, base + map.links[link].curve.length + e.s);
				}
			base += map.links[link].curve.length;
			if (lead.gap < Far || base > look || step == a.planned) break;
			link = a.plan[step];
		}
		return lead;
	}

	Traffic::Lead Traffic::obstruction(const Agent& a, double look) const
	{
		Lead lead;
		const Vec nose = heading(a.pose.yaw);
		const double reach = look + 6;
		for (const Obstacle& o : obstacles)
		{
			const Vec d = o.box.at - a.pose.at;
			if (d.x * d.x + d.y * d.y > reach * reach || std::fabs(o.box.at.z - a.pose.at.z) > 4) continue;
			if (dot(d, nose) < -a.nose() * 0.5) continue;
			// Measure along the path, not the bonnet, so a parked car around the corner is seen in time.
			double base = -a.s, along = Far, side = Far, yaw = 0;
			int link = a.link;
			for (int step = 0; step <= a.planned && base < look; step++)
			{
				const Curve& c = map.links[link].curve;
				double across = 0;
				const double s = c.project(o.box.at, step ? 0 : std::max(0.0, a.s - 1), c.length, &across);
				if (s >= -0.5 && s <= c.length + 0.5 && std::fabs(across) < std::fabs(side))
				{
					side = across;
					along = base + s;
					yaw = c.sample(clamp(s, 0, c.length)).yaw;
				}
				base += c.length;
				if (step < a.planned) link = a.plan[step];
			}
			if (along >= Far || along < -a.nose() * 0.4) continue;
			const double rel = o.box.yaw - yaw;
			const double c = std::fabs(std::cos(rel)), n = std::fabs(std::sin(rel));
			const double halfLong = (o.box.length * c + o.box.width * n) * 0.5;
			const double halfSide = (o.box.length * n + o.box.width * c) * 0.5;
			const Vec tangent = heading(yaw), right = rightOf(yaw);
			const double drift = dot(o.velocity, right), closing = dot(o.velocity, tangent);
			// Where our own body will be by then: still easing across, or already settled.
			const double settle = clamp(along / std::max(4.0, a.v * 1.6), 0, 1);
			const double mine = mix(a.off, a.goal, settle);
			double margin = o.person ? 0.25 : 0.22;
			double lateral = side - mine;
			const double arrive = clamp((along - a.nose()) / std::max(2.0, a.v), 0, 2.4);
			const double later = lateral + drift * arrive;
			// Someone stepping towards the lane counts before they are in it.
			if (o.person && later * lateral < 0) lateral = 0;
			else if (std::fabs(later) < std::fabs(lateral)) lateral = later;
			if (std::fabs(lateral) > halfSide + a.shape.width * 0.5 + margin) continue;
			const double gap = along - a.nose() - halfLong;
			if (gap >= lead.gap) continue;
			lead.gap = gap;
			lead.speed = std::max(-6.0, closing);
			lead.parked = o.parked;
			lead.person = o.person;
			lead.player = o.id == 0;
			lead.side = side;
			lead.half = halfSide;
			lead.length = halfLong * 2;
		}
		return lead;
	}

	double Traffic::curveSpeed(const Agent& a, double look, double braking) const
	{
		double base = -a.s, best = Far;
		int link = a.link;
		const double nerve = std::sqrt(a.pace) * (a.shape.kind == Kind::Car ? 1 : 0.78) * (1 - 0.12 * rain);
		for (int step = 0; step <= a.planned; step++)
		{
			const Link& l = map.links[link];
			if (l.slowest < 25)
				for (size_t i = 0; i < l.comfortable.size(); i++)
				{
					const double ahead = base + l.curve.at[i];
					if (ahead < -a.nose() || ahead > look || l.comfortable[i] >= Far) continue;
					best = std::min(best, brakeSpeed(ahead - 1, l.comfortable[i] * nerve, braking));
				}
			base += l.curve.length;
			if (base > look || step == a.planned) break;
			link = a.plan[step];
		}
		return best;
	}

	bool Traffic::stopLight(const Link& turn) const
	{
		const Light light = map.light(turn.end, turn.northSouth, time);
		return light == Light::Red || light == Light::Amber;
	}

	bool Traffic::sirenCrossing(const Agent& a, const Node& node) const
	{
		for (const Siren& p : sirens)
		{
			if (p.speed < 4) continue;
			const Vec d = node.at - p.pose.at;
			const double away = std::sqrt(d.x * d.x + d.y * d.y);
			if (away > p.speed * 3.2 + 14) continue;
			// Behind us in our own street is a matter of pulling over, not of stopping at the line.
			if (std::cos(p.pose.yaw - a.pose.yaw) > 0.6) continue;
			if (dot(d, heading(p.pose.yaw)) > -10) return true;
		}
		return false;
	}

	/** Lights, room on the far side, then everybody whose path crosses ours. */
	bool Traffic::mayEnter(int i, int turnId, double toLine)
	{
		Agent& a = agents[i];
		const Link& turn = map.links[turnId];
		const Node& node = map.nodes[turn.end];
		a.noRoom = false;
		const Light light = map.light(turn.end, turn.northSouth, time);
		if (light == Light::Red) return false;
		const double needed = a.v * a.v / (2 * std::max(0.3, toLine));
		if (light == Light::Amber && needed < 4.2) return false;
		if (sirenCrossing(a, node) && needed < 4.5) return false;

		// Keep the junction clear.
		double room = Far;
		for (const Entry& e : on[turn.to])
		{
			if (e.agent == i) continue;
			const Agent& b = agents[e.agent];
			if (b.v < 3.5) room = std::min(room, e.s - b.nose());
		}
		if (room < Far)
		{
			for (const Entry& e : on[turnId])
				if (e.agent != i) room -= agents[e.agent].shape.length + standGap;
			for (int h : holders[turnId])
				if (h != i && agents[h].link == a.link) room -= agents[h].shape.length + standGap;
			if (room < a.shape.length + 2.4 && needed < 5)
			{
				a.noRoom = true;
				return false;
			}
		}

		const bool lights = light != Light::None;
		const bool insisting = a.waited > (lights ? 24 : 9) * a.patience;
		for (const Conflict& c : turn.conflicts)
		{
			const Link& other = map.links[c.other];
			const double clearing = clearTime(a, toLine + c.exit + a.shape.length) + 0.5;
			for (int h : holders[c.other])
			{
				if (h == i) continue;
				const Agent& b = agents[h];
				if (b.link == a.link && b.s < a.s) continue;
				const double centre = b.link == c.other ? b.s
					: b.link == other.from ? b.s - map.links[other.from].curve.length
					: other.curve.length + b.s;
				if (centre - b.nose() < c.theirExit + 0.6) return false;
			}
			if (other.from == turn.from) continue;
			// The first car still waiting at that line.
			const Link& approach = map.links[other.from];
			int first = -1;
			for (const Entry& e : on[other.from])
				if (first < 0 || e.s > agents[first].s) first = agents[e.agent].link == other.from ? e.agent : first;
			if (first < 0) continue;
			const Agent& b = agents[first];
			if (!b.planned || b.plan[0] != c.other || b.grant == c.other || b.dead || b.held || b.noRoom) continue;
			const double theirs = std::max(0.0, approach.curve.length - b.s - b.nose());
			const bool theyInsist = b.waited > (lights ? 24 : 9) * b.patience;
			bool yield;
			if (lights)
			{
				const Light seen = map.light(turn.end, other.northSouth, time);
				if (seen != Light::Green) continue;
				// Turning left gives way to whoever comes the other way. A tram gives way to nobody.
				const auto order = [](const Link& l) { return l.tram ? 0 : l.kind == Turn::Straight ? 1 : l.kind == Turn::Right ? 2 : 3; };
				yield = order(turn) > order(other) || (order(turn) == order(other) && a.arrived > b.arrived);
			}
			else if (turn.rank != other.rank) yield = turn.rank > other.rank;
			else yield = a.arrived > b.arrived || (a.arrived == b.arrived && i > first);
			if (insisting && !other.tram && !turn.tram) yield = theyInsist && b.waited > a.waited;
			else if (theyInsist && !turn.tram) yield = true;
			if (!yield) continue;
			const double eta = b.v < 1 ? 1.2 + std::sqrt(2 * theirs / b.shape.pull) : theirs / std::max(2.0, b.v);
			if (eta < clearing) return false;
		}
		return true;
	}

	bool Traffic::roomAt(int link, double s, double length, double margin, int except) const
	{
		for (const Entry& e : on[link])
			if (e.agent != except && std::fabs(e.s - s) < (agents[e.agent].shape.length + length) * 0.5 + margin) return false;
		return true;
	}

	bool Traffic::changeLane(int i, int lane, bool pushy)
	{
		Agent& a = agents[i];
		if (lane < 0 || a.shadow >= 0 || a.body || time < a.laneWait) return false;
		const Link& from = map.links[a.link];
		const Link& to = map.links[lane];
		if (from.curve.length - a.s < std::max(16.0, a.v * 2.6) + a.nose() || a.s < a.nose()) return false;
		const double s = a.s / from.curve.length * to.curve.length;
		// Room to steer out from behind whoever is in front.
		for (const Entry& e : on[a.link])
			if (e.s > a.s && e.s - a.s - a.nose() - agents[e.agent].nose() < 5.5 + std::max(0.0, a.v - agents[e.agent].v) * 1.2) return false;
		for (const Entry& e : on[lane])
		{
			const Agent& b = agents[e.agent];
			const double gap = std::fabs(e.s - s) - a.nose() - b.nose();
			const double need = e.s > s ? 2.2 + std::max(0.0, a.v - b.v) * 1.6 + a.v * 0.35
				: (pushy ? 1.2 : 2.2) + std::max(0.0, b.v - a.v) * 1.9 + b.v * (pushy ? 0.35 : 0.7);
			if (gap < need) return false;
		}
		for (const Obstacle& o : obstacles)
		{
			double side = 0;
			const double at = to.curve.project(o.box.at, 0, to.curve.length, &side);
			if (std::fabs(side) < o.box.width * 0.5 + a.shape.width * 0.5 + 0.2 && at > s - a.nose() - 2 - o.box.length * 0.5 &&
				at < s + a.nose() + o.box.length * 0.5 + std::max(14.0, a.v * 2.2))
				return false;
		}
		double side = 0;
		to.curve.project(a.pose.at, 0, to.curve.length, &side);
		release(i);
		a.shadow = a.link;
		a.link = lane;
		a.s = s;
		a.off = side;
		a.goal = 0;
		a.planned = 0;
		a.passUntil = -1;
		a.laneWait = time + 5 + random.next() * 4;
		a.indicator = side > 0 ? -1 : 1;
		extendPlan(a);
		stats.laneChanges++;
		return true;
	}

	/** Around a parked car on a road with one lane each way, if nobody is coming. */
	bool Traffic::passThrough(int i, const Lead& lead)
	{
		Agent& a = agents[i];
		const Link& link = map.links[a.link];
		if (link.turn || link.tram || a.passUntil >= 0) return false;
		const double past = a.s + a.nose() + lead.gap + lead.length + a.shape.length * 0.5 + 1.5;
		if (past > link.curve.length - a.nose() - 3) return false;
		// Prefer the side with room, then the least detour.
		const double left = lead.side - lead.half - a.shape.width * 0.5 - 0.55;
		const double right = lead.side + lead.half + a.shape.width * 0.5 + 0.55;
		const double kerb = map.classes[link.cls].half - link.offset - a.shape.width * 0.5 - 0.15;
		if (right <= kerb && right < std::fabs(left))
		{
			a.goal = right;
			a.passUntil = past;
			return true;
		}
		if (left < -2 * link.offset - 1.2) return false;
		if (left < -link.offset + a.shape.width * 0.5 && link.oncoming >= 0)
		{
			const Link& facing = map.links[link.oncoming];
			const double from = a.s - 2, until = past + 6;
			const double busy = clearTime(a, past - a.s + 4) + 1.5;
			for (const Entry& e : on[link.oncoming])
			{
				const Agent& b = agents[e.agent];
				// Their distance measured our way.
				const double at = link.curve.length - e.s / facing.curve.length * link.curve.length;
				if (at + b.nose() < from) continue;
				if (at - b.nose() < until + b.v * busy) return false;
			}
			for (const Obstacle& o : obstacles)
			{
				double side = 0;
				const double at = link.curve.project(o.box.at, 0, link.curve.length, &side);
				if (at > a.s && at < until + 20 && std::fabs(side - left) < (o.box.width + a.shape.width) * 0.5 + 0.3) return false;
			}
		}
		a.goal = left;
		a.passUntil = past;
		stats.passes++;
		return true;
	}

	/** Brakes for a stop and opens the doors there. Returns the pedal. */
	double Traffic::callAt(Agent& a, const Stop& stop, int index_, double want, double dwell)
	{
		const double gap = stop.at - a.nose() - a.s;
		if (stop.link != a.link || gap < -2 || a.nextStop == index_) return Far;
		if (gap < 1.1 && a.v < 0.35)
		{
			a.dwell = dwell + random.next() * 5;
			a.nextStop = index_;
		}
		return follow(a.v, want, std::max(0.05, gap + standGap - 0.3), a.v, 0.3, a.shape.pull, 1.4);
	}

	void Traffic::think(int i, double dt)
	{
		Agent& a = agents[i];
		const Link& link = map.links[a.link];
		const double ease = (a.shape.kind == Kind::Car ? 2.6 : 1.9) * (1 - 0.25 * rain);
		const double headway = a.headway * (1 + 0.45 * rain);
		const double look = clamp(a.v * a.v / (2 * ease) + a.v * 1.6 + 14, 18, 95);

		if (a.dead || (blackout && a.shape.kind == Kind::Tram))
		{
			a.a = a.v > 0 ? -3 : 0;
			a.wish = 0;
			a.braking = true;
			return;
		}

		double want = std::min(link.speed * a.pace, a.shape.top * 0.8) * (1 - 0.14 * rain);
		if (a.planned > 1) want = std::min(want, brakeSpeed(link.curve.length - a.s, map.links[a.plan[0]].speed * a.pace, 1.5));
		want = std::min(want, curveSpeed(a, look, ease * 0.8));
		if (std::fabs(a.off - a.goal) > 0.6 && a.shadow < 0) want = std::min(want, link.tram ? 4.0 : 7.5);
		if (a.passUntil >= 0) want = std::min(want, 6.5);

		double acc = follow(a.v, want, Far, 0, headway, a.shape.pull, ease);

		// The stop line.
		int turn = -1;
		double toLine = Far;
		if (!link.turn && a.planned)
		{
			toLine = link.curve.length - a.s - a.nose() - lineGap;
			turn = a.plan[0];
		}
		const bool crossing = turn >= 0 && map.links[turn].turn;
		bool queued = false;
		a.indicator = a.shadow >= 0 ? a.indicator : 0;
		if (crossing && toLine < 45) a.indicator = map.links[turn].kind == Turn::Left ? -1 : map.links[turn].kind == Turn::Right ? 1 : 0;
		else if (a.link >= 0 && link.turn) a.indicator = link.kind == Turn::Left ? -1 : link.kind == Turn::Right ? 1 : 0;

		const Lead car = leader(i, look);
		if (crossing && toLine > -0.8)
		{
			// Everyone in the queue ahead has to go first.
			const bool front = car.gap > toLine + 1;
			if (front && !a.arrived && toLine < 30) a.arrived = time;
			const double commit = a.v * a.v / (2 * ease) + a.v * 0.9 + 3;
			if (a.grant != turn)
			{
				release(i);
				if (toLine < commit + 12)
				{
					if (front && toLine < commit && mayEnter(i, turn, toLine))
					{
						a.grant = turn;
						holders[turn].push_back(i);
					}
					else
					{
						const double hold = follow(a.v, want, std::max(0.05, toLine + standGap - 0.4), a.v, 0.35, a.shape.pull, ease);
						acc = std::min(acc, toLine < 0.25 ? -4.0 : hold);
						queued = true;
					}
				}
			}
			else if (toLine > 0 && a.v * a.v / (2 * std::max(0.2, toLine)) < 4.2 && stopLight(map.links[turn]))
			{
				// Too slow to make it. Give the way back.
				release(i);
				acc = std::min(acc, toLine < 0.5 ? -5.0 : follow(a.v, want, toLine + standGap - 0.4, a.v, 0.2, a.shape.pull, ease));
				queued = true;
			}
			a.waited = front && a.v < 0.6 ? a.waited + dt : a.v > 3 ? 0 : a.waited;
		}
		else if (link.turn) a.waited = 0;

		if (car.gap < look + 10)
		{
			acc = std::min(acc, follow(a.v, want, car.gap, a.v - car.speed, headway, a.shape.pull, ease));
			// A slow lorry in front and an empty lane beside it.
			if (!car.parked && a.v > 3 && car.speed < want - 2.5 && car.gap < 26 && random.next() < dt * 0.4)
				changeLane(i, link.inner >= 0 && link.outer < 0 ? link.inner : link.outer, false);
		}

		const Lead thing = obstruction(a, look);
		a.swerve = std::max(0.0, a.swerve - dt);
		Lead parked = car.parked ? car : Lead();
		if (thing.gap < look)
		{
			const double closing = a.v - thing.speed;
			// Emergency stops use the whole pedal, not a comfortable one.
			const double needed = closing > 0 ? closing * closing / (2 * std::max(0.3, thing.gap - 0.9)) : 0;
			acc = std::min(acc, follow(a.v, want, thing.gap, closing, thing.person ? 0.5 : headway * 0.8, a.shape.pull, ease));
			if (needed > 3.4) acc = std::min(acc, -std::min(hardBrake, needed * 1.15));
			if (needed > 5 && a.v > 5)
			{
				report(a, Sound::Horn);
				if (a.swerve <= 0) report(a, Sound::Brakes);
				a.swerve = 1.2;
			}
			if (thing.parked && thing.gap < parked.gap) parked = thing;
			if (thing.gap < 6 && a.v < 1 && !queued)
			{
				a.blocked += dt;
				a.anger += dt * 0.12 / a.patience;
				if (a.blocked > 1.8 * a.patience) report(a, a.anger > 0.8 ? Sound::LongHorn : Sound::Horn);
				if (a.anger > 0.9 && a.blocked > 4 && random.next() < dt * 0.25) report(a, Sound::Shout);
			}
		}
		else a.anger = std::max(0.0, a.anger - dt * 0.05);
		if (a.v > 1.5) a.blocked = 0;

		// Around whatever is not going to move, including a person who has stood there long enough to be rude.
		if (thing.person && a.blocked > 7 * a.patience) parked = thing;
		if (parked.gap < std::max(24.0, a.v * 2.4) && parked.gap > 0.6 && a.passUntil < 0 && !queued)
		{
			if (!changeLane(i, link.inner, true) && !changeLane(i, link.outer, true) && link.inner < 0) passThrough(i, parked);
			if (a.shadow < 0 && a.passUntil < 0)
			{
				// Wait with room to steer out.
				acc = std::min(acc, parked.gap < 6.2 ? -2.5 : follow(a.v, want, parked.gap - 5, a.v, 0.5, a.shape.pull, ease));
				if (a.v < 1.5)
				{
					a.blocked += dt;
					a.laneWait = std::min(a.laneWait, time);
					if (a.blocked > 12 && link.inner >= 0 && !parked.bus) passThrough(i, parked);
				}
			}
		}
		if (a.passUntil >= 0 && (a.s > a.passUntil || link.turn))
		{
			a.passUntil = -1;
			a.goal = 0;
		}

		// Let a siren through.
		if (!link.tram && a.passUntil < 0)
		{
			double shy = 0;
			for (const Siren& p : sirens)
			{
				const Vec d = a.pose.at - p.pose.at;
				if (p.speed < 4 || dot(d, d) > 70 * 70 || std::cos(p.pose.yaw - a.pose.yaw) < 0.8) continue;
				const double ahead = dot(d, heading(p.pose.yaw)), side = dot(d, rightOf(p.pose.yaw));
				if (ahead < 2 || ahead > 18 + p.speed * 1.48 || std::fabs(side) > 3.4) continue;
				if (link.outer >= 0 && changeLane(i, link.outer, false)) break;
				shy = std::max(0.0, map.classes[link.cls].half - link.offset - a.shape.width * 0.5 - 0.35);
				if (link.outer >= 0) shy = std::min(shy, 0.5);
				if (!link.turn) want *= 0.55;
				acc = std::min(acc, follow(a.v, std::max(3.0, want), Far, 0, headway, a.shape.pull, ease));
			}
			if (a.shadow < 0) a.goal = shy;
		}

		// Trams and buses call at their stops.
		if (a.dwell > 0)
		{
			a.dwell -= dt;
			acc = a.v > 0.05 ? -2 : 0;
			if (a.dwell <= 0)
			{
				if (link.tram) report(a, Sound::Bell);
				else if (a.shape.kind == Kind::Bus) sendBus(a);
			}
		}
		else if (link.tram)
			for (size_t n = 0; n < map.tramStops.size(); n++)
			{
				const int before = a.nextStop;
				acc = std::min(acc, callAt(a, map.tramStops[n], static_cast<int>(n), want, 7));
				stats.tramCalls += a.nextStop != before;
				// At the end of the line the driver changes cabs once the other track is free.
				if (a.dwell > 0 || !a.planned || map.links[a.plan[0]].turn || link.curve.length - a.s - a.nose() > 2 || a.v > 0.1) continue;
				if (roomAt(a.plan[0], a.nose() + 1, a.shape.length, 8, i)) a.s = link.curve.length;
				acc = 0;
			}
		else if (a.shape.kind == Kind::Bus && a.target >= 0 && !link.turn && a.shadow < 0)
		{
			const BusStop& bus = map.busStops[a.target];
			const Stop& stop = bus.stop;
			if (a.link == stop.link && stop.at > a.s + a.nose() - 2)
			{
				// Pull in close to the kerb.
				const double gap = stop.at - a.nose() - a.s;
				if (gap < 24) a.goal = std::max(0.0, map.classes[link.cls].half - link.offset - a.shape.width * 0.5 - 0.25);
				const int before = a.nextStop;
				acc = std::min(acc, callAt(a, stop, a.target, want, 10));
				a.indicator = 1;
				stats.busCalls += a.nextStop != before;
			}
			else
			{
				a.nextStop = -1;
				// Get over in time for the turn or the stop.
				const auto cost = [&](int l)
				{
					if (l < 0) return 1e9f;
					if (l == stop.link && stop.at > a.s + 20) return 0.0f;
					float best = 1e9f;
					for (const int n : map.links[l].next) best = std::min(best, bus.away[n]);
					return best;
				};
				const float here = cost(a.link);
				for (const int l : { link.outer, link.inner })
					if (l >= 0 && cost(l) + 20 < here && changeLane(i, l, true)) break;
			}
		}
		if (a.held) acc = a.v > 0 ? -4 : 0;
		if (a.v < 0.02 && acc < 0) acc = 0;

		// Nobody stamps on the pedal unless they must.
		const double jerk = acc < -4 ? 60 : 9;
		a.a = a.a + clamp(acc - a.a, -jerk * dt, jerk * dt);
		a.braking = a.a < -0.6 || (a.v < 0.3 && acc < 0.2);
		a.wish = clamp(a.v + a.a * 0.7, 0, want + 1);
		if (a.wish < 0.35 && acc <= 0.05) a.wish = 0;
	}

	void Traffic::move(int i, double dt)
	{
		Agent& a = agents[i];
		const double before = a.s;
		if (a.body)
		{
			a.v = std::max(0.0, a.bodySpeed);
			a.pose = a.bodyPose;
			const Curve& c = map.links[a.link].curve;
			double side = 0;
			const double s = c.project(a.pose.at, a.s - 6, a.s + 12, &side);
			// A shove sideways must not send the driver back down the street.
			a.s = clamp(s, a.s - 1, a.s + 3);
			a.off = side;
			a.front = local(a.pose, a.shape.base * 0.5, 0);
			a.rear = local(a.pose, -a.shape.base * 0.5, 0);
		}
		else
		{
			const Link& link0 = map.links[a.link];
			double v = std::max(0.0, a.v + a.a * dt);
			// Stand still instead of creeping into the bumper ahead.
			if (v < 0.06 && a.a < 0.12) v = 0;
			a.s += (a.v + v) * 0.5 * dt;
			a.v = v;
			// Sideways only while rolling, at the angle of a real lane change.
			const double most = link0.tram ? a.v * 0.1 : std::min(1.6, a.v * 0.5);
			const double wanted = clamp((a.goal - a.off) * 1.5, -most, most);
			a.drift += clamp(wanted - a.drift, -2.6 * dt, 2.6 * dt);
			if (a.v < 0.05) a.drift = 0;
			a.off += a.drift * dt;
		}
		stats.metres += std::max(0.0, a.s - before);
		// The tail swings through the old lane until the car is straight again.
		if (a.shadow >= 0 && std::fabs(a.off) < 1.1 && std::fabs(wrap(a.pose.yaw - map.links[a.link].curve.sample(a.s).yaw)) < 0.09) a.shadow = -1;

		const Link* link = &map.links[a.link];
		if (!link->turn && a.planned && map.links[a.plan[0]].turn && !a.redCounted && a.s + a.nose() > link->curve.length + 0.4)
		{
			a.redCounted = true;
			const Link& turn = map.links[a.plan[0]];
			if (map.light(turn.end, turn.northSouth, time) == Light::Red) stats.redLights++;
		}
		while (a.s >= link->curve.length && a.planned)
		{
			const bool reverse = link->tram && !link->turn && !map.links[a.plan[0]].turn;
			a.s -= link->curve.length;
			a.link = a.plan[0];
			for (int n = 1; n < a.planned; n++) a.plan[n - 1] = a.plan[n];
			a.planned--;
			a.passUntil = -1;
			a.shadow = -1;
			link = &map.links[a.link];
			if (!link->turn)
			{
				a.arrived = 0;
				a.waited = 0;
				a.redCounted = false;
			}
			if (reverse)
			{
				// The driver changes ends. The far track is a lane's width across.
				std::swap(a.front, a.rear);
				double side = 0;
				a.s = clamp(link->curve.project(a.pose.at, 0, link->curve.length, &side), 0, link->curve.length);
				a.off = side;
				a.goal = 0;
				a.v = 0;
			}
			extendPlan(a);
		}
		// Let go of the junction once the tail is out of it.
		if (a.grant >= 0 && a.link != a.grant && a.link == map.links[a.grant].to && a.s - a.nose() > 0.4) release(i);

		if (!a.body)
		{
			const double yaw = a.pose.yaw;
			place(a, false);
			const double turned = wrap(a.pose.yaw - yaw);
			if (a.v > 0.3 && dt > 0) a.wheel = mix(a.wheel, clamp(std::atan(turned / dt / a.v * a.shape.base), -0.7, 0.7), clamp(dt * 10, 0, 1));
		}
		// The driver looks further ahead the faster it goes.
		{
			const double ahead = clamp(3 + a.v * 0.55, 4, 14);
			int at = a.link, step = 0;
			double s = a.s + ahead;
			while (s > map.links[at].curve.length && step < a.planned)
			{
				s -= map.links[at].curve.length;
				at = a.plan[step++];
			}
			a.aim = local(map.links[at].curve.sample(s), 0, a.goal);
		}
		a.standing = a.v < 0.2 && !a.dead && !a.held && a.dwell <= 0 ? a.standing + dt : 0;
		stats.longestWait = std::max(stats.longestWait, a.standing);
		stats.agentSeconds += dt;
		stats.speedSum += a.v * dt;
	}

	void Traffic::countCollisions()
	{
		std::vector<std::pair<uint32_t, uint32_t>> now;
		for (size_t i = 0; i < agents.size(); i++)
		{
			const Agent& a = agents[i];
			if (!a.active) continue;
			for (size_t j = i + 1; j < agents.size(); j++)
			{
				const Agent& b = agents[j];
				if (!b.active || dist2(a.pose.at, b.pose.at) > 260) continue;
				if (std::fabs(a.pose.at.z - b.pose.at.z) > 3 || !overlap(a.box(), b.box(), -0.12)) continue;
				const auto pair = std::make_pair(a.serial, b.serial);
				now.push_back(pair);
				if (std::find(touching.begin(), touching.end(), pair) != touching.end()) continue;
				stats.collisions++;
				if (onCollision) onCollision(a, b);
			}
		}
		touching.swap(now);
	}

	void Traffic::sendBus(Agent& a)
	{
		const int count = static_cast<int>(map.busStops.size());
		const int last = a.target;
		a.target = -1;
		if (!count) return;
		if (last >= 0)
			for (int k = 1; k < count && a.target < 0; k++)
				if (map.busStops[(last + k) % count].line == map.busStops[last].line) a.target = (last + k) % count;
		double best = Far;
		// Out of the depot, make for the stop nearest the player, so somebody sees it call.
		if (a.target < 0)
			for (int k = 0; k < count; k++)
			{
				const double d = dist(map.busStops[k].at, focus) + map.busStops[k].away[a.link] * 0.2;
				if (k != last && d < best) best = d, a.target = k;
			}
		a.planned = 0;
		extendPlan(a);
	}

	void Traffic::spawnBus(bool initial)
	{
		if (map.busStops.empty()) return;
		int running = 0;
		for (const Agent& a : agents) running += a.active && a.shape.kind == Kind::Bus;
		if (running >= buses) return;
		const Shape shape = busShape();
		spawnOne(initial, &shape);
	}

	bool Traffic::spawnOne(bool initial, const Shape* only)
	{
		if (fleet.empty()) return false;
		map.around(focus, radius, scratch);
		if (scratch.empty()) return false;
		double total = 0;
		std::vector<double> sum;
		sum.reserve(scratch.size());
		for (int id : scratch)
		{
			const Link& link = map.links[id];
			total += link.turn || link.tram ? 0 : link.curve.length * (density ? density(link) : 1);
			sum.push_back(total);
		}
		if (total <= 0) return false;
		for (int attempt = 0; attempt < 12; attempt++)
		{
			const double pick = random.next() * total;
			const size_t n = std::lower_bound(sum.begin(), sum.end(), pick) - sum.begin();
			const int id = scratch[std::min(n, scratch.size() - 1)];
			const Link& link = map.links[id];
			if (link.turn || link.tram) continue;
			double weights = 0;
			for (const Shape& f : fleet) weights += f.weight;
			double roll = random.next() * weights;
			const Shape* shape = only ? only : &fleet.back();
			for (const Shape& f : fleet)
				if (!only && (roll -= f.weight) <= 0)
				{
					shape = &f;
					break;
				}
			// Buses keep to the streets with a kerb lane.
			if (only && (link.outer >= 0 || link.count < 2) && attempt < 9) continue;
			const double margin = shape->length * 0.5 + 3;
			if (link.curve.length < margin * 2 + 4) continue;
			const double s = random.range(margin, link.curve.length - margin - 2);
			const Vec p = link.curve.sample(s).at;
			const double d = dist(p, focus);
			if (d > radius || d < (initial ? 14 : 45)) continue;
			if (!initial && hidden && !hidden(p, shape->height)) continue;
			if (!roomAt(id, s, shape->length, initial ? 5 : 12)) continue;
			bool free = true;
			for (const Obstacle& o : obstacles)
				if (dist2(o.box.at, p) < 13 * 13) free = false;
			if (!free) continue;
			const int slot = add(*shape, id, s, 0);
			if (slot < 0) return false;
			Agent& a = agents[slot];
			a.v = std::min(link.speed * a.pace * 0.7, brakeSpeed(link.curve.length - s - a.nose() - 3, 0, 1.6));
			if (shape->kind == Kind::Bus)
			{
				a.pace = 0.95;
				a.headway = 1.7;
				sendBus(a);
			}
			enter(id, slot, s);
			return true;
		}
		return false;
	}

	void Traffic::spawnTrams()
	{
		int running = 0;
		for (const Agent& a : agents) running += a.active && a.shape.kind == Kind::Tram;
		if (running >= trams) return;
		const Shape shape = tramShape();
		// One on each track, whatever is near.
		for (size_t i = 0; i < map.tramStops.size() && running < trams; i++)
		{
			const Stop& stop = map.tramStops[i];
			if (!roomAt(stop.link, stop.at, shape.length, 60)) continue;
			bool taken = false;
			for (const Agent& a : agents)
				if (a.active && a.shape.kind == Kind::Tram && std::fabs(map.links[a.link].curve.pts[0].x - map.links[stop.link].curve.pts[0].x) < 1) taken = true;
			const Vec p = map.links[stop.link].curve.sample(stop.at).at;
			if (taken || (time > 1 && hidden && !hidden(p, 3))) continue;
			const int slot = add(shape, stop.link, std::max(8.0, stop.at - shape.length * 0.5 - 1), 0);
			if (slot < 0) return;
			agents[slot].pace = 1;
			running++;
		}
	}

	void Traffic::fill()
	{
		index();
		spawnTrams();
		index();
		for (int i = 0; i < buses; i++) spawnBus(true);
		for (int i = 0, failed = 0; i < population && failed < 40; i++)
			if (!spawnOne(true)) failed++;
	}

	void Traffic::retire(double dt)
	{
		int count = 0;
		for (size_t i = 0; i < agents.size(); i++)
		{
			Agent& a = agents[i];
			if (!a.active) continue;
			if (a.shape.kind == Kind::Tram) continue;
			count++;
			if (a.body) continue;
			const double d = dist(a.pose.at, focus);
			if (d < radius + 25 && a.standing < 75) continue;
			if (d < radius * 1.8 && hidden && !hidden(a.pose.at, a.shape.height)) continue;
			if (d < radius + 25)
			{
				if (!hidden) continue;
				stats.recycled++;
			}
			remove(static_cast<int>(i));
			count--;
		}
		spawnWait -= dt;
		if (count >= population || spawnWait > 0) return;
		spawnOne(false);
		spawnTrams();
		if (random.next() < 0.1) spawnBus(false);
		spawnWait = count < population / 2 ? 0 : 0.1;
	}

	void Traffic::step(double dt)
	{
		time += dt;
		index();
		for (size_t i = 0; i < agents.size(); i++)
			if (agents[i].active) think(static_cast<int>(i), dt);
		for (size_t i = 0; i < agents.size(); i++)
			if (agents[i].active) move(static_cast<int>(i), dt);
		index();
		retire(dt);
		collisionWait -= dt;
		if (collisionWait <= 0)
		{
			collisionWait = 0.25;
			countCollisions();
		}
	}
}
