#include <functional>
#include <queue>

#include "Route.h"

namespace Streets
{
	namespace
	{
		void append(const StreetMap& map, Route& r, int id, double from, double to)
		{
			const Link& link = map.links[id];
			const auto put = [&](double s)
			{
				const Vec p = link.curve.sample(s).at;
				if (!r.line.pts.empty() && dist2(r.line.pts.back(), p) < 0.04) return;
				r.line.pts.push_back(p);
				if (link.edge >= 0)
				{
					r.half.push_back(map.edges[link.edge].half);
					r.centre.push_back(link.offset);
				}
				else
				{
					// Inside a junction there is room on both sides.
					r.half.push_back(7.5);
					r.centre.push_back(2);
				}
			};
			put(from);
			for (size_t i = 0; i < link.curve.pts.size(); i++) if (link.curve.at[i] > from + 0.2 && link.curve.at[i] < to - 0.2) put(link.curve.at[i]);
			put(to);
			r.links.push_back(id);
		}

		void finish(Route& r)
		{
			r.line.build(std::move(r.line.pts));
			const auto& pts = r.line.pts;
			const auto& at = r.line.at;
			r.bend.assign(pts.size(), 0);
			for (size_t i = 1; i + 1 < pts.size(); i++)
			{
				// Measured over a car's length, so a kink between two straight lanes is not a hairpin.
				size_t a = i, b = i;
				while (a > 0 && at[i] - at[a] < 3) a--;
				while (b + 1 < pts.size() && at[b] - at[i] < 3) b++;
				const double turn = std::fabs(wrap(bearing(pts[i], pts[b]) - bearing(pts[a], pts[i])));
				r.bend[i] = turn / std::max(3.0, (at[b] - at[a]) * 0.5);
			}
		}
	}

	double Route::follow(const Vec& p)
	{
		double side = 0;
		s = clamp(line.project(p, std::max(0.0, s - 12), std::min(line.length, s + 45), &side), 0, line.length);
		return side;
	}

	double Route::speed(double grip, double braking, double look) const
	{
		double best = Far;
		for (size_t i = line.segment(s); i < line.pts.size() && line.at[i] < s + look; i++)
		{
			if (bend[i] < 1e-4) continue;
			const double there = std::sqrt(grip / bend[i]), gap = std::max(0.0, line.at[i] - s);
			best = std::min(best, std::sqrt(there * there + 2 * braking * gap));
		}
		return best;
	}

	void Route::room(double at, double& left, double& right) const
	{
		const size_t i = line.segment(clamp(at, 0, line.length));
		left = half[i] + centre[i] - 1.1;
		right = half[i] - centre[i] - 1.1;
	}

	void begin(const StreetMap& map, Route& route, int link, double s)
	{
		route.clear();
		route.half.clear();
		route.centre.clear();
		append(map, route, link, s, map.links[link].curve.length);
		finish(route);
	}

	void extend(const StreetMap& map, Route& route, double length, const std::function<int(const std::vector<int>&)>& pick)
	{
		while (route.line.length - route.s < length && !route.links.empty())
		{
			const Link& last = map.links[route.links.back()];
			if (last.next.empty()) break;
			const int next = last.next.size() == 1 ? last.next[0] : pick(last.next);
			if (next < 0) break;
			append(map, route, next, 0, map.links[next].curve.length);
			finish(route);
		}
	}

	bool plan(const StreetMap& map, const Pose& from, const Vec& to, double turnRound, Route& out)
	{
		using Item = std::pair<double, int>;
		static thread_local std::vector<double> cost;
		static thread_local std::vector<int> via;
		cost.assign(map.links.size(), Far);
		via.assign(map.links.size(), -1);
		std::priority_queue<Item, std::vector<Item>, std::greater<Item>> open;

		// Any lane near the target will do, in either direction.
		std::vector<int> near;
		map.around(to, 26, near);
		std::vector<std::pair<int, double>> goals;
		double closest = Far;
		for (const int id : near)
		{
			const Link& link = map.links[id];
			if (link.tram) continue;
			double side = 0;
			const double s = clamp(link.curve.project(to, 0, link.curve.length, &side), 0, link.curve.length);
			const double gap = dist(link.curve.sample(s).at, to);
			closest = std::min(closest, gap);
			goals.push_back({ id, gap });
		}
		if (goals.empty())
		{
			const int edge = map.nearestEdge(to);
			for (size_t i = 0; i < map.links.size(); i++) if (map.links[i].edge == edge && !map.links[i].turn) goals.push_back({ static_cast<int>(i), 0 });
			closest = 0;
		}
		std::erase_if(goals, [&](const auto& g) { return g.second > closest + 9; });

		double starts[2] = { 0, 0 };
		int ids[2] = { map.nearest(from.at, from.yaw, 30, &starts[0]), map.nearest(from.at, from.yaw + Pi, 30, &starts[1]) };
		if (ids[0] >= 0 && std::fabs(wrap(map.links[ids[0]].curve.sample(starts[0]).yaw - from.yaw)) > Pi / 2) std::swap(ids[0], ids[1]), std::swap(starts[0], starts[1]);
		const auto heuristic = [&](int link) { return dist(map.links[link].curve.pts.back(), to); };
		const auto isGoal = [&](int link) { for (const auto& g : goals) if (g.first == link) return true; return false; };
		int found = -1;
		double best = Far;
		for (int k = 0; k < 2; k++)
		{
			const int id = ids[k];
			if (id < 0 || (k == 1 && id == ids[0])) continue;
			const Link& link = map.links[id];
			const double extra = k == 0 ? 0 : turnRound;
			if (isGoal(id))
			{
				const double s = clamp(link.curve.project(to, 0, link.curve.length), 0, link.curve.length);
				if (s > starts[k] - 4 && extra + s - starts[k] < best)
				{
					best = extra + s - starts[k];
					found = id;
					via[id] = -1;
				}
			}
			const double c = extra + link.curve.length - starts[k];
			if (c < cost[id])
			{
				cost[id] = c;
				open.push({ c + heuristic(id), id });
			}
		}
		while (!open.empty())
		{
			const auto [guess, id] = open.top();
			open.pop();
			if (guess >= best) break;
			if (guess > cost[id] + heuristic(id) + 1e-6) continue;
			for (const int n : map.links[id].next)
			{
				const Link& link = map.links[n];
				const double bendCost = !link.turn ? 0 : link.kind == Turn::Straight ? 0 : link.kind == Turn::UTurn ? 30 : 9;
				if (isGoal(n))
				{
					const double there = cost[id] + bendCost + clamp(link.curve.project(to, 0, link.curve.length), 0, link.curve.length);
					if (there < best && n != ids[0] && n != ids[1])
					{
						best = there;
						found = n;
						via[n] = id;
						cost[n] = std::min(cost[n], there);
						continue;
					}
				}
				const double c = cost[id] + bendCost + link.curve.length;
				if (c >= cost[n]) continue;
				cost[n] = c;
				via[n] = id;
				open.push({ c + heuristic(n), n });
			}
		}
		out.clear();
		out.half.clear();
		out.centre.clear();
		if (found < 0) return false;
		std::vector<int> chain;
		for (int id = found; id >= 0 && chain.size() < 400; id = via[id]) chain.push_back(id);
		std::reverse(chain.begin(), chain.end());
		for (size_t i = 0; i < chain.size(); i++)
		{
			const Link& link = map.links[chain[i]];
			const double a = i > 0 ? 0 : chain[0] == ids[0] ? starts[0] : starts[1];
			const double b = i + 1 < chain.size() ? link.curve.length : clamp(link.curve.project(to, 0, link.curve.length), a, link.curve.length);
			append(map, out, chain[i], a, b);
		}
		if (out.line.pts.size() < 2)
		{
			out.clear();
			return false;
		}
		finish(out);
		return true;
	}
}
