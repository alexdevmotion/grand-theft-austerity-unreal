#include "Militia.h"

namespace Streets
{
	namespace
	{
		constexpr double Alongside = 3.1, Cut = 2.65;
		/** A patrol car's length and a bit, so two never share a place. */
		constexpr double Elbow = 5.2;

		Vec suspectHeading(const Suspect& s, double& yaw)
		{
			yaw = s.speed() > 2.5 ? std::atan2(s.velocity.y, s.velocity.x) : s.pose.yaw;
			return heading(yaw);
		}
	}

	Militia::Militia(const StreetMap& streets, const Walls& city) : map(streets), walls(city)
	{
		aus_pursuit_init(&rules);
		aus_fire_init(&gun);
		aus_events_init(&events);
		aus_pursuit_plan(0, 0, &plan);
		for (int i = 0; i < Count; i++)
		{
			Patrol& p = units[i];
			p.kind = i < Officers ? Unit::Officer : i < FirstCruiser ? Unit::Van : Unit::Cruiser;
			if (p.kind == Unit::Officer) p.length = p.width = 0.5, p.base = 0;
			if (p.kind == Unit::Van) p.length = 5.04, p.width = 2.12, p.base = 2.9;
		}
	}

	int Militia::out(Unit kind) const
	{
		int n = 0;
		for (const Patrol& p : units) n += p.kind == kind && (p.duty == Duty::Chase || p.duty == Duty::Block);
		return n;
	}

	void Militia::drain()
	{
		// The rules clear the list on every call, so take a copy before reacting.
		const AusEvents now = events;
		for (uint32_t i = 0; i < now.count; i++)
		{
			const AusEvent& e = now.items[i];
			if (e.kind == AUS_EV_ROADBLOCK) setBlock(e.value);
			if (e.kind == AUS_EV_SPOTTED) stats.sightings++;
			if (e.kind == AUS_EV_ARREST) stats.arrests++;
			if (e.kind == AUS_EV_WANTED && e.b == 0) dismiss();
			if (e.kind == AUS_EV_WANTED && e.b > e.a)
			{
				// Whoever rang stays on the line until the first car arrives.
				witness = 14;
				rules.last_x = suspect.pose.at.x;
				rules.last_y = suspect.pose.at.y;
				rules.last_vx = suspect.velocity.x;
				rules.last_vy = suspect.velocity.y;
			}
			if (onEvent) onEvent(e);
		}
	}

	void Militia::setStars(int stars)
	{
		aus_pursuit_set_stars(&rules, stars, &events);
		drain();
	}

	void Militia::offence(uint32_t crime)
	{
		aus_pursuit_offence(&rules, crime, suspect.stage, &events);
		drain();
	}

	void Militia::calm(double seconds) { aus_pursuit_calm(&rules, seconds); }

	void Militia::detained()
	{
		aus_pursuit_detained(&rules, suspect.stage, &events);
		drain();
		dismiss();
	}

	void Militia::dismiss()
	{
		for (Patrol& p : units)
		{
			if (p.duty == Duty::Chase || p.duty == Duty::Block)
			{
				p.duty = Duty::Leave;
				p.siren = false;
				p.gone = 0;
				p.route.clear();
			}
			p.lost = false;
			p.swing = 0;
		}
		block.up = false;
	}

	void Militia::lose(int unit)
	{
		units[unit].lost = true;
		units[unit].siren = false;
		units[unit].duty = Duty::None;
	}

	void Militia::stand(int unit, const Pose& at, double stunned)
	{
		send(unit, at, 0);
		units[unit].stun = stunned;
	}

	void Militia::withdraw(int unit)
	{
		units[unit].duty = Duty::None;
		units[unit].siren = false;
		units[unit].route.clear();
	}

	void Militia::send(int unit, const Pose& at, double speed)
	{
		Patrol& p = units[unit];
		const Patrol fresh;
		const Unit kind = p.kind;
		const double length = p.length, width = p.width, base = p.base;
		const uint32_t serial = p.serial + 1;
		p = fresh;
		p.kind = kind;
		p.length = length;
		p.width = width;
		p.base = base;
		p.serial = serial;
		p.duty = Duty::Chase;
		p.pose = at;
		p.face = at.yaw;
		p.speed = speed;
		p.velocity = heading(at.yaw) * speed;
		p.siren = p.motor();
		p.aim = local(at, 8, 0);
		p.wish = speed;
		p.planned = -unit * 0.13;
		stats.deployed++;
	}

	void Militia::watch(const Pose& at, int unit)
	{
		if (units[unit].out() || units[unit].lost) return;
		send(unit, at, 0);
		units[unit].duty = Duty::Watch;
		units[unit].siren = false;
	}

	int Militia::join(const Pose& at, double speed)
	{
		for (int i = Count - 1; i >= FirstCruiser; i--)
		{
			if (units[i].out() || units[i].lost) continue;
			send(i, at, speed);
			return i;
		}
		return -1;
	}

	// ---- The beat ----

	Vec Militia::pavement(const Round& r, double ahead) const
	{
		const Edge& e = map.edges[r.edge];
		return local(e.curve.sample(clamp(r.s + ahead * r.way, 0, e.curve.length)), 0, r.side * (e.half + 1.35));
	}

	/** Round the corner on the same pavement, so they never have to cross the road. */
	void Militia::turnCorner()
	{
		const Edge& here = map.edges[round.edge];
		const Vec from = pavement(round, 0);
		Round best = round;
		double nearest = 34;
		for (const int e : map.nodes[round.way > 0 ? here.b : here.a].edges)
		{
			const Edge& next = map.edges[e];
			if (e == round.edge || next.tram || next.curve.length < 30) continue;
			const bool first = next.a == (round.way > 0 ? here.b : here.a);
			for (const double side : { -1.0, 1.0 })
			{
				Round r{ e, first ? 9.0 : next.curve.length - 9, side, first ? 1.0 : -1.0 };
				const Vec at = pavement(r, 0);
				const double d = dist(at, from);
				// The far pavement of this road is across it.
				double across = 0;
				here.curve.project(at, 0, here.curve.length, &across);
				if (d >= nearest || across * round.side < 0 || !walls.way(from, at, 0.4)) continue;
				nearest = d;
				best = r;
			}
		}
		if (nearest >= 34) round.way = -round.way;
		else round = best;
	}

	void Militia::beat(double dt)
	{
		beatWait -= dt;
		Patrol &lead = units[0], &mate = units[1];
		if (lead.duty != Duty::Beat)
		{
			if (beatWait > 0 || rules.stars > 0 || suspect.sheltered || lead.out() || mate.out()) return;
			beatWait = 2.5;
			for (int tries = 0; tries < 12; tries++)
			{
				const Vec about = suspect.pose.at + heading(random.range(-Pi, Pi)) * random.range(50, 130);
				Round r;
				r.edge = map.nearestEdge(about, &r.s, &r.side);
				if (r.edge < 0 || map.edges[r.edge].tram || map.edges[r.edge].curve.length < 40) continue;
				const std::string& name = map.classes[map.edges[r.edge].cls].name;
				if (name == "pass" || name == "service") continue;
				r.s = clamp(r.s, 10, map.edges[r.edge].curve.length - 10);
				r.side = sign(r.side);
				r.way = random.next() < 0.5 ? -1 : 1;
				const Vec at = pavement(r, 0), to = pavement(r, 5);
				if (dist(at, suspect.pose.at) < 40 || walls.hits({ at, 0, 0.7, 0.7 }, 0.2) || !walls.way(at, to, 0.4)) continue;
				if (hidden ? !hidden(at, 1.8) : walls.clear(at, suspect.pose.at)) continue;
				round = r;
				const double yaw = bearing(at, to);
				send(0, { at, yaw }, 0);
				send(1, { local({ at, yaw }, -0.5, r.side * r.way * 0.8), yaw }, 0);
				lead.duty = mate.duty = Duty::Beat;
				lead.velocity = mate.velocity = {};
				lead.speed = mate.speed = 0;
				return;
			}
			return;
		}
		const double length = map.edges[round.edge].curve.length;
		// The mark walks and they follow it.
		if (dist(lead.pose.at, pavement(round, 0)) < 4) round.s += round.way * 1.25 * dt;
		lead.stuck = lead.wish > 0.4 && dist2(lead.pose.at, lead.mark) < 0.04 * 0.04 ? lead.stuck + dt : 0;
		lead.mark = lead.pose.at;
		if (round.s < 5 || round.s > length - 5) turnCorner();
		else if (lead.stuck > 3) round.way = -round.way, lead.stuck = 0;
	}

	void Militia::lineup()
	{
		// Vans, then cruisers. The original's garage formation, metres across and behind.
		static constexpr double across[5] = { -4.1, 0, 3.8, -2.6, 2.4 }, behind[5] = { 36, 44, 39, 20, 24 };
		double yaw;
		suspectHeading(suspect, yaw);
		const Pose frame{ suspect.pose.at, yaw };
		for (int i = 0; i < 5; i++)
		{
			const int unit = i < Vans ? FirstVan + i : FirstCruiser + i - Vans;
			Pose at{ local(frame, -behind[i], across[i]), yaw };
			if (walls.hits({ at.at, yaw, units[unit].length, units[unit].width }, 0.3)) at.at = local(frame, -behind[i], across[i] * 0.4);
			if (walls.hits({ at.at, yaw, units[unit].length, units[unit].width }, 0.2)) continue;
			send(unit, at, std::min(12.0, suspect.speed()));
		}
		carWait = 2;
		footWait = 4;
	}

	void Militia::grid()
	{
		lineup();
		onGrid = true;
	}

	Vec Militia::report() const
	{
		if (rules.searching == 0 || rules.unseen < 0.2) return suspect.pose.at;
		const Vec last{ rules.last_x, rules.last_y, suspect.pose.at.z }, v{ rules.last_vx, rules.last_vy, 0 };
		return last + v * std::min(0.57, rules.unseen);
	}

	int Militia::rank(int unit) const
	{
		int r = 0;
		// Cruisers first: they are the quicker ones.
		for (int i = FirstCruiser; i < Count; i++)
		{
			if (i == unit) return r;
			r += units[i].duty == Duty::Chase;
		}
		for (int i = FirstVan; i < FirstCruiser; i++)
		{
			if (i == unit) return r;
			r += units[i].duty == Duty::Chase;
		}
		return r;
	}

	void Militia::look(double dt)
	{
		sightWait -= dt;
		if (sightWait > 0) return;
		sightWait = 0.105;
		seenNow = false;
		if (witness > 0)
		{
			witness -= 0.105;
			for (const Patrol& p : units) if (p.motor() && p.sees && dist(p.pose.at, suspect.pose.at) < 24) witness = 0;
		}
		const uint32_t driving = suspect.driving ? 1 : 0;
		for (int i = 0; i < Count; i++)
		{
			Patrol& p = units[i];
			p.sees = false;
			p.pressure = 0;
			if (p.duty != Duty::Chase && p.duty != Duty::Block) continue;
			if (p.stun > 0) continue;
			const uint32_t kind = p.kind == Unit::Officer ? AUS_UNIT_OFFICER : p.kind == Unit::Cruiser ? AUS_UNIT_CRUISER : AUS_UNIT_VAN;
			const double range = dist(p.pose.at, suspect.pose.at);
			const double facing = std::cos(wrap(bearing(p.pose.at, suspect.pose.at) - p.pose.yaw));
			if (!aus_pursuit_can_see(kind, rules.stars, driving, range, facing)) continue;
			if (!walls.clear(p.pose.at, suspect.pose.at)) continue;
			p.sees = true;
			seenNow = true;
			p.pressure = aus_pursuit_pressure(kind, rules.stars, driving, range, suspect.speed(), (p.length + suspect.length) * 0.5);
		}
		air.lit = false;
		if (air.up)
		{
			const double range = dist(air.pose.at, suspect.pose.at);
			bool open = range < 85;
			for (double t = 0.08; open && t < 1; t += 0.08)
				open = walls.roof(suspect.pose.at + (air.pose.at - suspect.pose.at) * t, 0) < air.pose.at.z * t + 1;
			air.lit = open;
			seenNow |= open && dist(air.light, suspect.pose.at) < 9;
		}
	}

	bool Militia::place(int unit)
	{
		struct Spot
		{
			Pose at;
			double score;
		};
		const Vec to = report();
		const double v = suspect.speed();
		std::vector<int> near;
		map.around(to, 130, near);
		std::vector<Spot> spots;
		const double ideal = v > 13 ? 36 : 44;
		for (int tries = 0; tries < 90 && !near.empty(); tries++)
		{
			const Link& link = map.links[near[random.index(static_cast<int>(near.size()))]];
			if (link.tram || link.turn || link.curve.length < 14) continue;
			const Pose at = link.curve.sample(random.range(5, link.curve.length - 5));
			const double d = dist(at.at, to), gap = dist(at.at, suspect.pose.at);
			if (d < 31 || d > 130 || gap < 31) continue;
			const Vec way = (to - at.at) * (1 / d);
			// Never put a car ahead of somebody who is getting away. That is what roadblocks are for.
			const double ahead = v > 5 ? -dot(way, suspect.velocity) / v : 0;
			if (ahead > 0.35) continue;
			if (hidden ? !hidden(at.at, 4) : walls.clear(at.at, suspect.pose.at)) continue;
			const Box box{ at.at, at.yaw, units[unit].length, units[unit].width };
			bool free = !walls.hits(box, 0.2);
			for (const Patrol& p : units) free = free && (!p.out() || dist2(p.pose.at, at.at) > 100);
			for (size_t i = 0; free && i < others.size(); i++) free = !overlap(box, others[i].box, 1.8);
			if (free) spots.push_back({ at, std::fabs(d - ideal) + std::max(0.0, ahead) * 40 + (1 - dot(heading(at.yaw), way)) * 16 });
		}
		std::sort(spots.begin(), spots.end(), [](const Spot& a, const Spot& b) { return a.score < b.score; });
		// The near ones may be a long way round. Take the shortest drive.
		double best = Far;
		Pose found;
		Route way;
		for (size_t i = 0; i < std::min<size_t>(6, spots.size()); i++)
		{
			if (!Streets::plan(map, spots[i].at, to, 80, way)) continue;
			const bool wrongWay = std::fabs(wrap(way.line.sample(std::min(7.0, way.line.length)).yaw - spots[i].at.yaw)) > 1;
			const double drive = std::max(way.line.length, ideal) + spots[i].score * 0.3 + (wrongWay ? 70 : 0);
			if (drive >= best) continue;
			best = drive;
			found = spots[i].at;
		}
		if (best >= Far) return false;
		// Already racing when it comes into view.
		send(unit, found, clamp(v + 4, 7, 24));
		return true;
	}

	bool Militia::placeOfficer(int unit)
	{
		if (suspect.speed() > 6.5) return false;
		const Box small{ {}, 0, 0.6, 0.6 };
		const auto open = [&](const Vec& at)
		{
			Box box = small;
			box.at = at;
			if (walls.hits(box, 0.15)) return false;
			for (const Bystander& o : others) if (overlap(box, o.box, 0.1)) return false;
			for (const Patrol& p : units) if (p.out() && overlap(box, p.box(), 0.05)) return false;
			return true;
		};
		// Out of a patrol car that has pulled up.
		for (int i = FirstVan; i < Count; i++)
		{
			const Patrol& car = units[i];
			if ((car.duty != Duty::Chase && car.duty != Duty::Block) || std::fabs(car.speed) > 0.8 || dist(car.pose.at, suspect.pose.at) > 34) continue;
			for (const int side : { -1, 1 })
			{
				const Vec at = local(car.pose, 0.35, side * (car.width * 0.5 + 0.55));
				if (!open(at)) continue;
				send(unit, { at, bearing(at, suspect.pose.at) }, 0);
				return true;
			}
		}
		// Or from round a corner.
		const Vec to = report();
		for (int tries = 0; tries < 14; tries++)
		{
			const double a = random.range(-Pi, Pi), r = random.range(17, 38);
			Vec at = to + heading(a) * r;
			at.z = suspect.pose.at.z;
			if (!open(at) || dist(at, suspect.pose.at) < 16) continue;
			if (hidden ? !hidden(at, 1.2) : walls.clear(at, suspect.pose.at)) continue;
			send(unit, { at, bearing(at, to) }, 0);
			return true;
		}
		return false;
	}

	void Militia::deploy(double dt)
	{
		carWait -= dt;
		footWait -= dt;
		const int want[3] = { static_cast<int>(plan.officers), static_cast<int>(plan.cruisers), static_cast<int>(plan.vans) };
		// Cruisers go first: a van cannot catch anything by itself.
		for (int order = Count - 1; order >= 0; order--)
		{
			const int i = order >= FirstCruiser ? FirstCruiser + Count - 1 - order : order;
			Patrol& p = units[i];
			const int slot = p.kind == Unit::Officer ? i : p.kind == Unit::Van ? i - FirstVan : i - FirstCruiser;
			const bool wanted = rules.stars > 0 && slot < want[static_cast<int>(p.kind)];
			const double range = dist(p.pose.at, suspect.pose.at);
			const bool unseen = !p.out() ? false : hidden ? hidden(p.pose.at, 3) : range > 60 || !walls.clear(p.pose.at, suspect.pose.at);
			if (p.duty == Duty::Watch && rules.stars > 0 && range < 140)
			{
				p.duty = Duty::Chase;
				p.siren = true;
			}
			if (p.duty == Duty::Beat && (rules.stars > 0 || (range > 190 && unseen)))
			{
				if (rules.stars > 0 && range < 95) p.duty = Duty::Chase;
				else if (unseen) withdraw(i);
			}
			if (p.duty == Duty::Block && !block.up)
			{
				p.duty = Duty::Chase;
				p.regroup = 0;
			}
			if (p.duty == Duty::Chase)
			{
				// The reserve pair stays for as long as it is any use.
				const bool reserve = p.kind == Unit::Cruiser && slot >= 2 && rules.stars >= 3;
				if (!wanted && !reserve) p.duty = Duty::Leave, p.siren = false, p.gone = 0, p.route.clear();
				// Left behind and out of sight: dispatch sends somebody nearer.
				const double far = p.motor() ? 150 : 62;
				p.gone = !p.sees && range > far && unseen ? p.gone + dt : 0;
				p.stuck = p.motor() && std::fabs(p.speed) < 1.2 && p.wish > 3 && range > 24 ? p.stuck + dt : std::max(0.0, p.stuck - dt * 0.5);
				if (p.gone > (p.motor() ? 4 : 2.5) || (p.stuck > 4 && unseen)) withdraw(i);
			}
			else if (p.duty == Duty::Leave)
			{
				p.gone += dt;
				if ((unseen && range > 45 && p.gone > 2) || (p.gone > 90 && range > 90)) withdraw(i);
				else if (wanted && rules.regroup <= 0 && p.gone > 1.5)
				{
					p.duty = Duty::Chase;
					p.siren = p.motor();
				}
			}
			else if (p.duty == Duty::None && !p.lost && wanted && rules.regroup <= 0 && !suspect.sheltered)
			{
				double& wait = p.motor() ? carWait : footWait;
				if (wait > 0) continue;
				const bool sent = p.motor() ? place(i) : placeOfficer(i);
				wait = sent ? (p.motor() ? 0.7 : 1.5) : 0.12;
			}
		}
	}

	// ---- Driving ----

	double Militia::dodge(const Patrol& p, const Vec& from, double yaw, double look, double left, double right, double& free) const
	{
		struct Threat
		{
			double along, side, half, ends, speed;
			bool person;
		};
		static thread_local std::vector<Threat> threats;
		threats.clear();
		const Vec n = heading(yaw), m = rightOf(yaw);
		const bool followRoute = p.route.valid();
		const auto add = [&](const Box& box, const Vec& velocity, bool person)
		{
			const Vec d = box.at - from;
			double along = dot(d, n), side = dot(d, m);
			if (along < -3 || along > look + 6 || std::fabs(side) > 22) return;
			double around = yaw;
			if (followRoute && along > 4)
			{
				const double s = p.route.line.project(box.at, p.route.s, std::min(p.route.line.length, p.route.s + look + 6), &side);
				along = s - p.route.s;
				around = p.route.line.sample(s).yaw;
			}
			const double c = std::fabs(std::cos(box.yaw - around)), k = std::fabs(std::sin(box.yaw - around));
			threats.push_back({ along, side, (box.length * k + box.width * c) * 0.5, (box.length * c + box.width * k) * 0.5, dot(velocity, heading(around)), person });
		};
		for (const Bystander& o : others) add(o.box, o.velocity, o.person);
		for (const Patrol& u : units) if (&u != &p && u.out()) add(u.box(), u.velocity, u.kind == Unit::Officer);

		const double v = std::max(4.0, p.speed);
		double best = Far, chosen = p.lane;
		free = Far;
		for (int k = -1; k < 7; k++)
		{
			static constexpr double tries[7] = { 0, -1.8, 1.8, -3.6, 3.6, -5.4, 5.4 };
			const double c = clamp(k < 0 ? p.lane : tries[k], -left, right);
			double limit = Far, cost = std::fabs(c - p.lane) * 1.3 + std::fabs(c) * 0.5;
			for (const Threat& t : threats)
			{
				const double gap = t.along - t.ends - p.length * 0.5;
				if (gap < -p.length) continue;
				const double margin = t.person ? 1.0 : 0.45;
				// Where it will be by the time we are there.
				if (std::fabs(t.side - c) > t.half + p.width * 0.5 + margin) continue;
				const double theirs = clamp(t.speed, 0, 40);
				if (t.speed >= v + 1 && gap > 2) continue;
				limit = std::min(limit, std::sqrt(theirs * theirs + 2 * 5.5 * std::max(0.0, gap - (t.person ? 3.5 : 1.8))));
				const double soon = clamp(1 - gap / look, 0, 1), closing = clamp((v - t.speed) / v, 0, 2);
				cost += (t.person ? 90 : 45) * soon * (0.25 + closing);
			}
			if (cost >= best) continue;
			best = cost;
			chosen = c;
			free = limit;
		}
		return chosen;
	}

	void Militia::follow(Patrol& p, const Vec& to, double top, double dt)
	{
		Route& r = p.route;
		const double off = r.follow(p.pose.at);
		const double v = std::max(0.0, p.speed);
		const double look = clamp(4.5 + 0.55 * v, 6, 24);
		const double left = r.line.length - r.s;
		if (left < 7)
		{
			p.aim = to;
			p.wish = std::min(top, std::sqrt(2 * 4 * std::max(0.0, dist(p.pose.at, to) - 4)));
		}
		else
		{
			double roomLeft, roomRight;
			r.room(r.s + look, roomLeft, roomRight);
			const Pose here = r.line.sample(r.s);
			p.laneAge -= dt;
			double free = Far;
			const double lane = dodge(p, here.at, here.yaw, clamp(v * 2.2, 16, 60), std::max(0.0, roomLeft), std::max(0.0, roomRight), free);
			// Look again at once if the lane is blocked, otherwise keep to a decision for a moment.
			if (p.laneAge <= 0 || std::fabs(lane - p.lane) > 0.5) p.lane = lane, p.laneAge = 0.25;
			const Pose there = r.line.sample(std::min(r.line.length, r.s + look));
			p.aim = local(there, 0, p.lane);
			const double grip = 7.4 * (1 - 0.3 * rain) * (p.kind == Unit::Van ? 0.82 : 1);
			p.wish = std::min({ top, free, r.speed(grip, 5.5, 80) });
			const double turn = std::fabs(wrap(bearing(p.pose.at, p.aim) - p.pose.yaw));
			if (turn > 0.8) p.wish = std::min(p.wish, mix(11, 5, clamp((turn - 0.8) / 1.2, 0, 1)));
			if (std::fabs(off - p.lane) > 5) p.wish = std::min(p.wish, 13.0);
		}
		p.push = clamp((p.wish - v) * 1.5, -9, 4);
	}

	void Militia::chase(int unit, const Vec& to, double top, double dt)
	{
		Patrol& p = units[unit];
		p.planned += dt;
		const bool stale = !p.route.valid() || dist(p.route.line.pts.back(), to) > 9 || p.planned > 4;
		if (stale && p.planned > 0.55)
		{
			p.planned = 0;
			// A slow car can turn in the road. A fast one goes round the block.
			if (!Streets::plan(map, p.pose, to, 18 + std::max(0.0, p.speed) * 3, p.route)) p.route.clear();
		}
		if (p.route.valid()) follow(p, to, top, dt);
		else
		{
			p.aim = to;
			p.wish = std::min(top, 9.0);
			p.push = clamp((p.wish - p.speed) * 1.5, -8, 3);
		}
	}

	void Militia::formation(int unit, double top)
	{
		Patrol& p = units[unit];
		p.route.clear();
		p.planned = 1;
		double yaw;
		suspectHeading(suspect, yaw);
		const Pose frame{ suspect.pose.at, yaw };
		const Vec d = p.pose.at - suspect.pose.at;
		const double along = dot(d, heading(yaw)), side = dot(d, rightOf(yaw));
		const double vs = suspect.speed(), v = std::max(0.0, p.speed);
		const double halves = (p.length + suspect.length) * 0.5, wide = (p.width + suspect.width) * 0.5;
		const double range = dist(p.pose.at, suspect.pose.at);
		const bool ram = rules.stars >= 4;
		p.lane = 0;

		if (!suspect.driving)
		{
			// Nobody is run over by the Miliția. Pull up and let the officers work.
			p.aim = suspect.pose.at;
			p.wish = std::min({ top, 12.0, std::sqrt(2 * 4 * std::max(0.0, range - 5.8 - p.length * 0.25)) });
			p.push = clamp((p.wish - v) * 1.6, -9, 3);
			return;
		}

		const int r = rank(unit);
		// Tail, front quarter, then both sides.
		const double gap = ram ? 0.15 : 1.12;
		double toAlong = -halves - gap, toSide = 0;
		if (r == 1) toAlong = halves + gap;
		else if (r >= 2) toAlong = r >= 4 ? -halves - Elbow : -0.6, toSide = r >= 4 ? (r % 2 ? 1.6 : -1.6) : (r % 2 ? 1 : -1) * (vs < 3.6 ? wide + 0.75 : ram ? wide + 0.1 : Alongside);

		if (p.regroup > 0)
		{
			// Every blow is followed by room to get away.
			p.aim = local(frame, along + clamp(4 + 0.5 * v, 6, 16), side);
			p.wish = std::max(0.0, vs - 4);
			p.push = clamp((p.wish - v) * 1.4, -6, 2);
			return;
		}

		const double look = clamp(3.5 + 0.5 * v, 5, 18);
		double lateral = toSide;
		if (toAlong > 0 && along < halves + 0.6)
		{
			// Come past on one side before closing the front.
			const double way = std::fabs(side) > 0.4 ? sign(side) : (unit % 2 ? 1.0 : -1.0);
			lateral = way * (wide + Cut - 1.7);
		}
		else if (toAlong < 0 && along > toAlong + 2.5 && std::fabs(side) < wide + 0.4 && r == 0) lateral = sign(side) * (wide + 0.9);

		const double error = toAlong - along;
		if (vs < 3.6 && std::fabs(error) < 14)
		{
			// Box in. Creep to the place and hold it.
			const Vec spot = local(frame, toAlong, toSide);
			const double left = dist(p.pose.at, spot);
			const bool straight = std::fabs(wrap(bearing(p.pose.at, spot) - p.pose.yaw)) < 1.2;
			p.aim = toAlong > 0 && along < halves + 0.6 ? local(frame, along + look, lateral) : left > 2.2 ? spot : local(p.pose, 6, 0);
			p.wish = left < 0.8 || (range < halves + gap && !ram) ? 0 : std::min(7.5, vs + std::sqrt(2 * 2.6 * left));
			if (!straight && left < 6) p.wish = std::min(p.wish, r == 0 ? 0.0 : 3.0);
			p.push = clamp((p.wish - v) * 1.8, -8, 3);
			return;
		}

		p.aim = local(frame, along + look, lateral);
		// Closing speed is limited, so a hit is a shove and not an execution.
		const double closing = ram ? 5.5 : 3.8;
		double want = error > 0 ? std::sqrt(std::pow(vs + closing, 2) + 24 * std::max(0.0, error - 2)) : vs + std::max(-7.0, error * 0.9);
		if (toAlong > 0 && error < 2) want = vs - 2.2;
		p.wish = clamp(want, 0, top);
		double free = Far;
		const double ahead = yaw;
		const double lane = dodge(p, p.pose.at, ahead, clamp(v * 1.6, 12, 40), 6, 6, free);
		if (std::fabs(lane) > 0.3) p.aim = p.aim + rightOf(ahead) * lane;
		p.wish = std::min(p.wish, free);
		p.push = clamp((p.wish - v) * 1.6, -9, 4.5);
		if (!walls.way(p.pose.at, p.aim, p.width * 0.5 + 0.1))
		{
			// The wall wins. Tuck in behind.
			p.aim = local(frame, std::min(along + look, -1.0), 0);
			p.wish = std::min(p.wish, vs + 2);
		}
	}

	void Militia::driveUnit(int unit, double dt)
	{
		Patrol& p = units[unit];
		p.regroup = std::max(0.0, p.regroup - dt);
		const double range = dist(p.pose.at, suspect.pose.at);
		if (p.duty == Duty::Watch)
		{
			p.wish = p.push = 0;
			p.aim = local(p.pose, 8, 0);
			return;
		}
		if (p.duty == Duty::Block)
		{
			const Vec n = heading(p.markYaw);
			const double left = dot(p.mark - p.pose.at, n), side = dot(p.pose.at - p.mark, rightOf(p.markYaw));
			p.aim = p.pose.at + n * 7 - rightOf(p.markYaw) * side;
			p.arrived |= left < 0.4;
			p.wish = p.arrived ? 0 : std::min(12.0, std::sqrt(2 * 4.2 * std::max(0.05, left)));
			p.push = clamp((p.wish - p.speed) * 2, -9, 4);
			return;
		}
		if (p.duty == Duty::Leave)
		{
			if (!p.route.valid() || p.route.line.length - p.route.s < 12)
			{
				double yaw;
				suspectHeading(suspect, yaw);
				const Vec away = p.pose.at + heading(p.pose.yaw + random.range(-0.7, 0.7)) * 260;
				if (!Streets::plan(map, p.pose, map.nodes[map.nearestNode(away)].at, 60, p.route)) p.route.clear();
			}
			if (p.route.valid()) follow(p, p.route.line.pts.back(), 10.5, dt);
			else p.wish = p.push = 0;
			return;
		}
		const double wet = 1 - 0.18 * rain;
		double top = (p.kind == Unit::Van ? plan.van_speed : plan.cruiser_speed) * wet;
		if (searching())
		{
			Vec to = report();
			if (rules.unseen > 3.1)
			{
				// Quarter the streets round the last sighting, one sector each.
				const double turn = sectorIndex * 2.4 + rank(unit) * 2 * Pi / 3;
				to = to + heading(turn) * (suspect.driving ? 32.0 : 11.0) * (1 + 0.35 * std::min(4, sectorIndex));
			}
			const double left = dist(p.pose.at, to);
			if (left < 40) top = std::min(top, 10.5);
			chase(unit, to, top, dt);
			return;
		}
		if (range < 32 && walls.way(p.pose.at, suspect.pose.at, p.width * 0.5))
		{
			formation(unit, top);
			return;
		}
		// Aim where the car is going to be, so a pursuer on a parallel street heads it off.
		const double lead = suspect.driving && rank(unit) != 0 ? clamp(range / 38, 0, 2.6) : clamp(range / 60, 0, 1);
		chase(unit, suspect.pose.at + suspect.velocity * lead, top, dt);
	}

	void Militia::bumped(int unit, double severity)
	{
		Patrol& p = units[unit];
		if (p.duty == Duty::Block)
		{
			if (severity > 0.05) block.hit = true;
			return;
		}
		if (p.duty != Duty::Chase || p.regroup > 0) return;
		stats.hits++;
		// Stopped against the car is the arrest. Only a blow at speed earns a breather.
		if (suspect.speed() > 3.6 || severity > 0.12) p.regroup = p.kind == Unit::Van ? 4.0 : 2.45;
	}

	// ---- On foot ----

	void Militia::walkUnit(int unit, double dt)
	{
		Patrol& p = units[unit];
		p.stun = std::max(0.0, p.stun - dt);
		p.rest = std::max(0.0, p.rest - dt);
		const double range = dist(p.pose.at, suspect.pose.at);
		double pace = 0;
		Vec to = p.pose.at;
		if (p.stun <= 0 && p.duty == Duty::Leave)
		{
			to = p.pose.at + (p.pose.at - suspect.pose.at) * (1 / std::max(0.5, range)) * 12;
			pace = 1.5;
		}
		else if (p.stun <= 0 && p.duty == Duty::Beat && round.edge >= 0)
		{
			to = pavement(round, 1.6);
			if (unit == 1 && units[0].duty == Duty::Beat) to = local(units[0].pose, -0.35, 0.85);
			const double left = dist(p.pose.at, to);
			pace = left < 0.3 ? 0 : clamp(left * 0.8, 0.5, 1.9);
		}
		else if (p.stun <= 0 && p.duty == Duty::Chase)
		{
			const bool aims = gun.officer == unit;
			to = report();
			if (searching() && rules.unseen > 3.1) to = to + heading(sectorIndex * 2.1 + unit * Pi / 2) * 11;
			double stop = searching() ? 1.5 : 1.25;
			if (suspect.driving && !searching())
			{
				// To the door, on the side he is already on.
				const double side = dot(p.pose.at - suspect.pose.at, rightOf(suspect.pose.yaw));
				to = local(suspect.pose, unit % 2 ? 0.6 : -0.9, sign(side) * (suspect.width * 0.5 + 0.7));
				stop = 0.4;
			}
			else if (!searching() && rules.stars >= 3 && unit > 0 && range > 3)
			{
				const Vec beside = rightOf(bearing(p.pose.at, suspect.pose.at)) * (unit == 1 ? 1.65 : unit == 2 ? -1.65 : 3.2);
				to = to + beside;
			}
			pace = dist(p.pose.at, to) > stop && !aims && p.swing <= 0 ? plan.officer_speed : 0;
			if (range > 45) pace *= 1.15;

			// One at a time. The others wait for an opening.
			bool busy = false;
			for (int i = 0; i < Officers; i++) busy |= i != unit && units[i].swing > 0;
			if (p.swing > 0)
			{
				const double before = p.swing;
				p.swing += dt / (0.92 - 0.035 * rules.stars);
				if (before < 0.46 && p.swing >= 0.46 && range < 1.95 && !suspect.driving && !suspect.dodging && !suspect.sheltered && onBlow) onBlow(unit, 16);
				if (p.swing >= 1) p.swing = 0, p.rest = 0.9;
			}
			else if (!busy && p.rest <= 0 && range < 1.69 && !suspect.driving && !suspect.transfer && !suspect.sheltered && rules.grace <= 0 && !searching()) p.swing = 0.001;
		}
		else p.swing = 0;

		if (pace > 0)
		{
			// Pick the way that is open for the next few steps.
			const double want = bearing(p.pose.at, to), left = dist(p.pose.at, to);
			double best = Far, yaw = want;
			for (const double turn : { 0.0, 0.5, -0.5, 1.0, -1.0, 1.6, -1.6, 2.3, -2.3 })
			{
				const double a = want + turn, reach = std::min(left, 3.2);
				double cost = std::fabs(turn) * 2 + std::fabs(wrap(a - p.pose.yaw)) * 0.5;
				if (!walls.way(p.pose.at, p.pose.at + heading(a) * reach, 0.36)) cost += 12;
				const Box step{ p.pose.at + heading(a) * std::min(reach, 1.6), a, std::min(reach, 2.6), 0.75 };
				for (const Bystander& o : others) if (!o.person && dist2(o.box.at, p.pose.at) < 90 && overlap(step, o.box)) cost += 7;
				for (int i = FirstVan; i < Count; i++) if (units[i].out() && overlap(step, units[i].box())) cost += 7;
				if (suspect.driving && overlap(step, { suspect.pose.at, suspect.pose.yaw, suspect.length, suspect.width }, -0.1)) cost += 7;
				if (cost >= best) continue;
				best = cost;
				yaw = a;
			}
			p.face = yaw;
			p.aim = p.pose.at + heading(yaw) * std::min(left, 3.0);
		}
		else
		{
			p.aim = p.pose.at;
			if (p.stun <= 0 && p.duty != Duty::Beat) p.face = gun.officer == unit && gun.fixed ? bearingOfAim : bearing(p.pose.at, suspect.pose.at);
		}
		p.wish = pace;
	}

	void Militia::fire(double dt)
	{
		AusFireInput in;
		aus_fire_input_init(&in);
		in.stars = rules.stars;
		in.driving = suspect.driving ? 1 : 0;
		in.blocked = rules.grace > 0 || suspect.transfer || suspect.sheltered || searching() ? 1 : 0;
		in.count = Officers;
		in.speed = suspect.speed();
		for (int i = 0; i < Officers; i++)
		{
			const Patrol& p = units[i];
			AusOfficer& o = in.officers[i];
			o.can_fire = p.duty == Duty::Chase && p.stun <= 0 && p.swing <= 0 ? 1 : 0;
			o.distance = dist(p.pose.at, suspect.pose.at);
			o.angle = wrap(bearing(p.pose.at, suspect.pose.at) - p.pose.yaw);
			if (!o.can_fire || o.distance > 32) continue;
			bool open = walls.clear(p.pose.at, suspect.pose.at, 1.3);
			const Vec way = (suspect.pose.at - p.pose.at) * (1 / std::max(0.1, o.distance));
			const auto blocks = [&](const Box& box, bool person)
			{
				const Vec d = box.at - p.pose.at;
				const double along = dot(d, way);
				if (along < 0.6 || along > o.distance - 0.8) return false;
				const double side = std::fabs(d.x * way.y - d.y * way.x);
				return side < (person ? 0.6 : box.width * 0.5 + 0.1);
			};
			for (const Bystander& b : others) open = open && !blocks(b.box, b.person);
			for (int k = 0; k < Count; k++) if (k != i && units[k].out()) open = open && !blocks(units[k].box(), k < Officers);
			o.clear = open ? 1 : 0;
		}
		if (gun.officer >= 0 && !gun.fixed) bearingOfAim = bearing(units[gun.officer].pose.at, suspect.pose.at);
		aus_fire_step(&gun, &in, &events, dt);
		for (uint32_t i = 0; i < events.count; i++) stats.shots += events.items[i].kind == AUS_EV_SHOT;
		drain();
	}

	// ---- The trap ----

	int Militia::blockAhead(double lead, Pose& at) const
	{
		double yaw;
		const Vec n = suspectHeading(suspect, yaw), m = rightOf(yaw);
		int found = -1;
		double best = Far;
		for (size_t i = 0; i < map.nodes.size(); i++)
		{
			const Node& node = map.nodes[i];
			const Vec d = node.at - suspect.pose.at;
			const double along = dot(d, n), side = dot(d, m);
			if (along < lead * 0.78 || along > lead * 1.5 || std::fabs(side) > 7 || node.edges.size() < 3) continue;
			const double score = std::fabs(along - lead);
			if (score >= best) continue;
			// The road he is on has to arrive here, and something has to cross it for the cars to come from.
			bool through = false, cross = false;
			double street = yaw;
			for (const int e : node.edges)
			{
				const Edge& edge = map.edges[e];
				const bool first = edge.a == static_cast<int>(i);
				const Vec next = edge.curve.sample(first ? std::min(20.0, edge.curve.length) : std::max(0.0, edge.curve.length - 20)).at;
				const double off = std::fabs(wrap(bearing(node.at, next) - yaw));
				if (off > 2.9) through = !edge.tram, street = bearing(next, node.at);
				if (off > 1.2 && off < 1.95) cross = true;
			}
			if (!through || !cross || !walls.way(suspect.pose.at, node.at, 1.2)) continue;
			best = score;
			found = static_cast<int>(i);
			at = { node.at, street };
		}
		return found;
	}

	void Militia::setBlock(double lead)
	{
		Pose at;
		const int node = blockAhead(lead, at);
		if (node < 0) return;
		const double here = dot(suspect.pose.at - at.at, rightOf(at.yaw));
		block = {};
		block.up = true;
		block.at = at;
		block.side = here > 0 ? -1 : 1;
		block.half = 6;
		double cross = 0;
		for (const int e : map.nodes[node].edges)
		{
			const Edge& edge = map.edges[e];
			const Vec next = edge.curve.sample(edge.a == node ? std::min(20.0, edge.curve.length) : std::max(0.0, edge.curve.length - 20)).at;
			const double off = wrap(bearing(at.at, next) - at.yaw);
			if (std::fabs(off) > 2.9) block.half = edge.half;
			// Better from the side that will be closed, so nobody crosses the gap.
			else if (std::fabs(off) > 1.2 && std::fabs(off) < 1.95 && (cross == 0 || sign(off) == -block.side)) cross = sign(off);
		}
		static constexpr double from[2] = { 27, 33 };
		for (int k = 0; k < 2; k++)
		{
			// The reserve pair, or whoever is not in the chase.
			int unit = -1;
			for (int i = Count - 1; i >= FirstCruiser && unit < 0; i--) if (units[i].duty == Duty::None && !units[i].lost) unit = i;
			if (unit < 0) break;
			const double across = k == 0 ? block.side * 0.12 : -block.side * 4.42, along = k == 0 ? 2.35 : -2.35;
			const double yaw = at.yaw - cross * Pi / 2;
			send(unit, { local(at, along, cross * from[k]), yaw }, 8);
			Patrol& p = units[unit];
			p.duty = Duty::Block;
			p.mark = local(at, along, across);
			p.markYaw = yaw;
			block.cars[k] = unit;
		}
		stats.blocks++;
	}

		// ---- The helicopter ----

	void Militia::fly(double dt)
	{
		const bool wanted = plan.helicopter && rules.stars >= 4 && !suspect.sheltered;
		double yaw;
		const Vec n = suspectHeading(suspect, yaw);
		if (!air.up)
		{
			if (!wanted || rules.regroup > 0) return;
			air = {};
			air.up = true;
			air.pose = { suspect.pose.at - n * 170, yaw };
			air.pose.at.z = 46;
			air.light = suspect.pose.at;
		}
		air.leaving = wanted ? 0 : air.leaving + dt;
		const Vec about = report();
		const double v = suspect.speed();
		Vec goal;
		if (air.leaving > 0)
		{
			goal = air.pose.at + heading(air.pose.yaw) * 120;
			goal.z = 80;
			if (dist(air.pose.at, suspect.pose.at) > 240 || air.leaving > 20)
			{
				air.up = false;
				return;
			}
		}
		else if (v > 7 && !searching())
		{
			// Ahead of the car and low between the blocks, where the driver can see it.
			goal = suspect.pose.at + n * 43;
			goal.z = 18;
		}
		else
		{
			goal = about + heading(time * 0.32) * 27;
			goal.z = 23;
		}
		// Above whatever is under it and under the way to where it is going.
		const Vec next = air.pose.at + air.velocity * 1.4;
		const double roofs = std::max(walls.roof(air.pose.at, 5), walls.roof(next, 6));
		if (roofs > 0) goal.z = std::max(goal.z, roofs + 7);
		const Vec to = goal - air.pose.at;
		Vec want{ to.x * 0.85, to.y * 0.85, to.z * 1.1 };
		if (air.leaving <= 0 && v > 7) want = want + suspect.velocity;
		const double fast = std::sqrt(want.x * want.x + want.y * want.y);
		if (fast > 39) want.x *= 39 / fast, want.y *= 39 / fast;
		want.z = clamp(want.z, -6, 9);
		const Vec change = want - air.velocity;
		const double pull = std::sqrt(change.x * change.x + change.y * change.y), most = 11 * dt;
		const double k = pull > most ? most / pull : 1;
		const Vec felt{ change.x * k / dt, change.y * k / dt, 0 };
		air.velocity = { air.velocity.x + change.x * k, air.velocity.y + change.y * k, air.velocity.z + clamp(change.z, -7 * dt, 7 * dt) };
		air.pose.at = air.pose.at + air.velocity * dt;
		const double ground = std::sqrt(air.velocity.x * air.velocity.x + air.velocity.y * air.velocity.y);
		const double face = ground > 5 ? std::atan2(air.velocity.y, air.velocity.x) : bearing(air.pose.at, about);
		air.pose.yaw = wrap(air.pose.yaw + clamp(wrap(face - air.pose.yaw), -1.3 * dt, 1.3 * dt));
		const double lean = 1 - std::exp(-3 * dt);
		air.bank += (clamp(dot(felt, rightOf(air.pose.yaw)) * 0.055, -0.5, 0.5) - air.bank) * lean;
		air.pitch += (clamp(-dot(felt, heading(air.pose.yaw)) * 0.035 - ground * 0.004, -0.4, 0.3) - air.pitch) * lean;
		const Vec spot = searching() ? about + heading(time * 0.9) * (6 + 9 * std::fabs(std::sin(time * 0.37))) : suspect.pose.at + suspect.velocity * 0.15;
		const double lag = 1 - std::exp(-(searching() ? 1.6 : 4.2) * dt);
		air.light = air.light + (spot - air.light) * lag;
	}

	// ---- One step ----

	void Militia::step(double dt)
	{
		time += dt;
		if (onGrid)
		{
			if (rules.stars > 0 && suspect.driving && !suspect.transfer && suspect.speed() < 0.9)
			{
				for (Patrol& p : units)
					if (p.out()) p.wish = 0, p.siren = p.motor() && p.duty == Duty::Chase;
				return;
			}
			// Off they go. Nobody is boxed in on the starting line.
			onGrid = false;
			calm(3);
		}
		aus_pursuit_plan(rules.stars, suspect.driving ? 1 : 0, &plan);
		look(dt);
		if (rules.searching == 1)
		{
			stats.lost += dt;
			sector += dt;
			if (rules.unseen < 3.1) sector = 0, sectorIndex = 0;
			if (sector > 3.2) sector = 0, sectorIndex++;
		}
		if (rules.stars > 0) stats.chased += dt;

		AusPursuitInput in;
		aus_pursuit_input_init(&in);
		in.driving = suspect.driving ? 1 : 0;
		in.in_transfer = suspect.transfer ? 1 : 0;
		in.sheltered = suspect.sheltered ? 1 : 0;
		in.seen = seenNow || witness > 0 ? 1 : 0;
		in.stage = suspect.stage;
		in.nearest_car = 10000;
		for (const Patrol& p : units)
		{
			if (p.duty != Duty::Chase) continue;
			in.pursuers++;
			in.pressure = std::max(in.pressure, p.pressure);
			if (p.motor()) in.nearest_car = std::min(in.nearest_car, dist(p.pose.at, suspect.pose.at));
		}
		// Nobody has shaken off a car that is still on its way.
		if (witness > 0 && in.pursuers > 0) in.nearest_car = 0;
		in.x = suspect.pose.at.x;
		in.y = suspect.pose.at.y;
		in.velocity_x = suspect.velocity.x;
		in.velocity_y = suspect.velocity.y;
		blockWait -= dt;
		if (rules.stars >= 4 && rules.roadblock == 0 && blockWait <= 0)
		{
			blockWait = 0.3;
			Pose at;
			int reserve = 0;
			for (int i = FirstCruiser; i < Count; i++) reserve += units[i].duty == Duty::None && !units[i].lost;
			blockNode = reserve > 0 && suspect.driving && suspect.speed() >= 13 ? blockAhead(std::max(168.0, suspect.speed() * 3.65), at) : -1;
		}
		in.road_clear = blockNode >= 0 ? 1 : 0;
		if (block.up)
		{
			const Vec d = suspect.pose.at - block.at.at;
			const double along = dot(d, heading(block.at.yaw)), side = dot(d, rightOf(block.at.yaw));
			if (along > 3.5 && along < 30 && std::fabs(side) < 30)
				in.roadblock_passed = !block.hit && suspect.speed() > 6 && side * block.side > 0 && std::fabs(side) < block.half + 3 ? 1 : 2;
		}
		aus_pursuit_step(&rules, &in, &events, dt);
		drain();
		if (rules.roadblock != 1) block.up = false;
		beat(dt);
		deploy(dt);
		for (int i = 0; i < Count; i++)
		{
			if (!units[i].out()) continue;
			if (units[i].motor()) driveUnit(i, dt);
			else walkUnit(i, dt);
		}
		fire(dt);
		fly(dt);
	}
}
