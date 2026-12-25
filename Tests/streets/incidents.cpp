// Accidents and queues on the road: traffic gets past, and the story can always be reached.
#include <string>

#include "Core/Incidents.h"
#include "check.h"

using namespace Streets;

int main(int argc, char** argv)
{
	const std::string root = argc > 1 ? argv[1] : ".";
	const auto data = [&](const char* name) { return Json::parse(readFile(root + "/Data/" + name + ".json")); };
	StreetMap map;
	CHECK(map.load(data("world/roads")), "roads.json");
	map.addBuses(data("world/transit"));
	Walls walls;
	walls.load(data("world/collision"));
	Parking parking;
	const std::vector<Shape> fleet = readFleet(data("streets/traffic"), District::City);
	const Json anchors = data("world/anchors");
	parking.mind(anchors, data("world/transit"), data("world/landmarks"), data("world/props"), data("world/lamps"));
	parking.lay(map, walls, fleet, 41);

	Traffic traffic(map);
	traffic.fleet = fleet;
	traffic.population = 150;
	traffic.buses = 3;
	traffic.reset(200);
	Incidents incidents(map, traffic, parking);
	for (const Json& k : anchors["kiosks"].items) incidents.shops.push_back(StreetMap::fromRef(k["x"].num(), 0, k["z"].num()));
	std::vector<Vec> sites;
	for (const auto& s : anchors["sites"].fields) sites.push_back(StreetMap::fromRef(s.second["x"].num(), 0, s.second["z"].num()));
	CHECK(sites.size() >= 6 && !incidents.shops.empty(), "%zu sites, %zu shops", sites.size(), incidents.shops.size());

	int crashes = 0, queues = 0, blocked = 0, close = 0, failed = 0;
	double longest = 0;
	for (size_t place = 0; place < sites.size(); place++)
	{
		traffic.focus = sites[place];
		traffic.reset(200);
		traffic.obstacles.clear();
		traffic.fill();
		incidents.hasGoal = true;
		incidents.goal = sites[(place + 3) % sites.size()];
		incidents.next = 20;
		incidents.random.state = 977 + static_cast<uint32_t>(place) * 31;
		incidents.onStart = [&](const Incident& i) { (i.kind == Trouble::Crash ? crashes : queues)++; };
		const double dt = 1.0 / 30;
		for (int step = 0; step < 12 * 60 * 30; step++)
		{
			traffic.obstacles.clear();
			incidents.step(dt);
			for (const Incident& i : incidents.active)
			{
				if (i.kind == Trouble::Queue) traffic.obstacles.push_back({ 900, { local(i.at, 0, 0.7), i.at.yaw, i.length, 1.4 }, {}, false, true });
				for (const int c : i.cars) if (c >= 0) traffic.obstacles.push_back({ 901, { parking.cars[c].pose.at, parking.cars[c].pose.yaw, parking.cars[c].shape.length, parking.cars[c].shape.width }, {}, false, true });
				close += dist(i.at.at, incidents.goal) < 60;
			}
			traffic.step(dt);
			if (step % 90 == 0 && !incidents.reachable(traffic.focus, incidents.goal)) blocked++;
		}
		longest = std::max(longest, traffic.stats.longestWait);
		failed += traffic.stats.collisions;
	}
	std::printf("%d crashes and %d queues at %zu places, longest wait %.0f s, %d collisions, %d times cut off\n", crashes, queues, sites.size(), longest, failed, blocked);
	CHECK(crashes + queues >= 12, "the city hardly ever does anything");
	CHECK(blocked == 0 && close == 0, "the story was cut off %d times, trouble on its doorstep %d", blocked, close);
	CHECK(longest < 240, "somebody waited %.0f s", longest);

	// A jam in front of the player gives way, first by itself and in the end by force.
	traffic.obstacles.clear();
	incidents.clear();
	traffic.focus = sites[0];
	traffic.reset(200);
	int on = -1;
	for (size_t l = 0; l < map.links.size() && on < 0; l++)
		if (!map.links[l].turn && !map.links[l].tram && map.links[l].outer < 0 && map.links[l].inner >= 0 && map.links[l].curve.length > 70 && dist(map.links[l].curve.pts[0], sites[0]) < 200) on = static_cast<int>(l);
	for (int k = 0; k < 6; k++) traffic.add(fleet[0], on, 30 + k * 6.2, 0);
	for (Agent& a : traffic.agents) a.dead = a.active;
	const Pose player = map.links[on].curve.sample(22);
	double waited = 0;
	bool open = false;
	while (!open && waited < 60)
	{
		traffic.sirens.clear();
		incidents.assist(1.0 / 30, player, 0, true);
		traffic.step(1.0 / 30);
		waited += 1.0 / 30;
		open = true;
		for (const Agent& a : traffic.agents) open &= !a.active || dist(a.pose.at, player.at) > 14;
	}
	std::printf("dead jam gone after %.0f s, %d calls for room, %d by force\n", waited, incidents.helped, incidents.dissolved);
	CHECK(open && waited < 40, "the player stayed stuck");
	return failures ? 1 : 0;
}
