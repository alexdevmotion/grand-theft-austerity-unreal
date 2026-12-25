#pragma once

#include "Json.h"

#include <array>
#include <string>
#include <vector>

/**
 * Magistrala II without the engine: two Arad trains, the platform, the announcements and lost property.
 * Metres in the frame of the station that the passenger is at or nearest to: x east, z south, the island platform in the middle.
 */
namespace Away
{
	struct Point { double x = 0, z = 0; };
	double Range(Point a, Point b);
	double Smooth(double t);
	double Clamp(double v, double lo, double hi);

	struct Box { double x, z, w, d; };
	struct Seat { double x, z; int side; bool free; };
	struct Car { double minZ, maxZ; std::vector<double> doors; std::vector<Box> obstacles; std::vector<Seat> seats; };
	struct Call { std::string text, english; double seconds = 2; };
	struct Item { std::string name, brief, english; int to = 0; };

	/** What never changes: the train, the platform, the stops and the words. */
	struct Line
	{
		std::vector<Car> cars;
		double halfBody = 1.55, halfWidth = 1.43, doorWidth = 1.4;
		double track = 5.64, edge = 4, halfLength = 57;
		std::vector<std::string> stops;
		Point spawn, stairs, counter, leftBehind;
		std::vector<Item> items;
		int fare = 1, reward = 23;
		std::vector<std::pair<std::string, Call>> calls;

		bool Load(const Json& Train, const Json& Transit, const Json& Metro);
		const Call* Find(const std::string& Id) const;
		int Last() const { return int(stops.size()) - 1; }
	};

	/** One train. It stops for 16 s and then takes 18 s to the next station, for ever. +1 is towards Pipera. */
	struct Service
	{
		static constexpr double Span = 360, Cycle = 36;
		int direction = 1;
		double phase = 0;

		double Doors() const { return Smooth(Clamp(phase - 1 < 17 - phase ? phase - 1 : 17 - phase, 0, 1)); }
		bool CanBoard() const { return Doors() > 0.96 && phase < 15.15; }
		/** Seconds to the doors, or -1 when they are shut. */
		double UntilClose() const { return phase > 16 ? -1 : 16 - phase; }
		bool Rolling() const { return phase > 18; }
		double Progress() const { return phase > 18 ? (phase - 18) / 18 : 0; }
		double Speed() const { const double t = Progress(); return Span * 6 * t * (1 - t) / 18; }
		double Metres() const { return Span * Smooth(Progress()); }
		double Wait() const { return phase < 2 ? 2 - phase : CanBoard() ? 0 : Cycle + 2 - phase; }
		/** Where the middle of the train is, seen from the nearest station. */
		double Z() const;
		/** True at the moment it reaches the next station. */
		bool Advance(double dt);
	};

	/** What a saved game remembers. */
	struct RailBook
	{
		/** Item in the hand, from 1. */
		int parcel = 0;
		/** Bits by item and by station. */
		int returned = 0, visited = 0;
	};

	struct Rider
	{
		Point at;
		/** The way he looks, as the original's yaw. */
		double yaw = 0;
		/** The stick is held. */
		bool moving = false;
	};

	enum class Rail
	{
		Say,       // text for a small note, value is seconds
		Call,      // an announcement, id is the cue
		Cue,       // a sound
		Board, Alight,
		Arrive,    // value is the station
		Jump,      // the frame moved to the next station by value metres
		Walk,      // go along `way`
		Put,       // stand at way[0] at once
		Street,    // climbed the stairs
		Skip,      // time went by, value is seconds
		Sit, Stand,
		Found,     // value is the item
		Returned   // value is lei
	};
	struct RailNote
	{
		Rail kind;
		std::string id;
		double value = 0;
		std::vector<Point> way;
	};

	class Journey
	{
	public:
		Journey(const Line& Line, int Station, RailBook& Book);

		int station;
		/** [0] towards Pipera on the east track, [1] towards Depoul I.M.G.B. */
		std::array<Service, 2> trains;
		/** Index of the train he is in, or -1. */
		int aboard = -1;
		const Seat* seat = nullptr;
		std::vector<RailNote> notes;

		void Step(double dt, const Rider& Who);
		void Use();
		/** X. Leave the train at the next chance, or the station when on the platform. */
		void Leave();
		/** Space. Let the time go by to just before something happens. */
		void Skip();
		void StandUp();

		std::string Prompt() const;
		/** Where the thing that Use() would use is. */
		Point Focus() const;
		std::string Guidance() const;
		/** "Arrives in 12 s" for the board over the platform. */
		std::string Board(int Train) const;
		/** The station he is nearest to. It changes half way through the tunnel. */
		int Visual() const;
		int Preview() const;
		bool IsEnd(int Train) const { return !Exists(station + trains[Train].direction); }
		bool Leaving() const { return exitNext; }
		double Time() const { return time; }
		bool Skipping() const { return skipping > 0; }
		static const char* Side(int Direction) { return Direction > 0 ? "Pipera" : "Depoul I.M.G.B."; }
		/** Position in a train, its nose towards -z. */
		Point Inside(int Train, Point At) const;
		Point Outside(int Train, Point Local) const;
		const std::string& Stop(int I) const { return line.stops[size_t(I)]; }

	private:
		const Line& line;
		RailBook& book;
		Rider who;
		double time = 0, hintAt = 0, skipping = 0, attention = 29, speakingUntil = 0;
		bool exitNext = false, forced = false, warned = false;
		int atDoor = -1;
		double wayUntil = 0;
		std::string spoken[2];

		struct Doorway { double gap = 1e9, z = 0; const Car* car = nullptr; };
		Doorway Nearest(int Train) const;
		bool Exists(int I) const { return I >= 0 && I <= line.Last(); }
		const Seat* NearSeat() const;
		/** He looks at a free seat within reach. */
		bool AtSeat() const;
		bool OnStairs() const;
		bool AtCounter() const;
		bool AtFind() const;
		int Requested() const;
		void Note(Rail Kind, const std::string& Id = {}, double Value = 0, std::vector<Point> Way = {});
		void Advance(double dt);
		void Announce();
		void In(int Train);
		void Out(int Train);
		void Counter();
	};
}
