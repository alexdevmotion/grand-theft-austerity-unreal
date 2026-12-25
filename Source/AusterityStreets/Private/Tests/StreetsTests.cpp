#include "Core/Incidents.h"
#include "Core/Militia.h"
#include "Core/Route.h"
#include "Misc/AutomationTest.h"
#include "Streets.h"

#if WITH_DEV_AUTOMATION_TESTS

using namespace Streets;

namespace
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter;
	const Vec Afi = StreetMap::fromRef(-290, 0, 180);

	/** The city's rules with the shipped data and no world around them. */
	struct FCity
	{
		StreetMap Map;
		Walls Solid;
		Parking Kerb;
		Traffic Cars{ Map };
		std::vector<Vec> Sites;
		Json Anchors = FStreets::ReadJson(TEXT("world/anchors.json"));
		bool bLoaded = false;

		explicit FCity(int32 Population)
		{
			const Json Fleet = FStreets::ReadJson(TEXT("streets/traffic.json"));
			bLoaded = Map.load(FStreets::ReadJson(TEXT("world/roads.json")));
			Map.addBuses(FStreets::ReadJson(TEXT("world/transit.json")));
			Solid.load(FStreets::ReadJson(TEXT("world/collision.json")));
			for (const auto& Site : Anchors["sites"].fields) Sites.push_back(StreetMap::fromRef(Site.second["x"].num(), 0, Site.second["z"].num()));
			Cars.fleet = readFleet(Fleet, District::City);
			Cars.population = Population;
			Cars.trams = 2;
			Cars.buses = 3;
			Cars.focus = Afi;
			Cars.reset(Population + 40);
			Cars.fill();
		}

		void Run(double Seconds)
		{
			for (double T = 0; T < Seconds; T += 1.0 / 30) Cars.step(1.0 / 30);
		}
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FStreetsTrafficTest, "Austerity.Streets.Traffic keeps the lights and keeps moving", Flags)
bool FStreetsTrafficTest::RunTest(const FString&)
{
	FCity City(170);
	if (!TestTrue(TEXT("The road graph loads"), City.bLoaded)) return false;
	City.Run(240);
	const TrafficStats& S = City.Cars.stats;
	AddInfo(FString::Printf(TEXT("%.1f km, %d red lights, %d collisions, longest wait %.0f s, %d tram and %d bus calls"), S.metres / 1000, S.redLights, S.collisions, S.longestWait, S.tramCalls, S.busCalls));
	TestEqual(TEXT("Cars through a red light"), S.redLights, 0);
	TestTrue(TEXT("At most one touch"), S.collisions <= 1);
	TestTrue(TEXT("Nobody waits three minutes"), S.longestWait < 180);
	TestTrue(TEXT("The city drives"), S.metres > 60000);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FStreetsBlackoutTest, "Austerity.Streets.A power cut stops the trams and nobody else", Flags)
bool FStreetsBlackoutTest::RunTest(const FString&)
{
	FCity City(140);
	City.Run(20);
	City.Cars.blackout = City.Map.blackout = true;
	City.Run(25);
	int32 Trams = 0, Rolling = 0;
	for (const Agent& A : City.Cars.agents)
		if (A.active && A.shape.kind == Kind::Tram) Trams++, Rolling += A.v > 0.1;
	TestTrue(TEXT("There are trams"), Trams > 0);
	TestEqual(TEXT("Trams moving without power"), Rolling, 0);
	const double Before = City.Cars.stats.metres;
	City.Run(60);
	TestTrue(TEXT("Cars still get about"), City.Cars.stats.metres - Before > 8000);
	City.Cars.blackout = City.Map.blackout = false;
	City.Run(40);
	Rolling = 0;
	for (const Agent& A : City.Cars.agents) Rolling += A.active && A.shape.kind == Kind::Tram && (A.v > 0.1 || A.dwell > 0);
	TestTrue(TEXT("A tram leaves again"), Rolling > 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FStreetsAccessTest, "Austerity.Streets.Trouble never cuts the story off", Flags)
bool FStreetsAccessTest::RunTest(const FString&)
{
	FCity City(120);
	Incidents Mischief(City.Map, City.Cars, City.Kerb);
	for (const Json& K : City.Anchors["kiosks"].items) Mischief.shops.push_back(StreetMap::fromRef(K["x"].num(), 0, K["z"].num()));
	TestTrue(TEXT("There are places to go"), City.Sites.size() >= 6);
	int32 Made = 0;
	for (size_t From = 0; From < City.Sites.size(); From++)
		for (size_t To = 0; To < City.Sites.size(); To++)
		{
			if (From == To) continue;
			Mischief.clear();
			City.Cars.focus = City.Sites[From];
			Mischief.hasGoal = true;
			Mischief.goal = City.Sites[To];
			Mischief.random.state = static_cast<uint32_t>(From * 31 + To * 977 + 5);
			for (const Trouble Kind : { Trouble::Crash, Trouble::Queue, Trouble::Crash }) Made += Mischief.start(Kind);
			if (!Mischief.reachable(City.Sites[From], City.Sites[To])) AddError(FString::Printf(TEXT("No way from site %d to site %d"), static_cast<int32>(From), static_cast<int32>(To)));
			for (const Incident& I : Mischief.active)
				if (dist(I.at.at, Mischief.goal) < 60) AddError(TEXT("Trouble on the doorstep of a mission"));
		}
	TestTrue(TEXT("The city did something"), Made > 20);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FStreetsJamTest, "Austerity.Streets.A dead jam lets the player through", Flags)
bool FStreetsJamTest::RunTest(const FString&)
{
	FCity City(0);
	Incidents Mischief(City.Map, City.Cars, City.Kerb);
	int32 On = INDEX_NONE;
	for (size_t L = 0; L < City.Map.links.size() && On < 0; L++)
	{
		const Link& K = City.Map.links[L];
		if (!K.turn && !K.tram && K.outer < 0 && K.inner >= 0 && K.curve.length > 70 && dist(K.curve.pts[0], Afi) < 260) On = static_cast<int32>(L);
	}
	if (!TestTrue(TEXT("There is a street"), On >= 0)) return false;
	for (int32 K = 0; K < 6; K++) City.Cars.add(City.Cars.fleet[0], On, 30 + K * 6.2, 0);
	for (Agent& A : City.Cars.agents) A.dead = A.active;
	const Pose Player = City.Map.links[On].curve.sample(22);
	double Waited = 0;
	bool bOpen = false;
	while (!bOpen && Waited < 60)
	{
		City.Cars.sirens.clear();
		Mischief.assist(1.0 / 30, Player, 0, true);
		City.Cars.step(1.0 / 30);
		Waited += 1.0 / 30;
		bOpen = true;
		for (const Agent& A : City.Cars.agents) bOpen &= !A.active || dist(A.pose.at, Player.at) > 14;
	}
	TestTrue(TEXT("The way is open in under 40 s"), bOpen && Waited < 40);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FStreetsKerbTest, "Austerity.Streets.Parked cars stand clear of lanes and doors", Flags)
bool FStreetsKerbTest::RunTest(const FString&)
{
	FCity City(0);
	City.Kerb.mind(City.Anchors, FStreets::ReadJson(TEXT("world/transit.json")), FStreets::ReadJson(TEXT("world/landmarks.json")), FStreets::ReadJson(TEXT("world/props.json")), FStreets::ReadJson(TEXT("world/lamps.json")));
	City.Kerb.lay(City.Map, City.Solid, City.Cars.fleet, 41);
	int32 Walled = 0, Blocking = 0;
	for (const Parked& P : City.Kerb.cars)
	{
		Walled += City.Solid.hits({ P.pose.at, P.pose.yaw, P.shape.length, P.shape.width }, 0);
		for (const Parking::Spot& C : City.Kerb.clearings) Blocking += dist(C.at, P.pose.at) < C.radius;
	}
	TestTrue(TEXT("The streets are lined with cars"), City.Kerb.cars.size() > 400);
	TestEqual(TEXT("Cars in a wall"), Walled, 0);
	TestEqual(TEXT("Cars in front of a door or a stop"), Blocking, 0);
	return true;
}

#endif
