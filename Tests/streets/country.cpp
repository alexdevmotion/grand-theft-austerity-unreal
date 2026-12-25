// The mixes away from the blocks: the outskirts, the seaside and the mountain road, each with its own cars, while the
// player drives along at 60 km/h.
#include "Core/Fleet.h"
#include "Core/Traffic.h"
#include "check.h"

using namespace Streets;

int main(int argc, char** argv)
{
	const std::string root = argc > 1 ? argv[1] : ".";
	StreetMap map;
	CHECK(map.load(Json::parse(readFile(root + "/Data/world/roads.json"))), "roads.json");
	const Json data = Json::parse(readFile(root + "/Data/streets/traffic.json"));
	struct Place { const char* name; const char* cls; District mix; const char* size; };
	for (const Place& place : { Place{ "outskirts", "avenue", District::Outer, "outer" }, Place{ "seaside", "seaside", District::Outer, "outer" }, Place{ "mountains", "pass", District::Mountain, "mountain" } })
	{
		// The longest road of that kind, driven end to end.
		int road = -1;
		for (size_t i = 0; i < map.edges.size(); i++)
			if (map.classes[map.edges[i].cls].name == place.cls && (road < 0 || map.edges[i].curve.length > map.edges[road].curve.length)) road = static_cast<int>(i);
		CHECK(road >= 0, "no %s", place.cls);
		if (road < 0) continue;
		const Curve& way = map.edges[road].curve;
		Traffic traffic(map);
		traffic.fleet = readFleet(data, place.mix);
		traffic.population = data["population"][place.size].integer(60);
		traffic.density = [&map](const Link& l) {
			const std::string& name = map.classes[l.cls].name;
			return name == "pass" ? 0.25 : name == "service" ? 0.45 : name == "avenue" || name == "seaside" ? 0.7 : 1.0;
		};
		traffic.reset(traffic.population + 8);
		traffic.focus = way.sample(0).at;
		traffic.fill();
		double seen = 0, trucks = 0, count = 0;
		int samples = 0;
		const double dt = 1.0 / 60;
		for (int i = 0; i < 6 * 60 * 60; i++)
		{
			const double along = std::fmod(i * dt * 16.7, way.length * 2);
			traffic.focus = way.sample(along < way.length ? along : way.length * 2 - along).at;
			traffic.step(dt);
			if (i % 60) continue;
			samples++;
			for (const Agent& a : traffic.agents)
				if (a.active) count++, seen += dist(a.pose.at, traffic.focus) < 180, trucks += a.shape.kind == Kind::Truck;
		}
		const TrafficStats& s = traffic.stats;
		std::printf("%-10s %.0f m of road, %.0f vehicles about, %.1f within 180 m, %.0f%% heavy, %.1f m/s mean, %d collisions, %d red lights, longest wait %.0f s\n", place.name, way.length,
			count / samples, seen / samples, 100 * trucks / std::max(1.0, count), s.speedSum / std::max(1.0, s.agentSeconds), s.collisions, s.redLights, s.longestWait);
		CHECK(s.collisions <= 1 && s.redLights == 0, "%s: %d collisions, %d red lights", place.name, s.collisions, s.redLights);
		CHECK(seen / samples >= 1, "%s is empty", place.name);
		CHECK(s.longestWait < 180, "%s: somebody waited %.0f s", place.name, s.longestWait);
	}
	return failures ? 1 : 0;
}
