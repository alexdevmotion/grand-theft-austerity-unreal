#include "Async/ParallelFor.h"
#include "AusteritySimulation.h"
#include "HAL/PlatformTime.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter;

	template <typename Type>
	bool Same(const Type& A, const Type& B) { return FMemory::Memcmp(&A, &B, sizeof(Type)) == 0; }

	TArray<uint8> Fleet()
	{
		TArray<uint8> Json;
		FFileHelper::LoadFileToArray(Json, *(FPaths::ProjectDir() / TEXT("Data/vehicles/fleet.json")));
		return Json;
	}

	/** Full throttle, a corner and a stop on the library's own chassis. */
	struct FDrive
	{
		FAusteritySimCar Car;
		AusRig Rig;
		bool bFine = true;

		FDrive(const TArray<uint8>& Json, int32 Style)
		{
			bFine = Car.Load(Json, Style) && aus_rig_init(&Car.Params, &Rig) == AUS_OK;
		}
		void Run(double Seconds)
		{
			FAusteritySimDriver Input;
			Input.flags = AUS_IN_IGNITION;
			for (int32 Step = 0; Step < Seconds * AUS_VEHICLE_HZ && bFine; ++Step)
			{
				const double T = Step / double(AUS_VEHICLE_HZ);
				Input.throttle = T > 1 && T < 9 ? 1 : 0;
				Input.brake = T > 10 ? 1 : 0;
				Input.steer = T > 6 && T < 8 ? 0.4 : 0;
				bFine = aus_rig_step(&Car.Params, &Input, &Car.State, &Rig, &Car.Output, 1.0 / AUS_VEHICLE_HZ) == AUS_OK;
			}
		}
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAusteritySimLibraryTest, "Austerity.Sim.Library", Flags)
bool FAusteritySimLibraryTest::RunTest(const FString&)
{
	TestEqual(TEXT("ABI"), aus_abi_version(), AUS_ABI_VERSION);
	// A caller's mistake comes back as a result. It must not take the game down or spoil the next call.
	std::atomic<int32> Wrong = 0;
	ParallelFor(64, [&Wrong](int32)
	{
		FAusteritySimFight Fight;
		if (aus_fight_step(&Fight.State, nullptr, nullptr, 0.01) != AUS_TRAPPED || aus_rt_last_trap_code() == 0) ++Wrong;
		FAusteritySimFightInput Input;
		Input.enabled = 1;
		Input.pressed = Input.held = AUS_FIGHT_ATTACK;
		if (!Fight.Step(Input).Find(AUS_EV_SWING)) ++Wrong;
		if (aus_fight_step(&Fight.State, &Input, &static_cast<AusEvents&>(*MakeUnique<FAusteritySimEvents>()), 1) != AUS_ERR_ARGUMENT) ++Wrong;
	});
	TestEqual(TEXT("Threads that saw a wrong answer"), Wrong.load(), 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAusteritySimClockTest, "Austerity.Sim.FrameRate", Flags)
bool FAusteritySimClockTest::RunTest(const FString&)
{
	const auto Chase = [](TFunctionRef<double(int32)> Frame)
	{
		FAusteritySimPursuit Pursuit;
		Pursuit.SetStars(3);
		FAusteritySimPursuitInput Input;
		Input.pursuers = 2;
		FAusteritySimClock Clock;
		int32 Steps = 0;
		for (int32 I = 0; Steps < 600; ++I)
		{
			for (int32 Due = Clock.Advance(Frame(I)); Due > 0 && Steps < 600; --Due, ++Steps)
			{
				Input.seen = Steps < 120;
				Input.pressure = Steps < 90 ? 0.8 : 0;
				Pursuit.Step(Input, Clock.Step());
			}
		}
		return Pursuit.State;
	};
	const AusPursuitState At60 = Chase([](int32) { return 1.0 / 60; });
	TestTrue(TEXT("The chase moved on"), At60.stars < 3 && At60.time > 9.9);
	for (const double Hz : {24.0, 30.0, 120.0, 144.0, 1000.0})
	{
		TestTrue(FString::Printf(TEXT("%.0f fps gives the same chase"), Hz), Same(At60, Chase([Hz](int32) { return 1 / Hz; })));
	}
	TestTrue(TEXT("Uneven frames give the same chase"), Same(At60, Chase([](int32 I) { return 0.004 + 0.003 * (I * 7 % 11); })));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAusteritySimCarTest, "Austerity.Sim.Car", Flags)
bool FAusteritySimCarTest::RunTest(const FString&)
{
	const TArray<uint8> Json = Fleet();
	if (!TestTrue(TEXT("The fleet is readable"), Json.Num() > 0)) return false;
	FDrive Alone(Json, 0);
	Alone.Run(5);
	TestTrue(TEXT("Scara B gets going"), Alone.bFine && Alone.Rig.velocity_x > 8);
	Alone = FDrive(Json, 0);
	const double Start = FPlatformTime::Seconds();
	Alone.Run(20);
	const double Micros = (FPlatformTime::Seconds() - Start) * 1e6 / (20 * AUS_VEHICLE_HZ);
	TestTrue(TEXT("And stops"), Alone.bFine && FMath::Abs(Alone.Rig.velocity_x) < 0.1);
	AddInfo(FString::Printf(TEXT("%.2f microseconds per car and step"), Micros));
	TestTrue(TEXT("A step stays under 20 microseconds"), Micros < 20);

	// Physics steps cars on worker threads. The same drive must come out of each of them.
	TArray<FDrive> Many;
	for (int32 I = 0; I < 64; ++I) Many.Emplace(Json, 0);
	ParallelFor(Many.Num(), [&Many](int32 I) { Many[I].Run(20); });
	int32 Different = 0;
	for (const FDrive& One : Many) Different += !One.bFine || !Same(One.Rig, Alone.Rig) || !Same(One.Car.State, Alone.Car.State);
	TestEqual(TEXT("Cars that drove differently on another thread"), Different, 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAusteritySimRulesTest, "Austerity.Sim.Rules", Flags)
bool FAusteritySimRulesTest::RunTest(const FString&)
{
	// Three blows bring down an officer through the wrappers.
	FAusteritySimFight Fight;
	FAusteritySimFoe Officer;
	FAusteritySimFightInput Input;
	Input.enabled = 1;
	Input.pressed = Input.held = AUS_FIGHT_ATTACK;
	int32 Blows = 0;
	for (int32 Step = 0; Step < 180 && !Officer.State.out; ++Step)
	{
		if (Fight.Step(Input).Find(AUS_EV_CONTACT))
		{
			Officer.Hit(Fight.Land(AUS_TARGET_OFFICER));
			++Blows;
		}
		Input.pressed = 0;
	}
	TestEqual(TEXT("Blows"), Blows, 3);

	FAusteritySimEvents Bell;
	FAusteritySimBout Bout(Fight, Bell);
	TestTrue(TEXT("Round one"), Bell.Find(AUS_EV_ROUND) != nullptr && Fight.State.health == 100);

	FAusteritySimPocket Pocket;
	const int32 Before = Pocket.State.lei, Price = Pocket.Price(AUS_POCKET_BUY, 0);
	TestTrue(TEXT("Something bought"), Pocket.Act(AUS_POCKET_BUY, 0).Find(AUS_EV_RECEIPT) != nullptr && Price > 0);
	TestEqual(TEXT("Paid"), Pocket.State.lei, Before - Price);

	FAusteritySimStory Story;
	FAusteritySimStoryWorld World;
	World.at_marker = 1;
	Story.Act(World, AUS_ACT_USE);
	Story.Act(World, AUS_ACT_TAKE_BILL);
	TestEqual(TEXT("Stage"), Story.State.stage, AUS_STAGE_METER);
	TestTrue(TEXT("Restores"), Story.Restore());

	FAusteritySimPress Press;
	bool bPrinted = false;
	for (const TCHAR Letter : FString(TEXT("painecurentlibertate"))) bPrinted = Press.Type(Letter).Find(AUS_EV_JOB) != nullptr;
	TestTrue(TEXT("The front page is ready"), bPrinted);
	FAusteritySimJobs Jobs;
	TestEqual(TEXT("Paid for the front page"), Jobs.File(AUS_JOB_PRESS, FMath::Max(1.0, Press.State.elapsed)).Find(AUS_EV_JOB_FILED)->a, 55);

	FAusteritySimSunday Sunday;
	FAusteritySimSundayInput Road;
	Road.driving = 1;
	Road.car_health = 100;
	Road.goal = 1000;
	Sunday.Begin(AUS_ROUTE_VILLAGE, false, 100);
	for (int32 Step = 0; Step < 16 * AUS_RULES_HZ; ++Step) Sunday.Step(Road);
	TestEqual(TEXT("At the pump"), Sunday.State.phase, AUS_SUNDAY_PUMP);

	FAusteritySimPass Pass(AUS_COURSE_DAM);
	while (Pass.State.countdown > 0) Pass.Step(Pass.State.start, 0);
	TestTrue(TEXT("The co-driver speaks"), Pass.Note(30).present == 1);
	FAusteritySimConcert Concert;
	TestTrue(TEXT("A wrong key"), Concert.Tap(0, 0).Find(AUS_EV_NOTE) != nullptr);
	TestTrue(TEXT("A speaker ahead of the stand"), FAusteritySimNight(AUS_EVENT_SOUND_CHECK).Lamp(0).X > 1100);
	TestTrue(TEXT("The ghost moves"), !FAusteritySimRun::Pace(20).Equals(FAusteritySimRun::Pace(10)));
	TestTrue(TEXT("Current at the first tile"), FAusteritySimBoard().State.live != 0);

	FAusteritySimVolley Volley;
	Volley.Tap();
	bool bContact = false;
	for (int32 i = 0; i < 60; i++) bContact |= Volley.Step(0, 0).Find(AUS_EV_VOLLEY) != nullptr;
	TestTrue(TEXT("Ilie serves"), bContact && Volley.State.rallies == 1);
	FAusteritySimDance Dance;
	Dance.Step(3.75);
	TestEqual(TEXT("On the first beat"), Dance.Tap(0).Find(AUS_EV_NOTE)->a, int32(AUS_NOTE_PERFECT));
	FAusteritySimSwim Swim(AUS_SWIM_SCHOOL);
	FAusteritySimSwimInput Water;
	Water.forward = 1;
	for (int32 i = 0; i < 120; i++) Swim.Step(Water);
	TestTrue(TEXT("Swims ahead"), Swim.State.velocity_x > 1);
	TestTrue(TEXT("The first buoy is east of the start"), FAusteritySimSwim::Buoy(AUS_SWIM_SCHOOL, 0).GetLocation().Y > FAusteritySimSwim::Buoy(AUS_SWIM_SCHOOL, 6).GetLocation().Y);
	FAusteritySimChess Chess;
	Chess.Assist();
	const FAusteritySimEvents Mate = Chess.Select();
	TestTrue(TEXT("Mate on the last rank"), Mate.Find(AUS_EV_CHESS) && Chess.State.won == 1);
	FAusteritySimDesk Desk;
	for (int32 i = 0; i < 180; i++) Desk.Step();
	TestEqual(TEXT("The right lamp"), Desk.Press(Desk.State.pattern[0]).Find(AUS_EV_RELAY_DESK)->a, int32(AUS_DESK_HIT));
	FAusteritySimBears Bears;
	Bears.Wake(4, 113, 0, 0);
	Bears.Senses[4].target_x = 20;
	FAusteritySimPackInput Quarry;
	Quarry.quarry = 1;
	Quarry.x = 20;
	Bears.Step(Quarry);
	TestTrue(TEXT("The bear comes"), Bears.State.hunters == 1 && Bears.Bears[4].mood == AUS_BEAR_CHARGE);
	FAusteritySimTrip Trip;
	FAusteritySimPocket Purse;
	TestEqual(TEXT("A postcard costs two lei"), Trip.Act(Purse, AUS_TRIP_POSTCARD).Find(AUS_EV_TRIP)->a, -2);

	FAusteritySimCity City;
	TestTrue(TEXT("The first window stamps the file"), City.Window(0).Find(AUS_EV_PAPER)->value != 0.0 && City.State.file == 1);
	FAusteritySimCityInput Racer;
	Racer.driving = 1;
	Racer.x = FAusteritySimCity::Gate(0).X / 100.0;
	Racer.y = FAusteritySimCity::Gate(0).Y / 100.0;
	TestNotNull(TEXT("The midnight circuit starts"), City.Race(Racer).Find(AUS_EV_MIDNIGHT));
	TestTrue(TEXT("Only a better time is kept"), City.Course(0, 143.0) && !City.Course(0, 144.0));
	FAusteritySimTrain Train;
	bool bArrived = false;
	for (int32 Tick = 0; Tick < 120 * 120 && !bArrived; ++Tick)
	{
		bArrived = Train.Step();
	}
	TestTrue(TEXT("The metro arrives"), bArrived);
	FAusteritySimKnockInput Hit;
	Hit.closing = 12;
	Hit.car_velocity_x = 12;
	AusKnock Knock;
	TestTrue(TEXT("A car at 43 km/h knocks a citizen down"), aus_knock_down(&Hit, &Knock) == AUS_OK && Knock.falls == 1 && Knock.push_x > 0);
	FAusteritySimMerits Merits;
	Merits.Observe(Story.State, Purse.State, Jobs.State, Trip.State, City.State, FAusteritySimMeritInput());
	TestTrue(TEXT("A driven course is an achievement"), Merits.State.count > 0 && !Merits.Has(AUS_MERIT_TAPES));
	return true;
}

#endif
