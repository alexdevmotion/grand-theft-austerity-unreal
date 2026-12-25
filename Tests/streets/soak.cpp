// Ten minutes of traffic around AFI with nobody watching. Counts what a bystander would call wrong.
#include <chrono>
#include <cstring>

#include "Core/Traffic.h"
#include "check.h"

using namespace Streets;

int main(int argc, char** argv)
{
	const std::string root = argc > 1 ? argv[1] : ".";
	const double minutes = argc > 2 ? std::atof(argv[2]) : 10;
	StreetMap map;
	const auto t0 = std::chrono::steady_clock::now();
	CHECK(map.load(Json::parse(readFile(root + "/Data/world/roads.json"))), "roads.json");
	const auto t1 = std::chrono::steady_clock::now();
	size_t conflicts = 0, trams = 0;
	for (const Link& l : map.links) conflicts += l.conflicts.size(), trams += l.tram;
	std::printf("%zu links, %zu conflicts, %zu tram pieces, %zu tram stops, loaded in %.0f ms\n", map.links.size(), conflicts, trams,
		map.tramStops.size(), std::chrono::duration<double, std::milli>(t1 - t0).count());

	map.addBuses(Json::parse(readFile(root + "/Data/world/transit.json")));
	CHECK(map.busStops.size() >= 12, "%zu bus stops found their lane", map.busStops.size());
	Traffic traffic(map);
	traffic.buses = 4;
	Shape car, truck, tico;
	truck.style = 9; truck.kind = Kind::Truck; truck.length = 7.46; truck.width = 2.5; truck.base = 4.08; truck.height = 3.29; truck.pull = 1.1; truck.top = 22; truck.weight = 0.08;
	tico.style = 7; tico.length = 3.39; tico.width = 1.49; tico.base = 2.33; tico.weight = 0.4;
	traffic.fleet = { car, truck, tico };
	traffic.focus = StreetMap::fromRef(-286, 0, 226);
	traffic.population = argc > 3 ? std::atoi(argv[3]) : 150;
	traffic.reset(traffic.population + 8);
	traffic.fill();
	int active = 0, near = 0;
	for (const Agent& a : traffic.agents) if (a.active) { active++; near += dist(a.pose.at, traffic.focus) < 180; }
	std::printf("filled %d, %d within 180 m\n", active, near);

	const double dt = 1.0 / 60;
	if (argc > 4)
		traffic.onCollision = [&](const Agent& a, const Agent& b) {
			for (const Agent* c : { &a, &b })
				std::printf("    %.1f s  #%u %s link %d%s s %.1f v %.1f a %.1f off %.1f shadow %d at %.1f %.1f yaw %.0f\n", traffic.time, c->serial, c->shape.kind == Kind::Tram ? "tram" : c->shape.kind == Kind::Truck ? "truck" : "car",
					c->link, map.links[c->link].turn ? "T" : "", c->s, c->v, c->a, c->off, c->shadow, c->pose.at.x, c->pose.at.y, c->pose.yaw * 57.3);
		};
	const auto t2 = std::chrono::steady_clock::now();
	const int steps = static_cast<int>(minutes * 60 / dt);
	double stuckSeconds = 0;
	for (int i = 0; i < steps; i++)
	{
		traffic.step(dt);
		if (const char* follow = std::getenv("FOLLOW"))
			for (const Agent& a : traffic.agents)
				if (i % 30 == 0 && a.active && std::strstr(follow, ("," + std::to_string(a.serial) + ",").c_str()))
					std::printf("%.1f #%u L%d%s s %.1f v %.2f a %.2f off %.2f goal %.2f sh %d pass %.1f at %.1f %.1f yaw %.0f dw %.1f grant %d wait %.0f\n", traffic.time, a.serial, a.link, map.links[a.link].turn ? "T" : "", a.s, a.v, a.a, a.off, a.goal, a.shadow, a.passUntil, a.pose.at.x, a.pose.at.y, a.pose.yaw * 57.3, a.dwell, a.grant, a.waited);
		if (i % 60 == 0)
			for (const Agent& a : traffic.agents) if (a.active && a.standing > 60) stuckSeconds++;
		if (argc > 4 && i % (60 * 60) == 0)
		{
			int standing = 0, n = 0; double v = 0;
			for (const Agent& a : traffic.agents) if (a.active) { n++; standing += a.standing > 30; v += a.v; }
			std::printf("  %3d s  %d active, %.1f m/s mean, %d waiting over 30 s, red %d, hits %d\n", i / 60, n, v / n, standing, traffic.stats.redLights, traffic.stats.collisions);
		}
	}
	const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t2).count();
	const TrafficStats& s = traffic.stats;
	std::printf("%.0f min: %.1f km driven, %.1f m/s mean, %d red lights, %d collisions, %.0f vehicle-seconds stuck over a minute, longest wait %.0f s, %d lane changes, %d horns, %d calls by tram and %d by bus\n",
		minutes, s.metres / 1000, s.speedSum / s.agentSeconds, s.redLights, s.collisions, stuckSeconds, s.longestWait, s.laneChanges, s.horns, s.tramCalls, s.busCalls);
	CHECK(s.redLights == 0 && s.collisions <= minutes / 10, "%d red lights and %d collisions", s.redLights, s.collisions);
	CHECK(s.tramCalls > minutes / 2 && s.busCalls > minutes / 5, "the lines have to serve their stops");
	CHECK(s.longestWait < 180, "somebody waited %.0f s", s.longestWait);
	std::printf("%.1f us a step\n", ms * 1000 / steps);
	if (argc > 4)
		for (const Agent& a : traffic.agents) if (a.active && a.standing > 40)
			std::printf("  stuck %u style %d link %d%s s %.1f/%.1f waited %.0f grant %d noRoom %d node %d\n", a.serial, a.shape.style, a.link, map.links[a.link].turn ? "T" : "",
				a.s, map.links[a.link].curve.length, a.waited, a.grant, a.noRoom, map.links[a.link].end);
	return failures ? 1 : 0;
}
