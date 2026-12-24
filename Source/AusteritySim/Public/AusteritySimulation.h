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
