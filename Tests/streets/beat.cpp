// Two officers on their beat: on the pavement, together, and part of the first chase near them.
#include <string>

#include "Core/Militia.h"
#include "check.h"

using namespace Streets;

int main(int argc, char** argv)
{
	const std::string root = argc > 1 ? argv[1] : ".";
	const auto data = [&](const char* name) { return Json::parse(readFile(root + "/Data/world/" + name + ".json")); };
	StreetMap map;
	CHECK(map.load(data("roads")), "roads.json");
	Walls walls;
	walls.load(data("collision"));
	const Json anchors = data("anchors");
	double walked = 0, inRoad = 0, apart = 0, there = 0, total = 0;
	int joined = 0, places = 0;
	for (const auto& site : anchors["sites"].fields)
	{
		Militia force(map, walls);
		force.random.state = 77 + places++;
		force.suspect.pose.at = StreetMap::fromRef(site.second["x"].num(), 0, site.second["z"].num());
		const double dt = 1.0 / 60;
		for (int step = 0; step < 6 * 60 * 60; step++)
		{
			force.step(dt);
			total += dt;
			for (int i = 0; i < 2; i++)
			{
				Patrol& p = force.units[i];
				if (p.duty != Duty::Beat) continue;
				const Vec d = p.aim - p.pose.at;
				const double left = std::sqrt(dot(d, d)), pace = left > 0.05 ? std::min(p.wish, left / dt) : 0;
				const Vec before = p.pose.at;
				if (left > 0.05) p.pose.at = walls.slide(p.pose.at + d * (pace * dt / left), 0.32);
				p.pose.yaw = wrap(p.pose.yaw + clamp(wrap(p.face - p.pose.yaw), -7 * dt, 7 * dt));
				if (i > 0) continue;
				walked += dist(before, p.pose.at);
				there += dt;
				double side = 0;
				const int e = map.nearestEdge(p.pose.at, nullptr, &side);
				inRoad += e >= 0 && std::fabs(side) < map.edges[e].half ? dt : 0;
				apart = std::max(apart, dist(p.pose.at, force.units[1].pose.at));
			}
		}
		if (force.units[0].duty != Duty::Beat) continue;
		force.suspect.pose.at = force.units[0].pose.at + Vec{ 30, 0, 0 };
		force.setStars(1);
		for (int step = 0; step < 30; step++) force.step(dt);
		joined += force.units[0].duty == Duty::Chase;
	}
	std::printf("%d places, on the beat %.0f%% of the time, %.2f m/s, %.1f%% of it on the road, %.1f m apart at most, %d joined a chase\n", places, there / total * 100, walked / std::max(1.0, there), inRoad / std::max(1.0, there) * 100, apart, joined);
	CHECK(there / total > 0.6, "hardly ever anybody there");
	CHECK(walked / there > 0.8, "they stand about");
	CHECK(inRoad / there < 0.12, "they walk in the road");
	CHECK(apart < 12, "they lose each other");
	CHECK(joined > 0, "they look the other way");
	return failures ? 1 : 0;
}
