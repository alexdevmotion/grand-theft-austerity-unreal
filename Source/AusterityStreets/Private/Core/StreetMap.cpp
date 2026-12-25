#include "StreetMap.h"

#include <algorithm>
#include <functional>

#include <map>
#include <queue>

namespace Streets
{
	namespace
	{
		constexpr double cellSize = 64;
		/** Two centrelines this close cannot both carry a car. */
		constexpr double laneClearance = 2.35;

		Curve curveFrom(const Json& pts)
		{
			std::vector<Vec> out;
			for (const Json& p : pts.items)
			{
				const Vec v = StreetMap::fromRef(p.at(0).num(), p.at(1).num(), p.at(2).num());
				if (out.empty() || dist2(out.back(), v) > 1e-6) out.push_back(v);
			}
			Curve c;
			if (out.size() > 1) c.build(out);
			return c;
		}

		int number(const Json& id) { return id.text.size() > 1 ? std::atoi(id.text.c_str() + 1) : -1; }

		/** Wide, fast roads go first where nothing else says who does. */
		int rankOf(const std::string& name)
		{
			if (name == "ring" || name == "pass" || name == "causeway") return 0;
			if (name == "link" || name == "street" || name == "tramway") return 1;
			if (name == "avenue" || name == "seaside") return 2;
			return 3;
		}
	}

	uint64_t StreetMap::cell(double x, double y)
	{
		const auto i = static_cast<int64_t>(std::floor(x / cellSize)) + 100000;
		const auto j = static_cast<int64_t>(std::floor(y / cellSize)) + 100000;
		return static_cast<uint64_t>(i) << 32 | static_cast<uint64_t>(j);
	}

	void StreetMap::grade(Link& link) const
	{
		const auto& pts = link.curve.pts;
		const auto& at = link.curve.at;
		link.comfortable.assign(pts.size(), Far);
		link.slowest = Far;
		for (size_t i = 1; i + 1 < pts.size(); i++)
		{
			const double a = bearing(pts[i - 1], pts[i]), b = bearing(pts[i], pts[i + 1]);
			const double bend = std::fabs(wrap(b - a)) / std::max(0.5, (at[i + 1] - at[i - 1]) * 0.5);
			if (bend < 1e-3) continue;
			link.comfortable[i] = std::max(3.2, std::sqrt(2.3 / bend));
			link.slowest = std::min(link.slowest, link.comfortable[i]);
		}
	}

	bool StreetMap::load(const Json& roads)
	{
		links.clear();
		nodes.clear();
		edges.clear();
		classes.clear();
		tramStops.clear();
		if (!roads["lanes"].size()) return false;

		std::map<std::string, int> classIndex;
		for (const auto& c : roads["classes"].fields)
		{
			classIndex[c.first] = static_cast<int>(classes.size());
			RoadClass k;
			k.name = c.first;
			k.half = c.second["half"].num(6);
			k.rank = rankOf(c.first);
			classes.push_back(k);
		}
		for (const Json& n : roads["nodes"].items)
		{
			Node node;
			const double x = n["x"].num(), z = n["z"].num();
			node.at = fromRef(x, n["y"].num(), z);
			node.lights = n["kind"].text == "signal";
			node.reach = n["reach"].num();
			node.phase = (x + z) * 0.03 + 100;
			for (const Json& e : n["edges"].items) node.edges.push_back(number(e));
			nodes.push_back(node);
		}
		for (const Json& e : roads["edges"].items)
		{
			Edge edge;
			edge.curve = curveFrom(e["pts"]);
			edge.a = number(e["a"]);
			edge.b = number(e["b"]);
			edge.cls = classIndex[e["class"].text];
			edge.half = classes[edge.cls].half;
			edge.speed = roads["classes"][e["class"].text.c_str()]["speed"].num(13.9);
			edge.tram = e["class"].text == "tramway";
			edges.push_back(edge);
		}
		std::map<std::pair<int, int>, std::vector<int>> sides;
		for (const Json& l : roads["lanes"].items)
		{
			Link link;
			link.curve = curveFrom(l["pts"]);
			link.edge = number(l["edge"]);
			link.cls = classIndex[l["class"].text];
			link.rank = classes[link.cls].rank;
			link.speed = l["speed"].num(13.9);
			link.start = number(l["from"]);
			link.end = number(l["to"]);
			link.index = l["index"].integer();
			link.count = l["count"].integer(1);
			link.offset = l["offset"].num();
			const auto& p = link.curve.pts;
			const Vec d = p.back() - p[p.size() - 2];
			link.northSouth = std::fabs(d.x) > std::fabs(d.y);
			sides[{ link.edge, l["dir"].integer(1) }].push_back(static_cast<int>(links.size()));
			links.push_back(link);
		}
		for (const auto& side : sides)
		{
			for (int a : side.second)
				for (int b : side.second)
				{
					if (links[b].index == links[a].index + 1) links[a].outer = b;
					if (links[b].index == links[a].index - 1) links[a].inner = b;
				}
			const auto opposite = sides.find({ side.first.first, -side.first.second });
			if (opposite == sides.end()) continue;
			for (int a : side.second)
				for (int b : opposite->second)
					if (links[b].index == 0) links[a].oncoming = b;
		}
		for (const Json& t : roads["turns"].items)
		{
			Link link;
			link.turn = true;
			link.curve = curveFrom(t["pts"]);
			link.from = number(t["from"]);
			link.to = number(t["to"]);
			link.end = number(t["node"]);
			// A bend names no junction, but the lanes know where they meet.
			if (link.end < 0) link.end = links[link.from].end;
			if (link.curve.pts.size() < 2)
			{
				// A bend in a road without a junction. The lanes meet.
				const Vec a = links[link.from].curve.pts.back();
				const Pose p = links[link.from].curve.sample(links[link.from].curve.length + 0.02);
				link.curve.build({ a, p.at });
			}
			const std::string& kind = t["turn"].text;
			link.kind = kind == "left" ? Turn::Left : kind == "right" ? Turn::Right : kind == "uturn" ? Turn::UTurn : Turn::Straight;
			link.cls = links[link.from].cls;
			link.rank = links[link.from].rank;
			link.speed = std::min(links[link.from].speed, links[link.to].speed);
			link.northSouth = links[link.from].northSouth;
			const int id = static_cast<int>(links.size());
			links[link.from].next.push_back(id);
			nodes[link.end].turns.push_back(id);
			link.next.push_back(link.to);
			links.push_back(link);
		}
		addTram(roads["tram"]);
		for (Link& link : links) grade(link);
		addConflicts();
		indexCells();
		return true;
	}

	/** Cut each track into pieces between junctions, so trams obey the same rules as everybody else. */
	void StreetMap::addTram(const Json& tram)
	{
		constexpr double reach = 13;
		std::vector<int> firsts, lasts;
		for (const Json& t : tram.items)
		{
			Curve track = curveFrom(t["pts"]);
			if (track.pts.size() < 2) continue;
			// `dir` is the direction of travel along the original's x, which is our y.
			if ((track.pts.back().y - track.pts.front().y) * t["dir"].num(1) < 0)
			{
				std::vector<Vec> back(track.pts.rbegin(), track.pts.rend());
				track.build(back);
			}
			std::vector<std::pair<double, int>> crossings;
			for (size_t n = 0; n < nodes.size(); n++)
			{
				double side = 0;
				const double s = track.project(nodes[n].at, 0, track.length, &side);
				if (nodes[n].lights && std::fabs(side) < 3 && s > -1 && s < track.length + 1) crossings.push_back({ s, static_cast<int>(n) });
			}
			std::sort(crossings.begin(), crossings.end());
			int previous = -1;
			const auto piece = [&](double from, double to) {
				std::vector<Vec> pts;
				for (double s = from; s < to - 0.5; s += 4) pts.push_back(track.sample(s).at);
				pts.push_back(track.sample(to).at);
				Link link;
				link.curve.build(pts);
				link.tram = true;
				link.speed = 11;
				link.rank = 0;
				link.northSouth = false;
				return link;
			};
			for (size_t i = 0; i + 1 < crossings.size(); i++)
			{
				Link lane = piece(crossings[i].first + reach, crossings[i + 1].first - reach);
				lane.start = crossings[i].second;
				lane.end = crossings[i + 1].second;
				const int id = static_cast<int>(links.size());
				if (previous >= 0)
				{
					Link through = piece(crossings[i].first - reach, crossings[i].first + reach);
					through.turn = true;
					through.end = crossings[i].second;
					through.from = previous;
					through.to = id + 1;
					through.next.push_back(id + 1);
					links[previous].next.push_back(id);
					nodes[through.end].turns.push_back(id);
					links.push_back(through);
				}
				else firsts.push_back(id);
				previous = static_cast<int>(links.size());
				for (const Json& stop : t["stops"].items)
				{
					double side = 0;
					const double s = lane.curve.project(fromRef(stop.num(), 0, 100), 0, lane.curve.length, &side);
					// A stop beside the crossing is served from the near side of it.
					if (s > 14 && s < lane.curve.length + 2 * reach + 2) tramStops.push_back({ previous, std::min(s, lane.curve.length - 1) });
				}
				links.push_back(lane);
			}
			if (previous >= 0) lasts.push_back(previous);
		}
		// At either end the driver walks to the other cab and takes the opposite track.
		if (firsts.size() == 2 && lasts.size() == 2)
		{
			for (int i = 0; i < 2; i++) links[lasts[i]].next.push_back(firsts[1 - i]);
			for (int last : lasts) tramStops.push_back({ last, links[last].curve.length - 1 });
		}
	}

	void StreetMap::addBuses(const Json& transit)
	{
		busStops.clear();
		std::vector<std::vector<int>> before(links.size());
		for (size_t i = 0; i < links.size(); i++)
			for (const int n : links[i].next) before[n].push_back(static_cast<int>(i));
		for (const Json& entry : transit["buses"].items)
		{
			BusStop b;
			b.line = entry["line"].integer();
			b.at = fromRef(entry["bay"]["x"].num(), entry["bay"]["y"].num(), entry["bay"]["z"].num());
			double s = 0;
			int link = nearest(b.at, -entry["bay"]["yaw"].num(), 30, &s);
			if (link < 0 || links[link].turn) continue;
			while (links[link].outer >= 0) link = links[link].outer;
			// Clear of the crossings at both ends.
			const double length = links[link].curve.length;
			if (length < 44) continue;
			b.stop = { link, clamp(links[link].curve.project(b.at, 0, length), 22, length - 20) };
			b.away.assign(links.size(), 1e9f);
			std::vector<std::pair<float, int>> open{ { 0, link } };
			b.away[link] = 0;
			while (!open.empty())
			{
				std::pop_heap(open.begin(), open.end(), std::greater<>());
				const auto [far, at] = open.back();
				open.pop_back();
				if (far > b.away[at]) continue;
				const auto reach = [&](int l, float d)
				{
					if (d >= b.away[l]) return;
					b.away[l] = d;
					open.push_back({ d, l });
					std::push_heap(open.begin(), open.end(), std::greater<>());
				};
				for (const int l : before[at])
					if (!links[l].tram && links[l].kind != Turn::UTurn) reach(l, far + static_cast<float>(links[l].curve.length) + (links[l].turn ? 12 : 0));
				// Changing lanes takes a while and some luck.
				if (!links[at].turn)
					for (const int l : { links[at].inner, links[at].outer })
						if (l >= 0) reach(l, far + 45);
			}
			busStops.push_back(std::move(b));
		}
	}

	void StreetMap::addConflicts()
	{
		for (const Node& node : nodes)
		{
			std::vector<std::vector<Vec>> samples(node.turns.size());
			for (size_t i = 0; i < node.turns.size(); i++)
			{
				const Curve& c = links[node.turns[i]].curve;
				for (double s = 0; s <= c.length; s += 1) samples[i].push_back(c.sample(s).at);
			}
			for (size_t i = 0; i < node.turns.size(); i++)
				for (size_t j = i + 1; j < node.turns.size(); j++)
				{
					Conflict c;
					c.enter = c.theirEnter = Far;
					c.exit = c.theirExit = -1;
					for (size_t a = 0; a < samples[i].size(); a++)
						for (size_t b = 0; b < samples[j].size(); b++)
						{
							if (dist2(samples[i][a], samples[j][b]) > laneClearance * laneClearance) continue;
							const double sa = static_cast<double>(a), sb = static_cast<double>(b);
							c.enter = std::min(c.enter, sa);
							c.exit = std::max(c.exit, sa);
							c.theirEnter = std::min(c.theirEnter, sb);
							c.theirExit = std::max(c.theirExit, sb);
						}
					if (c.exit < 0) continue;
					c.other = node.turns[j];
					links[node.turns[i]].conflicts.push_back(c);
					links[node.turns[j]].conflicts.push_back({ node.turns[i], c.theirEnter, c.theirExit, c.enter, c.exit });
				}
		}
	}

	void StreetMap::indexCells()
	{
		cells.clear();
		for (size_t i = 0; i < links.size(); i++)
		{
			uint64_t last = 0;
			for (double s = 0; s <= links[i].curve.length; s += 8)
			{
				const Vec p = links[i].curve.sample(s).at;
				const uint64_t c = cell(p.x, p.y);
				if (c != last) cells.push_back({ c, static_cast<int>(i) });
				last = c;
			}
		}
		std::sort(cells.begin(), cells.end());
		cells.erase(std::unique(cells.begin(), cells.end()), cells.end());
	}

	void StreetMap::around(const Vec& p, double radius, std::vector<int>& out) const
	{
		out.clear();
		const int n = static_cast<int>(std::ceil(radius / cellSize));
		for (int i = -n; i <= n; i++)
			for (int j = -n; j <= n; j++)
			{
				const uint64_t c = cell(p.x + i * cellSize, p.y + j * cellSize);
				for (auto it = std::lower_bound(cells.begin(), cells.end(), std::make_pair(c, -1)); it != cells.end() && it->first == c; ++it)
					out.push_back(it->second);
			}
		std::sort(out.begin(), out.end());
		out.erase(std::unique(out.begin(), out.end()), out.end());
	}

	Light StreetMap::light(int node, bool northSouth, double time) const
	{
		const Node& n = nodes[node];
		if (!n.lights || blackout) return Light::None;
		double t = std::fmod(time + n.phase, cycle);
		if (t < 0) t += cycle;
		// Green and amber for one street, then the same for the other.
		if (!northSouth) t = t >= cycle / 2 ? t - cycle / 2 : t + cycle / 2;
		return t < green ? Light::Green : t < cycle / 2 ? Light::Amber : Light::Red;
	}

	double StreetMap::untilGreen(int node, bool northSouth, double time) const
	{
		const Node& n = nodes[node];
		if (!n.lights || blackout) return 0;
		double t = std::fmod(time + n.phase, cycle);
		if (t < 0) t += cycle;
		if (!northSouth) t = t >= cycle / 2 ? t - cycle / 2 : t + cycle / 2;
		return t < green ? 0 : cycle - t;
	}

	int StreetMap::nearest(const Vec& p, double yaw, double reach, double* along, double* side) const
	{
		std::vector<int> near;
		around(p, reach, near);
		int found = -1;
		double best = reach;
		for (int id : near)
		{
			const Link& link = links[id];
			if (link.tram) continue;
			double across = 0;
			const double s = link.curve.project(p, 0, link.curve.length, &across);
			const double over = s < 0 ? -s : s > link.curve.length ? s - link.curve.length : 0;
			const double off = std::fabs(wrap(link.curve.sample(clamp(s, 0, link.curve.length)).yaw - yaw));
			const double score = std::fabs(across) + over * 2 + off * 6;
			if (score >= best) continue;
			best = score;
			found = id;
			if (along) *along = clamp(s, 0, link.curve.length);
			if (side) *side = across;
		}
		return found;
	}

	int StreetMap::nearestNode(const Vec& p) const
	{
		int found = -1;
		double best = Far;
		for (size_t i = 0; i < nodes.size(); i++)
		{
			const double d = dist2(p, nodes[i].at);
			if (d >= best) continue;
			best = d;
			found = static_cast<int>(i);
		}
		return found;
	}

	int StreetMap::nearestEdge(const Vec& p, double* along, double* side) const
	{
		int found = -1;
		double best = Far;
		for (size_t i = 0; i < edges.size(); i++)
		{
			const Edge& e = edges[i];
			// Most roads are straight, so the ends give a cheap bound.
			const double bound = (dist(p, nodes[e.a].at) + dist(p, nodes[e.b].at) - e.curve.length) * 0.5;
			if (bound > best) continue;
			double across = 0;
			const double s = e.curve.project(p, 0, e.curve.length, &across);
			const double over = s < 0 ? -s : s > e.curve.length ? s - e.curve.length : 0;
			const double d = std::sqrt(across * across + over * over);
			if (d >= best) continue;
			best = d;
			found = static_cast<int>(i);
			if (along) *along = clamp(s, 0, e.curve.length);
			if (side) *side = across;
		}
		return found;
	}

	int StreetMap::edgeBetween(int a, int b) const
	{
		for (int e : nodes[a].edges)
			if ((edges[e].a == a && edges[e].b == b) || (edges[e].b == a && edges[e].a == b)) return e;
		return -1;
	}

	std::vector<int> StreetMap::route(int from, int to, int avoidEdge) const
	{
		std::vector<int> out;
		if (from < 0 || to < 0) return out;
		std::vector<double> cost(nodes.size(), Far);
		std::vector<int> via(nodes.size(), -1);
		using Item = std::pair<double, int>;
		std::priority_queue<Item, std::vector<Item>, std::greater<Item>> open;
		cost[from] = 0;
		open.push({ 0, from });
		while (!open.empty())
		{
			const auto [guess, n] = open.top();
			open.pop();
			if (n == to) break;
			if (guess > cost[n] + dist(nodes[n].at, nodes[to].at) / 20 + 1e-6) continue;
			for (int e : nodes[n].edges)
			{
				if (e == avoidEdge) continue;
				const Edge& edge = edges[e];
				const int m = edge.a == n ? edge.b : edge.a;
				const double c = cost[n] + edge.curve.length / std::max(5.0, edge.speed) + 1.2;
				if (c >= cost[m]) continue;
				cost[m] = c;
				via[m] = n;
				open.push({ c + dist(nodes[m].at, nodes[to].at) / 20, m });
			}
		}
		if (cost[to] >= Far) return out;
		for (int n = to; n >= 0; n = via[n]) out.push_back(n);
		std::reverse(out.begin(), out.end());
		return out;
	}
}
