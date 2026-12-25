#include "Metro.h"

#include <algorithm>
#include <cmath>

namespace Away
{
	namespace
	{
		constexpr double DoorReach = 1.79;
		/** Down the coach between the knees, and clear of the train on the platform. */
		constexpr double Aisle = -0.15, Clear = -2.55;

		std::string Lower(std::string Text)
		{
			for (char& C : Text) C = char(std::tolower(static_cast<unsigned char>(C)));
			return Text;
		}
		std::string Whole(double Value) { return std::to_string(int(std::ceil(Value))); }
		Point At(const Json& J) { return {J["x"].num(), J["z"].num()}; }
	}

	double Range(Point a, Point b) { return std::hypot(a.x - b.x, a.z - b.z); }
	double Smooth(double t) { return t * t * (3 - 2 * t); }
	double Clamp(double v, double lo, double hi) { return v < lo ? lo : v > hi ? hi : v; }

	// ---- Data ----

	bool Line::Load(const Json& Train, const Json& Transit, const Json& Metro)
	{
		cars.clear();
		stops.clear();
		items.clear();
		calls.clear();
		halfBody = Train["halfBody"].num(halfBody);
		halfWidth = Train["halfWidth"].num(halfWidth);
		doorWidth = Train["door"].num(doorWidth);
		for (const Json& C : Train["cars"].items)
		{
			Car& To = cars.emplace_back();
			To.minZ = C["minZ"].num();
			To.maxZ = C["maxZ"].num();
			for (const Json& D : C["doors"].items) To.doors.push_back(D.num());
			for (const Json& O : C["obstacles"].items) To.obstacles.push_back({O["x"].num(), O["z"].num(), O["w"].num(), O["d"].num()});
			for (const Json& S : C["seats"].items) To.seats.push_back({S["x"].num(), S["z"].num(), S["side"].integer(1), S["available"].num() > 0});
		}
		const Json& P = Transit["platform"];
		track = P["trackX"].num(track);
		edge = P["halfWidth"].num(edge);
		halfLength = P["halfLength"].num(halfLength);
		spawn = At(P["spawn"]);
		stairs = At(P["stairs"]);
		for (const Json& S : Transit["metro"].items) stops.push_back(S["name"].text);
		fare = Metro["fare"].integer(fare);
		reward = Metro["reward"].integer(reward);
		counter = At(Metro["counter"]);
		leftBehind = At(Metro["leftBehind"]);
		for (const Json& I : Metro["parcels"].items) items.push_back({I["name"].text, I["short"].text, I["english"].text, I["to"].integer()});
		for (const auto& C : Metro["lines"].fields) calls.push_back({C.first, {C.second["text"].text, C.second["english"].text, C.second["seconds"].num(2)}});
		return cars.size() == 4 && stops.size() == items.size() && stops.size() > 1;
	}

	const Call* Line::Find(const std::string& Id) const
	{
		for (const auto& C : calls)
			if (C.first == Id) return &C.second;
		return nullptr;
	}

	// ---- The train ----

	double Service::Z() const
	{
		const double along = direction * Metres();
		return -(along - Span * std::floor((along + Span / 2) / Span));
	}

	bool Service::Advance(double dt)
	{
		phase += dt;
		if (phase < Cycle) return false;
		phase -= Cycle;
		return true;
	}

	// ---- The passenger ----

	Journey::Journey(const Line& Line, int Station, RailBook& Book) : station(Station), line(Line), book(Book)
	{
		// The train that can be used from this end comes first.
		const bool terminus = Station == Line.Last();
		trains[0] = {1, Service::Cycle - (terminus ? 11.1 : 3.1)};
		trains[1] = {-1, Service::Cycle - (terminus ? 3.1 : 11.1)};
		who.at = Line.spawn;
		book.visited |= 1 << Station;
		Note(Rail::Say, "Magistrala II / " + Stop(Station), 3.3);
	}

	void Journey::Note(Rail Kind, const std::string& Id, double Value, std::vector<Point> Way) { notes.push_back({Kind, Id, Value, std::move(Way)}); }

	Point Journey::Inside(int Train, Point P) const
	{
		const Service& T = trains[size_t(Train)];
		return {P.x * T.direction - line.track, (P.z - T.Z()) * T.direction};
	}

	Point Journey::Outside(int Train, Point L) const
	{
		const Service& T = trains[size_t(Train)];
		return {(L.x + line.track) * T.direction, L.z * T.direction + T.Z()};
	}

	int Journey::Visual() const
	{
		if (aboard < 0) return station;
		const Service& T = trains[size_t(aboard)];
		return T.Metres() >= Service::Span / 2 ? station + T.direction : station;
	}

	Journey::Doorway Journey::Nearest(int Train) const
	{
		// From the platform it is where the door is going to stop.
		const double z = Train == aboard ? Inside(Train, who.at).z : who.at.z * trains[size_t(Train)].direction;
		Doorway best;
		for (const Car& C : line.cars)
			for (double D : C.doors)
				if (std::fabs(D - z) < best.gap) best = {std::fabs(D - z), D, &C};
		return best;
	}

	int Journey::Preview() const
	{
		if (aboard >= 0) return aboard;
		if (who.at.x > 0.38) return 0;
		if (who.at.x < -0.38) return 1;
		if (book.parcel && line.items[size_t(book.parcel - 1)].to != station) return line.items[size_t(book.parcel - 1)].to > station ? 0 : 1;
		return station != line.Last() ? 0 : 1;
	}

	bool Journey::OnStairs() const { return aboard < 0 && Range(who.at, line.stairs) < 2.99; }
	bool Journey::AtCounter() const { return aboard < 0 && who.at.z >= 28.8 && Range(who.at, line.counter) < 2.35; }
	bool Journey::AtFind() const
	{
		return aboard < 0 && !book.parcel && !(book.returned & (1 << station)) && who.at.x > 0 && Range(who.at, line.leftBehind) < 2.45;
	}

	int Journey::Requested() const
	{
		if (aboard < 0) return station;
		const Service& T = trains[size_t(aboard)];
		const int next = station + T.direction;
		return T.phase >= 15.15 && Exists(next) ? next : station;
	}

	const Seat* Journey::NearSeat() const
	{
		if (aboard < 0 || seat) return nullptr;
		const Point me = Inside(aboard, who.at);
		// His look in the frame of the coach. The other train is turned round.
		const double yaw = who.yaw + (trains[size_t(aboard)].direction < 0 ? M_PI : 0);
		const Seat* best = nullptr;
		double score = 1.94;
		for (const Car& C : line.cars)
		{
			if (me.z < C.minZ || me.z > C.maxZ) continue;
			for (const Seat& S : C.seats)
			{
				if (!S.free) continue;
				const double dx = S.x - me.x, dz = S.z - me.z, gap = std::hypot(dx, dz);
				if (gap > 1.68 || gap < 1e-6) continue;
				const double match = gap + 0.53 * (1 + (std::sin(yaw) * dx + std::cos(yaw) * dz) / gap);
				if (match < score)
				{
					score = match;
					best = &S;
				}
			}
		}
		return best;
	}

	bool Journey::AtSeat() const
	{
		const Seat* s = NearSeat();
		if (!s) return false;
		const Point me = Inside(aboard, who.at);
		const double yaw = who.yaw + (trains[size_t(aboard)].direction < 0 ? M_PI : 0), dx = s->x - me.x, dz = s->z - me.z;
		// Doors are never far, so a seat counts first when he looks straight at it.
		return -(std::sin(yaw) * dx + std::cos(yaw) * dz) > 0.85 * std::hypot(dx, dz);
	}

	std::string Journey::Prompt() const
	{
		if (time < wayUntil) return "";
		if (OnStairs()) return "Climb to the street, " + Stop(station);
		if (AtFind()) return "Take the " + Lower(line.items[size_t(station)].brief);
		if (AtCounter())
		{
			const Item* mine = book.parcel ? &line.items[size_t(book.parcel - 1)] : nullptr;
			return mine && mine->to == station ? "Return the " + Lower(mine->brief) : "Lost property";
		}
		if (seat) return "Stand up";
		const int t = Preview();
		const Service& T = trains[size_t(t)];
		if (Nearest(t).gap < DoorReach && !AtSeat())
		{
			if (atDoor >= 0) return "Stop waiting for the doors";
			if (aboard >= 0)
			{
				if (exitNext) return "Stay on the train";
				return T.CanBoard() ? "Step out at " + Stop(station) : "Get off at " + Stop(Requested());
			}
			if (std::fabs(who.at.x) > 1.21 && std::fabs(who.at.x) < line.edge + 0.3 && !IsEnd(t))
				return std::string(T.CanBoard() ? "Board" : "Wait and board") + ", " + Side(T.direction);
		}
		return NearSeat() ? "Sit down" : "";
	}

	Point Journey::Focus() const
	{
		if (OnStairs()) return line.stairs;
		if (AtFind()) return line.leftBehind;
		if (AtCounter()) return {0, 28.9};
		if (seat) return Outside(aboard, {seat->x, seat->z});
		const int t = Preview();
		const Doorway d = Nearest(t);
		if (d.gap < DoorReach && !AtSeat()) return aboard >= 0 ? Outside(t, {-1.5, d.z}) : Point{(line.track - 1.5) * trains[size_t(t)].direction, d.z * trains[size_t(t)].direction};
		if (const Seat* s = NearSeat()) return Outside(aboard, {s->x, s->z});
		return who.at;
	}

	std::string Journey::Guidance() const
	{
		if (exitNext) return "Getting off at " + Stop(Requested());
		const int t = Preview();
		const Service& T = trains[size_t(t)];
		const Doorway d = Nearest(t);
		if (aboard >= 0)
		{
			if (T.Rolling() && Exists(station + T.direction)) return "Next: " + Stop(station + T.direction);
			if (T.phase < 1.96) return "Arriving at " + Stop(station);
			if (T.phase >= 15.15) return "Atenție, se închid ușile!";
			return d.gap < DoorReach ? "Leave the train here" : "Walk to an open door";
		}
		const int to = book.parcel ? line.items[size_t(book.parcel - 1)].to : -1;
		if (to == station) return "Lost property: " + Whole(Range(who.at, line.counter)) + " m to the booth";
		if ((to >= 0 && (to - station) * T.direction < 0) || IsEnd(t)) return std::string("Cross the platform for ") + Side(-T.direction);
		if (std::fabs(who.at.x) < 1.22)
		{
			if (to >= 0) return std::string("Take the train towards ") + Side(T.direction);
			if (who.at.z > 30 && !(book.returned & (1 << station))) return "Lost property: look on the bench just past the booth";
			return "Choose a side of the platform";
		}
		if (d.gap > DoorReach) return Whole(d.gap) + " m to the nearest door";
		if (T.CanBoard()) return "Board the train";
		if (T.phase >= 15.15 && T.phase < 18) return "Atenție, se închid ușile!";
		return "Train in " + Whole(T.Wait()) + " s";
	}

	std::string Journey::Board(int Train) const
	{
		const Service& T = trains[size_t(Train)];
		if (Train == aboard && T.Rolling()) return std::to_string(int(std::lround(T.Speed() * 3.6))) + " km/h";
		if (IsEnd(Train)) return "End of line";
		if (T.CanBoard()) return "Doors open, " + Whole(T.UntilClose()) + " s";
		if (T.phase <= 1.96) return "Arriving";
		if (T.phase < 18) return "Closing";
		return "Arrives in " + Whole(T.Wait()) + " s";
	}

	// ---- What he does ----

	void Journey::In(int Train)
	{
		const Doorway d = Nearest(Train);
		atDoor = -1;
		wayUntil = time + 2.6;
		Note(Rail::Walk, {}, 0, {Outside(Train, {-2.2, d.z}), Outside(Train, {Aisle, d.z})});
	}

	void Journey::Out(int Train)
	{
		const Doorway d = Nearest(Train);
		const Point me = Inside(Train, who.at);
		StandUp();
		exitNext = false;
		atDoor = -1;
		wayUntil = time + 3.4;
		std::vector<Point> way;
		if (d.gap > 0.5) way.push_back(Outside(Train, {Aisle, me.z}));
		way.push_back(Outside(Train, {Aisle, d.z}));
		way.push_back(Outside(Train, {Clear, d.z}));
		Note(Rail::Walk, {}, 0, std::move(way));
	}

	void Journey::StandUp()
	{
		if (!seat) return;
		seat = nullptr;
		Note(Rail::Stand);
	}

	void Journey::Counter()
	{
		if (book.parcel)
		{
			const int which = book.parcel - 1;
			const Item& mine = line.items[size_t(which)];
			if (mine.to != station)
			{
				Note(Rail::Say, "Please take it to " + Stop(mine.to) + ", towards " + Side(mine.to > station ? 1 : -1), 5);
				return;
			}
			book.parcel = 0;
			book.returned |= 1 << which;
			Note(Rail::Cue, "till");
			Note(Rail::Returned, "m2Owner" + std::to_string(which), line.reward);
			return;
		}
		int missing = !(book.returned & (1 << station)) ? station : -1;
		for (int i = 0; missing < 0 && i <= line.Last(); i++)
			if (!(book.returned & (1 << i))) missing = i;
		Note(Rail::Cue, "paper");
		if (missing < 0) Note(Rail::Say, "All four items returned. Mulțumim, Ilie!", 6);
		else if (missing == station) Note(Rail::Say, "Walk past the booth on the right. Check the first bench for a " + Lower(line.items[size_t(missing)].brief) + ".", 6);
		else Note(Rail::Say, "Something was left on a bench at " + Stop(missing) + ".", 6);
	}

	void Journey::Use()
	{
		if (time < wayUntil) return;
		if (OnStairs()) return Leave();
		if (AtCounter()) return Counter();
		if (AtFind())
		{
			book.parcel = station + 1;
			Note(Rail::Cue, "paper");
			Note(Rail::Found, line.items[size_t(station)].english, station);
			return;
		}
		if (seat) return StandUp();
		const int t = Preview();
		const Service& T = trains[size_t(t)];
		if (Nearest(t).gap < DoorReach && !AtSeat())
		{
			if (atDoor >= 0)
			{
				atDoor = -1;
				return;
			}
			if (aboard >= 0)
			{
				if (T.CanBoard()) Out(t);
				else exitNext = !exitNext;
				return;
			}
			if (std::fabs(who.at.x) > 1.21 && !IsEnd(t))
			{
				// An early press is kept until the doors open. Walking away forgets it.
				if (T.CanBoard()) In(t);
				else atDoor = t;
				return;
			}
		}
		if (const Seat* s = NearSeat())
		{
			seat = s;
			Note(Rail::Sit, {}, 0, {Outside(aboard, {s->x - s->side * 0.06, s->z})});
			return;
		}
		Note(Rail::Say, Guidance(), 1.8);
	}

	void Journey::Leave()
	{
		if (time < wayUntil) return;
		atDoor = -1;
		if (aboard < 0) return Note(Rail::Street);
		if (trains[size_t(aboard)].CanBoard()) Out(aboard);
		else exitNext = !exitNext;
	}

	void Journey::Skip()
	{
		if (time < wayUntil) return;
		const int t = Preview();
		const Service& T = trains[size_t(t)];
		if (IsEnd(t)) return;
		if (aboard >= 0 && exitNext && Requested() == station) return;
		// Stop just before the doors open. Boarding is always the player's own step.
		const double delta = aboard >= 0 ? Service::Cycle - T.phase : T.Wait() - 1.6;
		if (delta <= 0.1) return;
		skipping = 0.32;
		Advance(delta);
		Note(Rail::Skip, {}, delta);
	}

	void Journey::Advance(double dt)
	{
		const int before = Visual();
		const Point local = aboard >= 0 ? Inside(aboard, who.at) : Point();
		for (int i = 0; i < 2; i++)
		{
			Service& T = trains[size_t(i)];
			if (!T.Advance(dt) || aboard != i) continue;
			station += T.direction;
			forced = false;
			book.visited |= 1 << station;
			hintAt = time + 1.8;
			Note(Rail::Arrive, {}, station);
		}
		const int after = Visual();
		if (after != before) Note(Rail::Jump, {}, Service::Span * trains[size_t(aboard)].direction);
		if (aboard >= 0) who.at = Outside(aboard, local);
	}

	void Journey::Step(double dt, const Rider& Who)
	{
		who = Who;
		time += dt;
		skipping = std::max(0.0, skipping - dt);
		Advance(dt);

		// He is wherever his feet are.
		if (aboard < 0)
		{
			for (int i = 0; i < 2; i++)
			{
				const Point me = Inside(i, who.at);
				if (std::fabs(me.x) > line.halfWidth - 0.05) continue;
				for (const Car& C : line.cars)
					if (me.z > C.minZ && me.z < C.maxZ) aboard = i;
				if (aboard < 0) continue;
				if (time < wayUntil) wayUntil = time;
				atDoor = -1;
				Note(Rail::Board, {}, trains[size_t(i)].direction);
				break;
			}
		}
		else if (Inside(aboard, who.at).x < -line.halfBody - 0.12)
		{
			aboard = -1;
			seat = nullptr;
			exitNext = false;
			Note(Rail::Alight, {}, station);
		}
		if (seat && who.moving) StandUp();

		if (aboard >= 0)
		{
			const int t = aboard;
			const Service& T = trains[size_t(t)];
			if (time >= wayUntil)
			{
				if (exitNext && T.CanBoard() && T.phase < 11) Out(t);
				else if (IsEnd(t) && T.phase > 1.92 && T.CanBoard())
				{
					if (!forced) Note(Rail::Say, "Last playable stop: " + Stop(station), 4);
					forced = true;
					Out(t);
				}
			}
			if (IsEnd(t) && T.phase > 15.3)
			{
				// He held on to a pole. The driver sees him out.
				const Doorway d = Nearest(t);
				Note(Rail::Put, {}, 0, {Outside(t, {Clear, d.z})});
			}
			if (hintAt > 0 && time > hintAt)
			{
				hintAt = 0;
				if (book.parcel && line.items[size_t(book.parcel - 1)].to == station)
					Note(Rail::Say, "This is your stop. Take the " + Lower(line.items[size_t(book.parcel - 1)].brief) + " to the booth.", 5);
			}
		}
		if (atDoor >= 0)
		{
			if (who.moving || Nearest(atDoor).gap > DoorReach) atDoor = -1;
			else if (trains[size_t(atDoor)].CanBoard()) In(atDoor);
		}

		// Nobody is left standing in a closing door.
		const int near = Preview();
		const Service& T = trains[size_t(near)];
		const Point me = Inside(near, who.at);
		const bool sill = me.x > -2.0 && me.x < -1.08 && Nearest(near).gap < line.doorWidth / 2;
		if (T.phase < 15.1 || T.phase > 17) warned = false;
		else if (sill && !warned)
		{
			warned = true;
			const double z = Nearest(near).z;
			wayUntil = time + 0.7;
			Note(Rail::Walk, {}, 0, {Outside(near, {me.x > -1.55 ? Aisle : -2.4, z})});
		}
		Announce();
	}

	// ---- Loudspeakers ----

	void Journey::Announce()
	{
		const auto Warning = [](const Service& T) { return T.direction > 0 ? "m2Close" : "m2CloseB"; };
		const auto Length = [this](const std::string& Id) { const Call* C = line.Find(Id); return C ? C->seconds : 2.0; };
		for (int i = 0; i < 2; i++)
		{
			const Service& T = trains[size_t(i)];
			const bool in = aboard == i;
			const double left = T.UntilClose();
			std::string next;
			if (left < 0)
			{
				if (in && Exists(station + T.direction) && T.Speed() > 6) next = "m2Next" + std::to_string(station + T.direction);
			}
			else if (in && left > 14) next = "m2At" + std::to_string(station);
			else if (!Exists(station + T.direction)) {}
			else if (T.Doors() > 0.93 && left - Length(Warning(T)) - 0.58 <= 0 && left > 0.94) next = Warning(T);
			else if (!in && left < 14.72 && left > 10) next = T.direction > 0 ? "m2Pipera" : "m2Imgb";
			std::string& said = spoken[i];
			if (next.empty())
			{
				if (left < 0 && T.Doors() <= 0) said.clear();
				continue;
			}
			if (said == next || (aboard >= 0 && !in)) continue;
			const bool closing = next.rfind("m2Close", 0) == 0;
			if (time < speakingUntil && !closing && !in) continue;
			said = next;
			speakingUntil = time + Length(next) + 0.19;
			Note(Rail::Call, next, closing ? 1 : 0);
		}
		if (aboard < 0 && time >= attention && time >= speakingUntil && trains[0].UntilClose() < 0 && trains[1].UntilClose() < 0)
		{
			attention = time + 92;
			speakingUntil = time + Length("m2Line");
			Note(Rail::Call, "m2Line");
		}
	}
}
