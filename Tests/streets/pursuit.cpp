// Whole pursuits without the engine: a scripted driver, the Miliția, traffic and the city's walls.
#include <cstring>
#include <string>

#include "Core/Getaway.h"
#include "Core/Traffic.h"
#include "car.h"
#include "check.h"

using namespace Streets;

struct City
{
	StreetMap map;
	Walls walls;
};

struct Result
{
	bool escaped = false, caught = false;
	double seconds = 0, km = 0, mean = 0, nearest = Far;
	int peak = 0, slips = 0;
	MilitiaStats stats;
	double wallHits = 0;
	double hold = 0;
	// How far the nearest car came while they waited on the grid.
	double crept = 0;
};

enum class Plan { Flee, GiveUp };

static bool verbose = false;

static Result chase(const City& city, const TestCar& cruiser, const TestCar& van, TestCar car, const Vec& start, double yaw, int stars, Plan plan, uint32_t seed, double limit, double wait = 0, int vehicles = 110)
{
	Militia militia(city.map, city.walls);
	militia.random.state = seed;
	Traffic traffic(city.map);
	traffic.random.state = seed * 7 + 1;
	Shape saloon;
	traffic.fleet = { saloon };
	traffic.population = vehicles;
	traffic.trams = 2;
	traffic.reset(vehicles + 8);
	traffic.focus = start;
	traffic.fill();
	traffic.clearRoad(start, 30);

	car.pose = { start, yaw };
	car.reset();
	std::array<TestCar, Militia::Count> police;
	std::array<uint32_t, Militia::Count> serials{};
	for (int i = 0; i < Militia::Count; i++)
	{
		TestCar& c = police[i];
		c = militia.units[i].kind == Unit::Van ? van : cruiser;
		c.hands.patience = 0.9;
	}

	Result result;
	Getaway driver;
	driver.random.state = seed + 99;
	driver.grip = car.style == 9 ? 3.6 : car.style == 21 ? 7.2 : 5.6;
	driver.braking = car.style == 9 ? 3.8 : 5;
	driver.top = car.style == 9 ? 23 : car.style == 21 ? 46 : 34;
	if (plan == Plan::GiveUp) driver.giveUp = stars > 3 ? 12 : 4;
	driver.begin(city.map, car.pose);
	const double dt = 1.0 / 60;
	militia.onEvent = [&](const AusEvent& e)
	{
		if (e.kind == AUS_EV_ESCAPED) result.escaped = true;
		if (e.kind == AUS_EV_ARREST) result.caught = true;
		if (e.kind == AUS_EV_SLIPPED) result.slips++;
		if (verbose)
		{
			static const char* names[] = { "wanted", "spotted", "searching", "escaped", "arrest", "roadblock", "slipped", "aim", "aim fixed", "shot", "aim lost" };
			if (e.kind >= 32 && e.kind <= 42 && e.kind != 40) std::printf("    %6.1f s  %-10s %d %d %.1f\n", militia.time, names[e.kind - 32], e.a, e.b, e.value);
		}
	};
	// What the player's camera, six metres behind the car, does not show.
	militia.hidden = [&](const Vec& at, double)
	{
		const Vec eye = local(car.pose, -6, 0);
		const double range = dist(eye, at);
		return range > 160 || std::fabs(wrap(bearing(eye, at) - car.pose.yaw)) > 0.95 || !city.walls.clear(eye, at, 2.2);
	};
	const auto surroundings = [&]
	{
		militia.others.clear();
		for (const Agent& a : traffic.agents) if (a.active) militia.others.push_back({ a.box(), heading(a.pose.yaw) * a.v, false });
	};
	const auto look = [&]
	{
		Suspect& s = militia.suspect;
		s.pose = car.pose;
		s.velocity = car.velocity();
		s.driving = true;
		s.length = car.length;
		s.width = car.width;
	};
	look();
	surroundings();
	militia.setStars(stars);
	if (wait > 0) militia.grid();
	else if (stars >= 5) militia.lineup();
	std::array<Vec, Militia::Count> posts;
	for (int i = 0; i < Militia::Count; i++) posts[i] = militia.units[i].pose.at;

	for (int step = 0; step < limit / dt && !result.escaped && !result.caught; step++)
	{
		driver.think(city.map, militia, car.pose, car.v, car.length, car.width, dt);
		if (militia.time < wait)
		{
			driver.wish = driver.push = 0;
			for (int i = Militia::FirstVan; i < Militia::Count; i++) if (militia.units[i].out()) result.crept = std::max(result.crept, dist(militia.units[i].pose.at, posts[i]));
			if (!militia.waiting()) result.crept = Far;
		}
		car.drive(car.hands.drive(car.pose, car.v, driver.aim, driver.wish, driver.push, car.base, dt), dt);
		car.crash = 0;
		car.bounce(city.walls);
		result.wallHits += car.crash > 2;

		// The Miliția's cars.
		for (int i = Militia::FirstVan; i < Militia::Count; i++)
		{
			Patrol& p = militia.units[i];
			TestCar& c = police[i];
			if (!p.out()) { serials[i] = p.serial; continue; }
			if (serials[i] != p.serial || c.pose.at.x == 0)
			{
				serials[i] = p.serial;
				c.pose = p.pose;
				c.v = p.speed;
				c.reset();
			}
			const bool was = c.hands.backing();
			c.drive(c.hands.drive(c.pose, c.v, p.aim, p.wish, p.push, c.base, dt), dt);
			militia.stats.reversals += !was && c.hands.backing();
			c.bounce(city.walls);
			const double hit = collide(car, c);
			if (hit > 0.2) militia.bumped(i, hit / 53.0 * 1.6);
			for (int k = Militia::FirstVan; k < i; k++) if (militia.units[k].out()) collide(c, police[k]);
			for (const Agent& a : traffic.agents)
			{
				if (!a.active || !overlap(a.box(), c.box())) continue;
				TestCar other;
				other.length = a.shape.length, other.width = a.shape.width, other.pose = a.pose, other.v = a.v, other.mass = 1e5;
				collide(c, other);
			}
			p.pose = c.pose;
			p.speed = c.v;
			p.velocity = c.velocity();
		}
		for (int i = 0; i < Militia::Officers; i++)
		{
			Patrol& p = militia.units[i];
			if (!p.out()) continue;
			const Vec d = p.aim - p.pose.at;
			const double left2 = std::sqrt(dot(d, d));
			const double go = std::min(p.wish, left2 / dt);
			const Vec stepBy = left2 > 1e-3 ? d * (go * dt / left2) : Vec{};
			p.pose.at = city.walls.slide(p.pose.at + stepBy, 0.32);
			p.velocity = stepBy * (1 / dt);
			p.speed = go;
			p.pose.yaw = wrap(p.pose.yaw + clamp(wrap(p.face - p.pose.yaw), -6 * dt, 6 * dt));
		}
		for (const Agent& a : traffic.agents)
		{
			if (!a.active || !overlap(a.box(), car.box())) continue;
			TestCar other;
			other.length = a.shape.length, other.width = a.shape.width, other.pose = a.pose, other.v = a.v, other.mass = 1e5;
			collide(car, other);
		}

		traffic.focus = car.pose.at;
		traffic.obstacles.clear();
		traffic.sirens.clear();
		traffic.obstacles.push_back({ 0, car.box(), car.velocity(), false, false });
		for (int i = 0; i < Militia::Count; i++)
		{
			const Patrol& p = militia.units[i];
			if (!p.out()) continue;
			traffic.obstacles.push_back({ 100 + i, p.box(), p.velocity, !p.motor(), false });
			if (p.siren) traffic.sirens.push_back({ p.pose, p.speed });
		}
		traffic.step(dt);
		surroundings();
		look();
		militia.step(dt);
		result.peak = std::max(result.peak, militia.rules.stars);
		result.km += std::fabs(car.v) * dt / 1000;
		result.seconds = militia.time;
		for (int i = Militia::FirstVan; i < Militia::Count; i++) if (militia.units[i].duty == Duty::Chase) result.nearest = std::min(result.nearest, dist(militia.units[i].pose.at, car.pose.at));
		result.hold = std::max(result.hold, militia.rules.pressure);
		if (verbose && step % 300 == 0)
		{
			std::printf("    %6.1f s  %d stars%s v %.1f at (%.0f %.0f) pressure %.2f escape %.1f |", militia.time, militia.rules.stars, militia.searching() ? " blue" : "", car.v, car.pose.at.x, car.pose.at.y, militia.rules.pressure, militia.rules.escape);
			for (int i = 0; i < Militia::Count; i++)
			{
				const Patrol& p = militia.units[i];
				if (p.out()) std::printf(" %c%d:%.0fm/%.0f/%.0f%s%s", p.kind == Unit::Officer ? 'o' : p.kind == Unit::Van ? 'v' : 'c', i, dist(p.pose.at, car.pose.at), p.speed, p.wish, p.sees ? "*" : "", p.duty == Duty::Leave ? "-" : p.duty == Duty::Block ? "#" : "");
			}
			if (militia.air.up) std::printf(" h:%.0fm z%.0f%s", dist(militia.air.pose.at, car.pose.at), militia.air.pose.at.z, militia.air.lit ? "*" : "");
			std::printf("\n");
		}
	}
	result.stats = militia.stats;
	result.mean = result.km * 1000 / std::max(1.0, result.seconds);
	return result;
}

int main(int argc, char** argv)
{
	const std::string root = argc > 1 ? argv[1] : ".";
	City city;
	CHECK(city.map.load(Json::parse(readFile(root + "/Data/world/roads.json"))), "roads.json");
	city.walls.load(Json::parse(readFile(root + "/Data/world/collision.json")));
	std::printf("%zu walls\n", city.walls.blocks.size());

	const std::string fleet = readFile(root + "/Data/vehicles/fleet.json");
	TestCar tico, aro, dac, porsche, cruiser, van;
	CHECK(tico.load(fleet, 7, 3.34, 1.4) && aro.load(fleet, 15, 4.03, 1.77) && dac.load(fleet, 9, 7.46, 2.5) && porsche.load(fleet, 21, 4.29, 1.78) && cruiser.load(fleet, 8, 4.34, 1.64) && van.load(fleet, 31, 5.04, 2.12), "fleet.json");
	tico.name = "Tico", aro.name = "ARO 244", dac.name = "DAC", porsche.name = "930";
	const Vec start = StreetMap::fromRef(-290, 0, 180);
	const int only = argc > 2 ? std::atoi(argv[2]) : -1;
	verbose = argc > 3;

	if (argc > 2 && !std::strcmp(argv[2], "sweep"))
	{
		// Many chases from several places: how often each car gets away at each star count.
		const Vec places[] = { start, StreetMap::fromRef(-290, 0, 60), StreetMap::fromRef(0, 0, 0), StreetMap::fromRef(-180, 0, -120), StreetMap::fromRef(120, 0, 200), StreetMap::fromRef(-420, 0, 120) };
		std::printf("%-9s %-5s %7s %7s %7s %7s %6s %6s %6s %6s %6s\n", "car", "stars", "escaped", "caught", "running", "seconds", "hits", "walls", "blocks", "slips", "shots");
		for (const TestCar& car : { tico, aro, dac, porsche })
			for (const int stars : { 1, 2, 3, 4, 5 })
			{
				int escaped = 0, caught = 0, running = 0, hits = 0, blocks = 0, slips = 0, shots = 0;
				double seconds = 0, wall = 0;
				for (int k = 0; k < 12; k++)
				{
					double s = 0;
					const int link = city.map.nearest(places[k % 6], 0, 80, &s);
					const Pose from = city.map.links[link].curve.sample(s);
					const Result r = chase(city, cruiser, van, car, from.at, from.yaw, stars, Plan::Flee, 101u + 13 * k, 300);
					escaped += r.escaped, caught += r.caught, running += !r.escaped && !r.caught;
					hits += r.stats.hits, blocks += r.stats.blocks, slips += r.slips, shots += r.stats.shots, seconds += r.seconds, wall += r.wallHits;
				}
				std::printf("%-9s %-5d %7d %7d %7d %7.0f %6d %6.0f %6d %6d %6d\n", car.name.c_str(), stars, escaped, caught, running, seconds / 12, hits, wall, blocks, slips, shots);
				CHECK(stars > 2 || caught < 6, "%s should usually get away from %d stars", car.name.c_str(), stars);
			}
		return failures ? 1 : 0;
	}

	int index = 0;
	std::printf("%-11s %-5s %-7s %-8s %6s %6s %6s %5s %5s %5s %6s %6s %6s\n", "car", "stars", "driver", "outcome", "time", "km", "m/s", "units", "hits", "walls", "blocks", "slips", "shots");
	for (const TestCar& car : { tico, aro, dac, porsche })
		for (const int stars : { 1, 2, 3, 5 })
			for (const Plan plan : { Plan::Flee, Plan::GiveUp })
			{
				if (only >= 0 && index++ != only) continue;
				const Result r = chase(city, cruiser, van, car, start, 0, stars, plan, 11u + stars, 240);
				std::printf("%-11s %-5d %-7s %-8s %6.1f %6.2f %6.1f %5d %5d %5.0f %6d %6d %6d  nearest %.1f sightings %d reversals %d lost %.0f s\n", car.name.c_str(), stars, plan == Plan::Flee ? "flees" : "stops", r.escaped ? "escaped" : r.caught ? "caught" : "running",
					r.seconds, r.km, r.mean, r.stats.deployed, r.stats.hits, r.wallHits, r.stats.blocks, r.slips, r.stats.shots, r.nearest, r.stats.sightings, r.stats.reversals, r.stats.lost);
				if (plan == Plan::GiveUp) CHECK(r.caught, "somebody who stops has to be arrested: %s, %d stars", car.name.c_str(), stars);
			}
	if (only < 0)
	{
		// The garage's five-star chase: the cars stand round the player until the first press of the throttle, however long that takes.
		const Result r = chase(city, cruiser, van, tico, start, 0, 5, Plan::Flee, 16, 240, 25);
		std::printf("From the grid after 25 s: %s at %.1f s, %.2f km, %d units, nearest %.1f m, moved %.2f m while waiting\n", r.escaped ? "escaped" : r.caught ? "caught" : "running", r.seconds, r.km, r.stats.deployed, r.nearest, r.crept);
		CHECK(r.crept < 0.5, "the cars on the grid have to wait");
		CHECK(r.km > 0.05 && r.seconds > 30 && r.stats.deployed >= 5, "and then the chase has to begin");
	}
	if (only < 0)
	{
		// Out of town: the ring road, the seaside and the mountain road, in the middle of the longest stretch of each.
		struct Away { const char* cls; int vehicles; };
		for (const Away& away : { Away{ "avenue", 60 }, Away{ "seaside", 60 }, Away{ "pass", 26 } })
		{
			int road = -1;
			for (size_t i = 0; i < city.map.edges.size(); i++)
				if (city.map.classes[city.map.edges[i].cls].name == away.cls && (road < 0 || city.map.edges[i].curve.length > city.map.edges[road].curve.length)) road = static_cast<int>(i);
			CHECK(road >= 0, "no %s", away.cls);
			if (road < 0) continue;
			const Curve& way = city.map.edges[road].curve;
			for (const Plan plan : { Plan::Flee, Plan::GiveUp })
				for (const int stars : { 2, 3, 5 })
				{
					double s = 0;
					const Pose middle = way.sample(way.length * 0.5);
					const int link = city.map.nearest(middle.at, middle.yaw, 60, &s);
					const Pose from = link >= 0 ? city.map.links[link].curve.sample(s) : middle;
					const Result r = chase(city, cruiser, van, tico, from.at, from.yaw, stars, plan, 31u + stars, 240, 0, away.vehicles);
					std::printf("%-9s %d stars, %s: %s after %.0f s, %.2f km, %d units, nearest %.0f m, %d walls\n", away.cls, stars, plan == Plan::Flee ? "flees" : "stops", r.escaped ? "escaped" : r.caught ? "caught" : "running", r.seconds, r.km, r.stats.deployed, r.nearest, static_cast<int>(r.wallHits));
					CHECK(r.stats.deployed > 0 && r.nearest < 90, "%s: no patrol came near", away.cls);
					CHECK(r.escaped || r.caught, "%s: the chase never ends", away.cls);
					CHECK(plan == Plan::Flee || r.caught, "%s: somebody who stops has to be arrested", away.cls);
				}
		}
	}
	return failures ? 1 : 0;
}
