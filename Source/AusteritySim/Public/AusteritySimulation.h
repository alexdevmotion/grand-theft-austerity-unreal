#pragma once

#include "CoreMinimal.h"
#include "austerity_sim.h"

/**
 * Value types over the gameplay rules in Sim/, which are written in Blood. They hold the plain structs of
 * austerity_sim.h, start them with the library's defaults, keep the fixed steps and report refused calls.
 * They know nothing about actors, may be copied to save or rewind, and work on any thread as long as one
 * object stays on one thread at a time. Calling the aus_* functions directly is just as good.
 */

AUSTERITYSIM_API DECLARE_LOG_CATEGORY_EXTERN(LogAusteritySim, Log, All);

namespace AusteritySim
{
	/** True if a call into the library worked. Otherwise logs why, a few times per call. */
	AUSTERITYSIM_API bool Check(int32 Result, const ANSICHAR* Call);
}
#define AUS_CHECKED(Call) AusteritySim::Check((Call), #Call)

/** An input or output struct that starts as the library wants it. */
template <typename Type, int32_t (*Init)(Type*)>
struct TAusteritySimValue : Type
{
	TAusteritySimValue() { Init(this); }
};
using FAusteritySimDriver = TAusteritySimValue<AusDriverInput, aus_driver_input_init>;
using FAusteritySimContact = TAusteritySimValue<AusVehicleContact, aus_vehicle_contact_init>;
using FAusteritySimStoryWorld = TAusteritySimValue<AusStoryWorld, aus_story_world_init>;
using FAusteritySimPursuitInput = TAusteritySimValue<AusPursuitInput, aus_pursuit_input_init>;
using FAusteritySimPistolInput = TAusteritySimValue<AusFireInput, aus_fire_input_init>;
using FAusteritySimFightInput = TAusteritySimValue<AusFightInput, aus_fight_input_init>;
using FAusteritySimFoeInput = TAusteritySimValue<AusFoeInput, aus_foe_input_init>;
using FAusteritySimBoutInput = TAusteritySimValue<AusBoutInput, aus_bout_input_init>;
using FAusteritySimRunInput = TAusteritySimValue<AusRunInput, aus_run_input_init>;
using FAusteritySimSundayInput = TAusteritySimValue<AusSundayInput, aus_sunday_input_init>;
using FAusteritySimNightInput = TAusteritySimValue<AusNightInput, aus_night_input_init>;
using FAusteritySimSwimInput = TAusteritySimValue<AusSwimInput, aus_swim_input_init>;
using FAusteritySimPackInput = TAusteritySimValue<AusPackInput, aus_pack_input_init>;
using FAusteritySimKnockInput = TAusteritySimValue<AusKnockInput, aus_knock_input_init>;
using FAusteritySimCityInput = TAusteritySimValue<AusCityInput, aus_city_input_init>;
using FAusteritySimMeritInput = TAusteritySimValue<AusMeritInput, aus_merit_input_init>;

/** What the rules answered. Loop over it, or look for one kind. */
struct FAusteritySimEvents : AusEvents
{
	FAusteritySimEvents() { aus_events_init(this); }
	const AusEvent* begin() const { return items; }
	const AusEvent* end() const { return items + count; }
	const AusEvent* Find(uint32 Kind) const
	{
		for (const AusEvent& Event : *this)
		{
			if (Event.kind == Kind) return &Event;
		}
		return nullptr;
	}
};

/** Turns frames of any length into fixed steps. The remainder waits for the next frame. */
struct FAusteritySimClock
{
	explicit FAusteritySimClock(int32 InHz = AUS_RULES_HZ) : Hz(InHz) {}

	/** Steps due now. After a hitch the steps over `Most` are dropped, so the game slows instead of stalling. */
	int32 Advance(double Seconds, int32 Most = 8)
	{
		Owed += FMath::Max(0.0, Seconds) * Hz;
		const int32 Due = FMath::FloorToInt32(Owed + 1e-6);
		Owed = Due > Most ? 0 : FMath::Max(0.0, Owed - Due);
		return FMath::Min(Due, Most);
	}
	double Step() const { return 1.0 / Hz; }
	/** How far the present is past the last step, 0 to 1, for smoothing what is drawn. */
	double Alpha() const { return FMath::Min(1.0, Owed); }

private:
	int32 Hz;
	double Owed = 0;
};

/** One car: its numbers, its drivetrain and the forces of the last step. */
struct FAusteritySimCar
{
	AusVehicleParams Params;
	AusVehicleDerived Derived = {};
	AusVehicleState State = {};
	AusVehicleOutput Output = {};

	/** Empty until Load. */
	FAusteritySimCar() { aus_vehicle_params_init(&Params); }
	/** Reads one car from the bytes of Data/vehicles/fleet.json. */
	bool Load(TConstArrayView<uint8> Json, int32 Style)
	{
		return AUS_CHECKED(aus_fleet_load(Json.GetData(), Json.Num(), Style, &Params)) && Park();
	}
	/** Engine off, no damage, a full tank. */
	bool Park()
	{
		aus_vehicle_output_init(&Output);
		return AUS_CHECKED(aus_vehicle_derive(&Params, &Derived)) && AUS_CHECKED(aus_vehicle_state_init(&Params, &State));
	}
	bool Step(const AusDriverInput& Input, const AusVehicleContact& Contact, double Dt = 1.0 / AUS_VEHICLE_HZ)
	{
		return AUS_CHECKED(aus_vehicle_step(&Params, &Input, &Contact, &State, &Output, Dt));
	}
};

struct FAusteritySimStory
{
	AusStoryState State;

	FAusteritySimStory() { aus_story_init(&State); }
	FAusteritySimEvents Act(const AusStoryWorld& World, uint32 Action, int32 Arg = 0, double Value = 0)
	{
		FAusteritySimEvents Out;
		AUS_CHECKED(aus_story_act(&State, &World, Action, Arg, Value, &Out));
		return Out;
	}
	FAusteritySimEvents Step(const AusStoryWorld& World, double Dt = 1.0 / AUS_RULES_HZ)
	{
		FAusteritySimEvents Out;
		AUS_CHECKED(aus_story_step(&State, &World, &Out, Dt));
		return Out;
	}
	AusStoryView View(const AusStoryWorld& World) const
	{
		AusStoryView Out = {};
		AUS_CHECKED(aus_story_view(&State, &World, &Out));
		return Out;
	}
	/** After loading a checkpoint. */
	bool Restore() { return AUS_CHECKED(aus_story_restore(&State)); }
};

struct FAusteritySimPursuit
{
	AusPursuitState State;

	FAusteritySimPursuit() { aus_pursuit_init(&State); }
	FAusteritySimEvents SetStars(int32 Stars)
	{
		FAusteritySimEvents Out;
		AUS_CHECKED(aus_pursuit_set_stars(&State, Stars, &Out));
		return Out;
	}
	/** Report an AUS_CRIME_*. */
	FAusteritySimEvents Offence(uint32 Crime, uint32 Stage)
	{
		FAusteritySimEvents Out;
		AUS_CHECKED(aus_pursuit_offence(&State, Crime, Stage, &Out));
		return Out;
	}
	FAusteritySimEvents Step(const AusPursuitInput& Input, double Dt = 1.0 / AUS_RULES_HZ)
	{
		FAusteritySimEvents Out;
		AUS_CHECKED(aus_pursuit_step(&State, &Input, &Out, Dt));
		return Out;
	}
	/** Finishes an arrest, after the story heard AUS_ACT_DETAINED. */
	FAusteritySimEvents Detained(uint32 Stage)
	{
		FAusteritySimEvents Out;
		AUS_CHECKED(aus_pursuit_detained(&State, Stage, &Out));
		return Out;
	}
	void Calm(double Seconds) { AUS_CHECKED(aus_pursuit_calm(&State, Seconds)); }
	void Ease(double Amount) { AUS_CHECKED(aus_pursuit_ease(&State, Amount)); }
	AusPatrolPlan Plan(bool bDriving) const
	{
		AusPatrolPlan Out = {};
		AUS_CHECKED(aus_pursuit_plan(State.stars, bDriving, &Out));
		return Out;
	}
};

/** The officers' pistols. */
struct FAusteritySimPistols
{
	AusFireState State;

	FAusteritySimPistols() { aus_fire_init(&State); }
	FAusteritySimEvents Step(const AusFireInput& Input, double Dt = 1.0 / AUS_RULES_HZ)
	{
		FAusteritySimEvents Out;
		AUS_CHECKED(aus_fire_step(&State, &Input, &Out, Dt));
		return Out;
	}
};

/** Ilie on foot: fists, guard, dodge, belt and health. */
struct FAusteritySimFight
{
	AusFightState State;

	FAusteritySimFight() { aus_fight_init(&State); }
	FAusteritySimEvents Step(const AusFightInput& Input, double Dt = 1.0 / AUS_RULES_HZ)
	{
		FAusteritySimEvents Out;
		AUS_CHECKED(aus_fight_step(&State, &Input, &Out, Dt));
		return Out;
	}
	AusFightView View(const AusFightInput& Input) const
	{
		AusFightView Out = {};
		AUS_CHECKED(aus_fight_view(&State, &Input, &Out));
		return Out;
	}
	/** A blow reaches an AUS_TARGET_*. */
	AusBlow Land(uint32 Target)
	{
		AusBlow Out = {};
		AUS_CHECKED(aus_fight_land(&State, Target, &Out));
		return Out;
	}
	static AusBlow Shot(uint32 Slot, uint32 Part, uint32 Target, double Gap = 0)
	{
		AusBlow Out = {};
		AUS_CHECKED(aus_fight_shot(Slot, Part, Target, Gap, &Out));
		return Out;
	}
	/** Someone's blow, `Angle` radians off his facing. */
	FAusteritySimEvents Defend(double Loss, double Angle)
	{
		FAusteritySimEvents Out;
		AUS_CHECKED(aus_fight_defend(&State, Loss, Angle, &Out));
		return Out;
	}
	FAusteritySimEvents Hurt(double Loss, bool bCanDodge)
	{
		FAusteritySimEvents Out;
		AUS_CHECKED(aus_fight_hurt(&State, Loss, bCanDodge, &Out));
		return Out;
	}
	void Heal(double Amount) { AUS_CHECKED(aus_fight_heal(&State, Amount)); }
};

/** Turns shared by everyone who fights Ilie at once. */
struct FAusteritySimBrawl
{
	AusBrawlState State;

	explicit FAusteritySimBrawl(uint32 Seed = 1989) { aus_brawl_init(Seed, &State); }
	void Step(double Dt = 1.0 / AUS_RULES_HZ) { AUS_CHECKED(aus_brawl_step(&State, Dt)); }
};

struct FAusteritySimFoe
{
	AusFoeState State;

	explicit FAusteritySimFoe(uint32 Target = AUS_TARGET_OFFICER) { AUS_CHECKED(aus_foe_init(Target, &State)); }
	FAusteritySimEvents Step(const AusFoeInput& Input, FAusteritySimBrawl& Brawl, double Dt = 1.0 / AUS_RULES_HZ)
	{
		FAusteritySimEvents Out;
		AUS_CHECKED(aus_foe_step(&State, &Input, &Brawl.State, &Out, Dt));
		return Out;
	}
	FAusteritySimEvents Hit(const AusBlow& Blow, bool bSecondary = false)
	{
		FAusteritySimEvents Out;
		AUS_CHECKED(aus_foe_hit(&State, &Blow, bSecondary, &Out));
		return Out;
	}
	void Parried() { AUS_CHECKED(aus_foe_parried(&State)); }
};

/** The night shift ring. */
struct FAusteritySimBout
{
	AusBoutState State;

	explicit FAusteritySimBout(FAusteritySimFight& Fight, FAusteritySimEvents& Out)
	{
		AUS_CHECKED(aus_bout_begin(&State, &Fight.State, &Out));
	}
	AusBlow Land(FAusteritySimFight& Fight, FAusteritySimEvents& Out)
	{
		AusBlow Blow = {};
		AUS_CHECKED(aus_bout_land(&State, &Fight.State, &Blow, &Out));
		return Blow;
	}
	FAusteritySimEvents Step(FAusteritySimFight& Fight, const AusBoutInput& Input, double Dt = 1.0 / AUS_RULES_HZ)
	{
		FAusteritySimEvents Out;
		AUS_CHECKED(aus_bout_step(&State, &Fight.State, &Input, &Out, Dt));
		return Out;
	}
};

/** Money, the bag and what is kept at home. */
struct FAusteritySimPocket
{
	AusPocketState State;

	FAusteritySimPocket() { aus_pocket_init(&State); }
	FAusteritySimEvents Act(uint32 Action, int32 Arg = 0, double Value = 0)
	{
		FAusteritySimEvents Out;
		AUS_CHECKED(aus_pocket_act(&State, Action, Arg, Value, &Out));
		return Out;
	}
	int32 Price(uint32 Action, int32 Arg = 0) const { return aus_pocket_price(&State, Action, Arg); }
	bool Restore() { return AUS_CHECKED(aus_pocket_restore(&State)); }
};

struct FAusteritySimQueue
{
	AusQueueState State;

	explicit FAusteritySimQueue(uint32 Line = 0) { AUS_CHECKED(aus_queue_init(Line, &State)); }
	FAusteritySimEvents Act(uint32 Action, bool bStamped)
	{
		FAusteritySimEvents Out;
		AUS_CHECKED(aus_queue_act(&State, Action, bStamped, &Out));
		return Out;
	}
	FAusteritySimEvents Step(bool bStamped, bool bAway, double Dt = 1.0 / AUS_RULES_HZ)
	{
		FAusteritySimEvents Out;
		AUS_CHECKED(aus_queue_step(&State, bStamped, bAway, &Out, Dt));
		return Out;
	}
};

/** Eight parts at Uzina 23 August. */
struct FAusteritySimShift
{
	AusShiftState State;

	FAusteritySimShift(uint32 Work, uint32 Sequence) { AUS_CHECKED(aus_shift_begin(Work, Sequence, &State)); }
	FAusteritySimEvents Decide(uint32 Verdict)
	{
		FAusteritySimEvents Out;
		AUS_CHECKED(aus_shift_decide(&State, Verdict, &Out));
		return Out;
	}
	FAusteritySimEvents Step(double Dt = 1.0 / AUS_RULES_HZ)
	{
		FAusteritySimEvents Out;
		AUS_CHECKED(aus_shift_step(&State, &Out, Dt));
		return Out;
	}
	AusShiftView View() const
	{
		AusShiftView Out = {};
		AUS_CHECKED(aus_shift_view(&State, &Out));
		return Out;
	}
};

/** The typewriter at Casa Scinteii: three censored words. */
struct FAusteritySimPress
{
	AusPressState State;

	FAusteritySimPress() { aus_press_init(&State); }
	FAusteritySimEvents Type(TCHAR Letter)
	{
		FAusteritySimEvents Out;
		AUS_CHECKED(aus_press_type(&State, FChar::ToUpper(Letter), &Out));
		return Out;
	}
	FAusteritySimEvents Step(double Dt = 1.0 / AUS_RULES_HZ)
	{
		FAusteritySimEvents Out;
		AUS_CHECKED(aus_press_step(&State, &Out, Dt));
		return Out;
	}
};

/** The switchboard on the stairs: twelve tiles, three sockets. */
struct FAusteritySimBoard
{
	AusBoardState State;

	explicit FAusteritySimBoard(bool bReplay = false) { AUS_CHECKED(aus_board_init(bReplay, &State)); }
	/** Turns a tile, or the selected one. */
	FAusteritySimEvents Turn(int32 Tile = -1)
	{
		FAusteritySimEvents Out;
		AUS_CHECKED(aus_board_turn(&State, Tile, &Out));
		return Out;
	}
	void Move(int32 Columns, int32 Rows) { AUS_CHECKED(aus_board_move(&State, Columns, Rows)); }
};

/** The video, taxi or rally job. */
struct FAusteritySimRun
{
	AusRunState State;

	explicit FAusteritySimRun(uint32 Job = AUS_JOB_TAXI) { AUS_CHECKED(aus_run_begin(Job, &State)); }
	FAusteritySimEvents Step(const AusRunInput& Input, double Dt = 1.0 / AUS_RULES_HZ)
	{
		FAusteritySimEvents Out;
		AUS_CHECKED(aus_run_step(&State, &Input, &Out, Dt));
		return Out;
	}
	void Damage(double Loss) { AUS_CHECKED(aus_run_damage(&State, Loss)); }
	/** The state's car, in centimetres, for the ghost of the rally. */
	static FTransform Pace(double Seconds)
	{
		AusPace Out = {};
		AUS_CHECKED(aus_job_pace(Seconds, &Out));
		return FTransform(FRotator(0, FMath::RadiansToDegrees(Out.yaw), 0), FVector(Out.x, Out.y, 0) * 100);
	}
};

/** The plan's file: jobs done, best results, tapes and secrets. */
struct FAusteritySimJobs
{
	AusJobsState State;

	FAusteritySimJobs() { aus_jobs_init(&State); }
	/** Answer to AUS_EV_JOB. */
	FAusteritySimEvents File(uint32 Job, double Score)
	{
		FAusteritySimEvents Out;
		AUS_CHECKED(aus_jobs_file(&State, Job, Score, &Out));
		return Out;
	}
	FAusteritySimEvents Find(uint32 What)
	{
		FAusteritySimEvents Out;
		AUS_CHECKED(aus_jobs_find(&State, What, &Out));
		return Out;
	}
	bool Restore() { return AUS_CHECKED(aus_jobs_restore(&State)); }
};

/** The petrol queue and the Sunday delivery. Idle until Begin. */
struct FAusteritySimSunday
{
	AusSundayState State = {};

	FAusteritySimEvents Begin(uint32 Route, bool bOddPlate, double CarHealth)
	{
		FAusteritySimEvents Out;
		AUS_CHECKED(aus_sunday_begin(Route, bOddPlate, CarHealth, &State, &Out));
		return Out;
	}
	FAusteritySimEvents Act(const AusSundayInput& Input)
	{
		FAusteritySimEvents Out;
		AUS_CHECKED(aus_sunday_act(&State, &Input, &Out));
		return Out;
	}
	FAusteritySimEvents Step(const AusSundayInput& Input, double Dt = 1.0 / AUS_RULES_HZ)
	{
		FAusteritySimEvents Out;
		AUS_CHECKED(aus_sunday_step(&State, &Input, &Out, Dt));
		return Out;
	}
	AusSundayBill Bill(bool bFamilyCar) const
	{
		AusSundayBill Out = {};
		AUS_CHECKED(aus_sunday_bill(&State, bFamilyCar, &Out));
		return Out;
	}
	bool Restore() { return AUS_CHECKED(aus_sunday_restore(&State)); }
};

/** The motorcade, the sound check or the outer circuit. */
struct FAusteritySimNight
{
	AusNightState State;

	explicit FAusteritySimNight(uint32 Event = AUS_EVENT_MOTORCADE) { AUS_CHECKED(aus_night_begin(Event, &State)); }
	FAusteritySimEvents Step(const AusNightInput& Input, double Dt = 1.0 / AUS_RULES_HZ)
	{
		FAusteritySimEvents Out;
		AUS_CHECKED(aus_night_step(&State, &Input, &Out, Dt));
		return Out;
	}
	/** Speaker of the bank on show, in centimetres ahead, right and up of the stand. */
	FVector Lamp(uint32 Index) const
	{
		AusLamp Out = {};
		AUS_CHECKED(aus_night_lamp(State.stage, Index, State.time, &Out));
		return FVector(Out.ahead, Out.right, Out.up) * 100;
	}
};

/** One course of the mountain rally. */
struct FAusteritySimPass
{
	AusPassState State;

	explicit FAusteritySimPass(uint32 Course = AUS_COURSE_DAM) { AUS_CHECKED(aus_pass_begin(Course, &State)); }
	/** `Along` and `Off` the road's centreline, m. */
	FAusteritySimEvents Step(double Along, double Off, double Dt = 1.0 / AUS_RULES_HZ)
	{
		FAusteritySimEvents Out;
		AUS_CHECKED(aus_pass_step(&State, Along, Off, &Out, Dt));
		return Out;
	}
	void BackToRoad() { AUS_CHECKED(aus_pass_reset(&State)); }
	bool IsBetter() const { return aus_pass_better(&State) == 1; }
	AusPaceNote Note(double Speed) const
	{
		AusPaceNote Out = {};
		AUS_CHECKED(aus_pass_note(&State, Speed, &Out));
		return Out;
	}
};

/** The tune on the tambal. `Time` is the position in the music. */
struct FAusteritySimConcert
{
	AusConcertState State;

	FAusteritySimConcert() { aus_concert_init(&State); }
	FAusteritySimEvents Tap(uint32 Lane, double Time)
	{
		FAusteritySimEvents Out;
		AUS_CHECKED(aus_concert_tap(&State, Lane, Time, &Out));
		return Out;
	}
	FAusteritySimEvents Step(double Time)
	{
		FAusteritySimEvents Out;
		AUS_CHECKED(aus_concert_step(&State, Time, &Out));
		return Out;
	}
};

/** Beach volleyball, in metres from the middle of the net. */
struct FAusteritySimVolley
{
	AusVolleyState State;

	FAusteritySimVolley() { aus_volley_init(&State); }
	FAusteritySimEvents Tap(bool bSpike = false)
	{
		FAusteritySimEvents Out;
		AUS_CHECKED(aus_volley_tap(&State, bSpike, &Out));
		return Out;
	}
	FAusteritySimEvents Step(double Across, double Forward, double Dt = 1.0 / AUS_RULES_HZ)
	{
		FAusteritySimEvents Out;
		AUS_CHECKED(aus_volley_step(&State, Across, Forward, &Out, Dt));
		return Out;
	}
};

/** The dance at Disco Ring. `Time` is the position in the music. */
struct FAusteritySimDance
{
	AusDanceState State;

	FAusteritySimDance() { aus_dance_init(&State); }
	FAusteritySimEvents Tap(uint32 Lane)
	{
		FAusteritySimEvents Out;
		AUS_CHECKED(aus_dance_tap(&State, Lane, &Out));
		return Out;
	}
	FAusteritySimEvents Step(double Time)
	{
		FAusteritySimEvents Out;
		AUS_CHECKED(aus_dance_step(&State, Time, &Out));
		return Out;
	}
};

/** Swimming, rowing and the three trials. */
struct FAusteritySimSwim
{
	AusSwimState State;

	explicit FAusteritySimSwim(uint32 Trial = AUS_SWIM_FREE, bool bBoat = false, double Speed = 0)
	{
		AUS_CHECKED(aus_swim_begin(Trial, bBoat, Speed, &State));
	}
	FAusteritySimEvents Step(const AusSwimInput& Input, double Dt = 1.0 / AUS_RULES_HZ)
	{
		FAusteritySimEvents Out;
		AUS_CHECKED(aus_swim_step(&State, &Input, &Out, Dt));
		return Out;
	}
	FAusteritySimEvents Stroke()
	{
		FAusteritySimEvents Out;
		AUS_CHECKED(aus_swim_stroke(&State, &Out));
		return Out;
	}
	/** In centimetres. The index after the last buoy is the start. */
	static FTransform Buoy(uint32 Trial, uint32 Index)
	{
		AusPace Out = {};
		AUS_CHECKED(aus_swim_buoy(Trial, Index, &Out));
		return FTransform(FRotator(0, FMath::RadiansToDegrees(Out.yaw), 0), FVector(Out.x, Out.y, 0) * 100);
	}
};

/** One of the three studies on the giant board. */
struct FAusteritySimChess
{
	AusChessState State;

	explicit FAusteritySimChess(uint32 Study = 0) { AUS_CHECKED(aus_chess_begin(Study, &State)); }
	void Walk(int32 Files, int32 Ranks) { AUS_CHECKED(aus_chess_walk(&State, Files, Ranks)); }
	/** The square under the cursor when `Square` is -1. */
	FAusteritySimEvents Select(int32 Square = -1)
	{
		FAusteritySimEvents Out;
		AUS_CHECKED(aus_chess_select(&State, Square, &Out));
		return Out;
	}
	void Assist() { AUS_CHECKED(aus_chess_assist(&State)); }
	FAusteritySimEvents Step(double Dt = 1.0 / AUS_RULES_HZ)
	{
		FAusteritySimEvents Out;
		AUS_CHECKED(aus_chess_step(&State, &Out, Dt));
		return Out;
	}
	uint64 Moves() const { return aus_chess_moves(&State); }
};

/** The relay desk at Vidraru: repeat the lamps. */
struct FAusteritySimDesk
{
	AusDeskState State;

	explicit FAusteritySimDesk(uint32 Series = 0) { AUS_CHECKED(aus_desk_begin(Series, &State)); }
	FAusteritySimEvents Press(uint32 Lamp)
	{
		FAusteritySimEvents Out;
		AUS_CHECKED(aus_desk_press(&State, Lamp, &Out));
		return Out;
	}
	void Replay() { AUS_CHECKED(aus_desk_replay(&State)); }
	void Step(double Dt = 1.0 / AUS_RULES_HZ) { AUS_CHECKED(aus_desk_step(&State, Dt)); }
};

/** All awake bears. Fill `Senses` of those that are awake before each step. */
struct FAusteritySimBears
{
	AusPackState State;
	AusBearInput Senses[AUS_BEAR_PACK];
	AusBearState Bears[AUS_BEAR_PACK] = {};

	FAusteritySimBears()
	{
		aus_pack_init(&State);
		for (AusBearInput& Sense : Senses) aus_bear_input_init(&Sense);
	}
	/** `X` and `Y` of the den, m. */
	bool Wake(uint32 Slot, uint32 Den, double X, double Y)
	{
		return Slot < AUS_BEAR_PACK && AUS_CHECKED(aus_bear_wake(&State, Slot, Den, X, Y, &Bears[Slot]));
	}
	void Step(const AusPackInput& Input, double Dt = 1.0 / AUS_RULES_HZ)
	{
		AUS_CHECKED(aus_pack_step(&State, &Input, Senses, AUS_BEAR_PACK, Bears, AUS_BEAR_PACK, Dt));
	}
	void Scare(uint32 Slot, double Seconds = 11) { AUS_CHECKED(aus_bear_scare(&State, &Bears[Slot], Seconds)); }
	void Provoke(uint32 Slot) { AUS_CHECKED(aus_bear_provoke(&State, &Bears[Slot])); }
	void Rescue() { AUS_CHECKED(aus_pack_rescue(&State, Bears, AUS_BEAR_PACK)); }
};

/** The summer and mountain book. Its money and goods are in the pocket. */
struct FAusteritySimTrip
{
	AusTripState State;

	FAusteritySimTrip() { aus_trip_init(&State); }
	FAusteritySimEvents Act(FAusteritySimPocket& Pocket, uint32 Action, int32 Arg = 0, double Value = 0)
	{
		FAusteritySimEvents Out;
		AUS_CHECKED(aus_trip_act(&State, &Pocket.State, Action, Arg, Value, &Out));
		return Out;
	}
	bool Restore() { return AUS_CHECKED(aus_trip_restore(&State)); }
};

/** The city's own book: papers at the windows, the midnight circuit and repairs. */
struct FAusteritySimCity
{
	AusCityState State;

	FAusteritySimCity() { aus_city_init(&State); }
	/** Hand the file in at window 0 to 2. */
	FAusteritySimEvents Window(uint32 Index)
	{
		FAusteritySimEvents Out;
		AUS_CHECKED(aus_city_window(&State, Index, &Out));
		return Out;
	}
	/** The interaction at the first gate of the midnight circuit. */
	FAusteritySimEvents Race(const AusCityInput& Input)
	{
		FAusteritySimEvents Out;
		AUS_CHECKED(aus_city_race(&State, &Input, &Out));
		return Out;
	}
	FAusteritySimEvents Step(const AusCityInput& Input, double Dt = 1.0 / AUS_RULES_HZ)
	{
		FAusteritySimEvents Out;
		AUS_CHECKED(aus_city_step(&State, &Input, &Out, Dt));
		return Out;
	}
	/** Keeps a new best time on one of the four mountain courses. True when it is one. */
	bool Course(uint32 Index, double Seconds) { return aus_city_course(&State, Index, Seconds) == 1; }
	bool Restore() { return AUS_CHECKED(aus_city_restore(&State)); }
	/** Position of a gate in centimetres. */
	static FVector2D Gate(uint32 Index)
	{
		AusPace Place{};
		AUS_CHECKED(aus_midnight_gate(Index, &Place));
		return FVector2D(Place.x, Place.y) * 100.0;
	}
};

/** One metro train between the tunnel and the platform. */
struct FAusteritySimTrain
{
	AusTrainState State;

	explicit FAusteritySimTrain(int32 Direction = 1, bool bFirst = false) { AUS_CHECKED(aus_train_init(Direction, bFirst, &State)); }
	/** True in the step in which the train arrives. */
	bool Step(double Dt = 1.0 / AUS_RULES_HZ)
	{
		FAusteritySimEvents Out;
		AUS_CHECKED(aus_train_step(&State, &Out, Dt));
		return Out.Find(AUS_EV_TRAIN) != nullptr;
	}
};

/** The 48 achievements. Look at the books once a second or after a change, never in every frame. */
struct FAusteritySimMerits
{
	AusMeritState State;

	FAusteritySimMerits() { aus_merit_init(&State); }
	FAusteritySimEvents Feat(uint32 Kind)
	{
		FAusteritySimEvents Out;
		AUS_CHECKED(aus_merit_feat(&State, Kind, &Out));
		return Out;
	}
	FAusteritySimEvents Observe(const AusStoryState& Story, const AusPocketState& Pocket, const AusJobsState& Jobs, const AusTripState& Trip,
		const AusCityState& City, const AusMeritInput& Input)
	{
		FAusteritySimEvents Out;
		AUS_CHECKED(aus_merit_observe(&State, &Story, &Pocket, &Jobs, &Trip, &City, &Input, &Out));
		return Out;
	}
	uint32 Progress(uint32 Merit) const { return aus_merit_progress(&State, Merit); }
	static uint32 Target(uint32 Merit) { return aus_merit_target(Merit); }
	bool Has(uint32 Merit) const { return Target(Merit) > 0 && Progress(Merit) >= Target(Merit); }
	bool Restore() { return AUS_CHECKED(aus_merit_restore(&State)); }
};
