// Cars at the kerb: out of the lanes, out of the walls, and out of the way of doors and stops.
#include <string>

#include "Core/Parking.h"
#include "check.h"

using namespace Streets;

int main(int argc, char** argv)
{
	const std::string root = argc > 1 ? argv[1] : ".";
	StreetMap map;
	CHECK(map.load(Json::parse(readFile(root + "/Data/world/roads.json"))), "roads.json");
	Walls walls;
	walls.load(Json::parse(readFile(root + "/Data/world/collision.json")));
	Parking parking;
	const std::vector<Shape> fleet = readFleet(Json::parse(readFile(root + "/Data/streets/traffic.json")), District::City);
	const auto data = [&](const char* name) { return Json::parse(readFile(root + "/Data/world/" + name + ".json")); };
	parking.mind(data("anchors"), data("transit"), data("landmarks"), data("props"), data("lamps"));
	parking.lay(map, walls, fleet, 41);
	int inLane = 0, inWall = 0, close = 0, leaning = 0;
	for (const Parked& p : parking.cars)
	{
		const Box box{ p.pose.at, p.pose.yaw, p.shape.length, p.shape.width };
		inWall += walls.hits(box, 0);
		leaning += p.lean != 0;
		for (const Link& l : map.links)
		{
			double side = 0;
			if (l.turn || l.tram || dist2(l.curve.pts[0], p.pose.at) > 600 * 600) continue;
			const double s = l.curve.project(p.pose.at, 0, l.curve.length, &side);
			if (s > 0 && s < l.curve.length && dist(l.curve.sample(s).at, p.pose.at) < 0.95 + p.shape.width * 0.5)
			{
				if (inLane++ < 6) std::printf("  %s lane, offset %.1f, %.1f of %.1f m, side %.2f\n", map.classes[l.cls].name.c_str(), l.offset, s, l.curve.length, side);
				break;
			}
		}
		for (const Parking::Spot& c : parking.clearings) close += dist(c.at, p.pose.at) < c.radius;
	}
	std::vector<int> near;
	parking.near(StreetMap::fromRef(-290, 0, 180), 150, near);
	std::printf("%zu parked, %zu within 150 m of AFI, %d on the kerb, %d in a lane, %d in a wall, %d at a door or stop\n", parking.cars.size(), near.size(), leaning, inLane, inWall, close);
	CHECK(parking.cars.size() > 200, "the city looks empty");
	CHECK(inLane == 0 && inWall == 0 && close == 0, "somebody parked in the way");
	return failures ? 1 : 0;
}
