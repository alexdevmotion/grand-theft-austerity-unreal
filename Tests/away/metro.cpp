// A passenger who does as he is told: buys a ticket, rides the whole line both ways and takes four lost things home.
#include "Core/Metro.h"
#include "check.h"

#include <algorithm>
#include <cmath>
#include <map>

using namespace Away;

namespace
{
	Line line;

	struct Trip
	{
		RailBook book;
		Journey ride;
		Rider me;
		std::vector<Point> way;
		std::map<std::string, int> heard;
		std::map<Rail, int> seen;
		int street = 0, earned = 0;
		double jumped = 0;

		explicit Trip(int Station) : ride(line, Station, book) { me.at = line.spawn; }

		void Drain()
		{
			for (const RailNote& N : ride.notes)
			{
				seen[N.kind]++;
				if (N.kind == Rail::Call) heard[N.id]++;
				if (N.kind == Rail::Walk) way = N.way;
				if (N.kind == Rail::Put) me.at = N.way[0];
				if (N.kind == Rail::Street) street++;
				if (N.kind == Rail::Returned) earned += int(N.value);
				if (N.kind == Rail::Jump) { jumped += N.value; for (Point& P : way) P.z += N.value; }
			}
			ride.notes.clear();
		}

		/** One tick. Inside a train the floor carries him. */
		void Step(double dt = 1 / 60.)
		{
			const int in = ride.aboard;
			const Point local = in >= 0 ? ride.Inside(in, me.at) : Point();
			std::vector<Point> path;
			if (in >= 0) for (Point P : way) path.push_back(ride.Inside(in, P));
			ride.Step(dt, me);
			if (in >= 0 && ride.aboard >= 0)
			{
				me.at = ride.Outside(in, local);
				for (size_t i = 0; i < path.size() && i < way.size(); i++) way[i] = ride.Outside(in, path[i]);
			}
			Drain();
			me.moving = false;
			if (way.empty()) return;
			const double left = Range(me.at, way[0]), go = std::min(left, 3.77 * dt);
			if (left > 1e-6) { me.at.x += (way[0].x - me.at.x) / left * go; me.at.z += (way[0].z - me.at.z) / left * go; }
			if (Range(me.at, way[0]) < 0.05) way.erase(way.begin());
		}
		void Wait(double seconds) { for (double t = 0; t < seconds; t += 1 / 60.) Step(); }
		void Use() { ride.Use(); Drain(); }
		/** From the platform into the train, however long it takes. */
		bool BoardTowards(int direction)
		{
			me.at = {direction * 3.0, 2.27};
			Step();
			if (ride.Prompt().empty()) return false;
			Use();
			for (int i = 0; i < 60 * 60 && ride.aboard < 0; i++) Step();
			Wait(1.5);
			return ride.aboard >= 0;
		}
	};
}

int main(int argc, char** argv)
{
	const std::string root = argc > 1 ? argv[1] : ".";
	const Json train = Json::parse(readFile(root + "/Data/away/train.json")), transit = Json::parse(readFile(root + "/Data/world/transit.json")),
			   metro = Json::parse(readFile(root + "/Data/away/metro.json"));
	CHECK(line.Load(train, transit, metro), "metro data");
	CHECK(line.Find("m2Next3") != nullptr, "announcements");

	{
		// The timetable: 16 s at the platform, 18 s in the tunnel, and nothing moves with a door open.
		Service s{1, 0};
		double open = 0, top = 0;
		for (int i = 0; i < 3600; i++)
		{
			s.Advance(0.01);
			if (s.CanBoard()) open += 0.01;
			if (s.Doors() > 0) CHECK(s.Speed() < 1e-9, "moves with open doors at %.2f", s.phase);
			top = std::max(top, s.Speed());
		}
		CHECK(open > 12 && open < 15, "open for %.1f s", open);
		CHECK(top > 29 && top < 31, "top speed %.1f m/s", top);
	}
	{
		// Unirii to Victoriei, staying on board.
		Trip t(0);
		CHECK(!t.BoardTowards(-1) || t.ride.aboard < 0, "boarded a train at the end of the line");
		CHECK(t.BoardTowards(1), "could not board at Unirii");
		for (int stop = 1; stop <= 3; stop++)
		{
			const int here = t.ride.station;
			for (int i = 0; i < 60 * 60 && t.ride.station == here; i++) t.Step();
			CHECK(t.ride.station == stop, "expected station %d, got %d", stop, t.ride.station);
			CHECK(t.heard["m2Next" + std::to_string(stop)] == 1, "announcement of the next stop %d", stop);
		}
		t.Wait(8);
		CHECK(t.ride.aboard < 0 && t.ride.station == 3, "still aboard at the last stop");
		CHECK(std::fabs(t.me.at.x) < line.edge, "left standing at x %.2f", t.me.at.x);
		CHECK(t.book.visited == 15, "visited %d", t.book.visited);
		CHECK(t.seen[Rail::Jump] == 3 && t.jumped == 1080, "%d jumps", t.seen[Rail::Jump]);
		CHECK(t.heard["m2At1"] == 1 && t.heard["m2Close"] >= 1, "calls %d %d", t.heard["m2At1"], t.heard["m2Close"]);
	}
	{
		// Asking for the next stop, and changing one's mind.
		Trip t(3);
		CHECK(t.BoardTowards(-1), "could not board at Victoriei");
		for (int i = 0; i < 9999 && !t.ride.trains[1].Rolling(); i++) t.Step();
		t.ride.Leave();
		CHECK(t.ride.Leaving(), "no stop request");
		t.ride.Leave();
		CHECK(!t.ride.Leaving(), "request not cancelled");
		t.ride.Leave();
		t.Wait(26);
		CHECK(t.ride.aboard < 0 && t.ride.station == 2, "at %d, aboard %d", t.ride.station, t.ride.aboard);
	}
	{
		// Seats, and time that flies.
		Trip t(1);
		CHECK(t.BoardTowards(1), "could not board at Universitate");
		// Down the coach to where the seats are out of reach of a door.
		t.me.at = t.ride.Outside(0, {-0.15, t.ride.Inside(0, t.me.at).z > -0 ? 4.4 : -33.6});
		t.me.yaw = -M_PI / 2;
		t.Step();
		if (t.ride.Prompt() == "Sit down")
		{
			t.Use();
			CHECK(t.ride.seat != nullptr, "not sitting");
			t.me.moving = true;
			t.ride.Step(1 / 60., t.me);
			CHECK(t.ride.seat == nullptr, "walking does not stand him up");
		}
		else CHECK(false, "no seat offered, but '%s'", t.ride.Prompt().c_str());
		t.Drain();
		// Within reach of a door, too, when he looks at the seat. Along the coach the door counts.
		t.me.at = t.ride.Outside(0, {0.2, 5.2});
		t.me.yaw = std::atan2(-(1.14 - 0.2), -(4.39 - 5.2));
		t.Step();
		CHECK(t.ride.Prompt() == "Sit down", "at the seat by the door: '%s'", t.ride.Prompt().c_str());
		t.me.yaw = 0;
		t.Step();
		CHECK(t.ride.Prompt() != "Sit down", "a seat he does not look at");
		const int from = t.ride.station;
		t.ride.Skip();
		t.Drain();
		CHECK(t.ride.station == from + 1, "skip went to %d", t.ride.station);
	}
	{
		// Four things to take home. Each is on the bench of one station and its owner waits at another.
		Trip t(0);
		int guard = 0;
		while (t.book.returned != 15 && guard++ < 40)
		{
			const int here = t.ride.station;
			if (!t.book.parcel && !(t.book.returned & (1 << here)))
			{
				t.me.at = {1.4, 20.4};
				t.Step();
				CHECK(t.ride.Prompt().rfind("Take the", 0) == 0, "no find at %d: %s", here, t.ride.Prompt().c_str());
				t.Use();
				CHECK(t.book.parcel == here + 1, "nothing in the hand");
			}
			int to = -1;
			if (t.book.parcel) to = line.items[size_t(t.book.parcel - 1)].to;
			else for (int i = 0; i < 4; i++) if (!(t.book.returned & (1 << i))) to = i;
			if (to < 0) break;
			if (to != t.ride.station)
			{
				CHECK(t.BoardTowards(to > t.ride.station ? 1 : -1), "no train to %d", to);
				for (int i = 0; i < 60 * 200 && t.ride.station != to; i++) t.Step();
				CHECK(t.ride.station == to, "wanted %d, at %d, aboard %d, x %.2f z %.2f", to, t.ride.station, t.ride.aboard, t.me.at.x, t.me.at.z);
				t.Wait(2);
				if (t.ride.aboard >= 0) t.ride.Leave();
				t.Drain();
				t.Wait(4);
				CHECK(t.ride.aboard < 0, "did not get out at %d", to);
			}
			if (t.book.parcel)
			{
				t.me.at = {1.0, 30.2};
				t.Step();
				CHECK(t.ride.Prompt().rfind("Return the", 0) == 0, "no counter: %s", t.ride.Prompt().c_str());
				t.Use();
			}
		}
		CHECK(t.earned == 92, "earned %d", t.earned);
		t.me.at = line.stairs;
		t.Step();
		t.Use();
		CHECK(t.street == 1, "no way out");
	}
	{
		// Nobody stays in a closing door.
		Trip t(1);
		for (int i = 0; i < 9999 && (t.ride.trains[0].phase < 14.9 || t.ride.trains[0].phase > 15.05); i++) t.Step();
		t.me.at = {line.track - 1.5, 2.27};
		t.Wait(1.4);
		const double x = t.ride.Inside(0, t.me.at).x;
		CHECK(x > -1.1 || x < -1.9, "stuck at %.2f", x);
	}
	std::printf("metro: %s\n", failures ? "FAILED" : "ok");
	return failures ? 1 : 0;
}
