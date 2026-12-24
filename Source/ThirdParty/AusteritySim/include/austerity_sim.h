/* Gameplay rules of Grand Theft Austerity, written in Blood behind a C ABI.
 *
 * Generated from Sim/abi.blood and Sim/exports.blood by Tools/build-sim.sh. Do not edit.
 * v1 is frozen: existing structs, fields, constants and functions keep their meaning.
 * New ones are appended and raise AUS_ABI_MINOR.
 *
 * Contract
 * - The caller owns every struct. Nothing keeps a pointer after a call returns.
 * - There are no globals. The same state, input and dt always give the same result, so
 *   different cars can step on different threads. Never share one state between threads.
 * - Call aus_*_init on a struct before its first use. It fills in size and version.
 * - Step at the fixed rates below, whatever the frame rate. Keep an accumulator in the
 *   caller and run as many steps as fit. One step is 1.0 / AUS_VEHICLE_HZ or
 *   1.0 / AUS_RULES_HZ. Key edges go into the first of the steps only.
 * - Step functions do not allocate, lock, log or read a clock.
 * - Units are SI with radians, unless a comment says otherwise. Positions over the ground
 *   are metres in any consistent axes. Vehicle frames are x forward, y right, z up:
 *   Unreal's vehicle frame divided by 100. 1 N is 100 kg cm/s2.
 *
 * Results
 * - Functions that return int32_t give AUS_OK (1) or an error. Test for == AUS_OK, not for
 *   zero: 0 means the call trapped inside Blood (a bug, NULL, or overlapping pointers).
 *   Nothing was written. aus_rt_last_trap_code() and aus_rt_last_trap_msg() on the same
 *   thread say why, until the next call. The library stays usable.
 * - Functions that return double give 0 on a trap.
 *
 * Link with Source/ThirdParty/AusteritySim/lib/libausterity_sim.a. It needs macOS 15.
 */
#ifndef AUSTERITY_SIM_H
#define AUSTERITY_SIM_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#define AUS_CHECK(x, m) static_assert(x, m)
#else
#define AUS_CHECK(x, m) _Static_assert(x, m)
#endif

/* ---- Versions and results ---- */

/* Bumped only when an existing struct changes. Every struct's `version` must equal it. */
#define AUS_ABI_VERSION 1u
/* Bumped when functions, structs or constants are added. */
#define AUS_ABI_MINOR 0u
/* The call did its work. */
#define AUS_OK 1
/* Blood trapped (overflow, bounds, NULL or overlapping pointers). Nothing was written. */
#define AUS_TRAPPED 0
/* A struct's `size` or `version` is wrong. Call its aus_*_init first. */
#define AUS_ERR_VERSION (-1)
/* A number is not finite or out of range, such as dt outside 0 to 0.05 s. */
#define AUS_ERR_ARGUMENT (-2)
/* Nothing with that id. */
#define AUS_ERR_NOT_FOUND (-3)
/* Text that should be JSON, or a save, could not be read. */
#define AUS_ERR_PARSE (-4)
/* Declared, not implemented yet in this build. */
#define AUS_ERR_UNFINISHED (-5)
/* Fixed rate of aus_vehicle_step. The wheels run 4 substeps inside it. */
#define AUS_VEHICLE_HZ 120u
/* Fixed rate of the story, pursuit, gunfire and combat rules. */
#define AUS_RULES_HZ 60u

/* ---- Vehicles ---- */

#define AUS_MAX_WHEELS 6u
#define AUS_MAX_AXLES 3u
#define AUS_MAX_GEARS 6u
#define AUS_TORQUE_POINTS 10u
/* Registration number of the Ministry van. 0 to 30 are the fleet. */
#define AUS_STYLE_VAN 31
#define AUS_FLEET_COUNT 32u
/* AusVehicleParams.flags. Slow doors, wide turns, heavier hits. */
#define AUS_CAR_HEAVY 1u
/* Driven front axle and low range on loose ground. */
#define AUS_CAR_OFFROAD 2u
/* Anti-lock brakes from the factory. */
#define AUS_CAR_ABS 4u
/* Two-stroke with a freewheel: no engine braking above first gear. */
#define AUS_CAR_FREEWHEEL 8u
/* Engine behind the rear axle. */
#define AUS_CAR_REAR_ENGINE 16u
/* Surface under a wheel. Water depth is separate. */
#define AUS_SURFACE_ASPHALT 0u
#define AUS_SURFACE_COBBLE 1u
#define AUS_SURFACE_CONCRETE 2u
#define AUS_SURFACE_GRAVEL 3u
#define AUS_SURFACE_DIRT 4u
#define AUS_SURFACE_GRASS 5u
#define AUS_SURFACE_SAND 6u
#define AUS_SURFACE_MUD 7u
#define AUS_SURFACE_SNOW 8u
#define AUS_SURFACE_ICE 9u
/* Tram or train rail: little grip along it, less when wet. */
#define AUS_SURFACE_RAIL 10u
/* Broken edge or hole. The engine still sends the real compression. */
#define AUS_SURFACE_POTHOLE 11u
#define AUS_SURFACE_COUNT 12u
/* AusDriverInput.flags. Steering, throttle and brake come from keys: ramp them. */
#define AUS_IN_DIGITAL 1u
#define AUS_IN_HANDBRAKE 2u
/* The driver shifts. Without it the gearbox is automatic. */
#define AUS_IN_MANUAL 4u
/* With MANUAL: the driver also works the clutch pedal, and can stall. */
#define AUS_IN_CLUTCH 8u
/* Ignition. Clear it and the engine stops. Set it and a stopped engine cranks. */
#define AUS_IN_IGNITION 16u
/* Automatic only: holding the brake at a standstill selects reverse, as on the keyboard. */
#define AUS_IN_BRAKE_REVERSES 32u

/* One car as loaded from Data/vehicles/fleet.json. Arrays with three entries are per
 * axle, front to rear. SI units. Vehicle frame: x forward, y right, z up, origin on the
 * ground at the centre of the footprint, which is Unreal's frame in metres. */
typedef struct AusVehicleParams {
    /* Set by aus_vehicle_params_init. */
    uint32_t size;
    uint32_t version;
    /* Registration number, 0 to 31. */
    int32_t style;
    /* AUS_CAR_* bits. */
    uint32_t flags;
    /* 4, or 6 for the DAC. Order: front left, front right, then each rear axle left, right. */
    uint32_t wheel_count;
    /* Forward gears, 1 to 6. */
    uint32_t gear_count;
    /* Entries used in torque_rpm and torque_nm, 2 to 10. */
    uint32_t torque_points;
    uint32_t reserved_flags;
    /* Kerb mass plus driver and load, kg. */
    double mass;
    /* Centre of mass, metres. */
    double com_x;
    double com_y;
    double com_z;
    /* About the centre of mass, kg m2. */
    double inertia_roll;
    double inertia_pitch;
    double inertia_yaw;
    /* Load already counted in mass, and the height it sits at. It shifts late and settles late. */
    double cargo_mass;
    double cargo_z;
    /* Drag coefficient times frontal area, m2. */
    double drag_area;
    /* Rolling resistance coefficient on asphalt. */
    double rolling;
    /* Axle position forward of the origin, m. */
    double axle_x[3];
    double track[3];
    double wheel_radius[3];
    /* One side, including the second tyre of a dual wheel, kg m2. */
    double wheel_inertia[3];
    /* Wheel rate, N/m. */
    double spring[3];
    /* N s/m. */
    double damper_bump[3];
    double damper_rebound[3];
    /* Extra N per metre of left/right difference. */
    double antiroll[3];
    /* Full droop to bump stop, m. */
    double travel[3];
    /* Share of engine torque per axle. Sums to 1. */
    double drive_share[3];
    /* Share for loose ground with the front axle engaged. Same as drive_share if unused. */
    double drive_share_low[3];
    /* 0 open, 1 locked. */
    double diff_lock[3];
    /* Torque per wheel at full pedal, N m. */
    double brake_torque[3];
    double handbrake_torque[3];
    /* Average front road-wheel angle at full lock, radians. */
    double steer_lock;
    /* Steering wheel turns per road-wheel turn, for the cockpit. */
    double steer_ratio;
    /* 0 parallel, 1 full Ackermann. */
    double ackermann;
    /* How fast the rack follows an analogue stick, full locks per second. */
    double steer_speed;
    /* Keyboard: approach while held, return when released, countersteer. Full locks per second. */
    double key_rise;
    double key_release;
    double key_counter;
    double idle_rpm;
    double redline_rpm;
    double limiter_rpm;
    /* Crank and flywheel, kg m2. */
    double engine_inertia;
    /* Full-throttle torque curve. */
    double torque_rpm[10];
    double torque_nm[10];
    /* Drag with the throttle closed: at idle and at the redline, N m. */
    double engine_drag_idle;
    double engine_drag_redline;
    /* Turbo: share of torque that waits for boost, and seconds to build it. */
    double boost_share;
    double boost_time;
    double gear_ratio[6];
    double reverse_ratio;
    double final_drive;
    /* Multiplies final_drive when the low range is engaged. 1 without one. */
    double low_range;
    double driveline_efficiency;
    /* Largest torque the clutch passes, N m. */
    double clutch_torque;
    /* Clutch out to clutch in for one shift, s. */
    double shift_time;
    double auto_up_rpm;
    double auto_down_rpm;
    /* Peak friction on dry asphalt at grip_load, along and across. */
    double grip_long[3];
    double grip_side[3];
    /* Friction lost for each doubling of load. */
    double grip_load_loss;
    /* Slip ratio and slip angle (radians) at the peak. */
    double slip_peak[3];
    double angle_peak[3];
    /* Share of the peak left when the tyre slides completely. Higher is easier to catch. */
    double slide_grip[3];
    /* Metres of travel before a tyre answers a new slip angle. */
    double relaxation;
    /* Aquaplaning starts here at 5 mm of water, m/s. */
    double aquaplane_speed;
    /* Documented top speed, m/s, and 0 to 100 km/h, s. 0 if unknown. Never enforced. */
    double claimed_top_speed;
    double claimed_0_100;
    double reserved[12];
} AusVehicleParams;
AUS_CHECK(sizeof(AusVehicleParams) == 1104, "AusVehicleParams layout");

/* Numbers that follow from AusVehicleParams. Use them to place wheels and for cameras. */
typedef struct AusVehicleDerived {
    uint32_t size;
    uint32_t version;
    /* Load on one wheel at rest on level ground, N. */
    double static_load[3];
    /* Compression at rest on level ground, m. The mesh is modelled at this height. */
    double static_compression[3];
    /* Height of the wheel centre above the origin at full droop, in the vehicle frame, m. */
    double hub_droop_z[3];
    /* Share of the weight on the front axle. */
    double front_share;
    double wheelbase;
    double peak_power_w;
    double peak_power_rpm;
    double peak_torque_nm;
    double peak_torque_rpm;
    /* Road speed at the redline in each gear, m/s. */
    double gear_speed[6];
    /* Where drag meets power on the level, m/s. */
    double top_speed;
    double reserved[8];
} AusVehicleDerived;
AUS_CHECK(sizeof(AusVehicleDerived) == 248, "AusVehicleDerived layout");

/* What the driver asks for. The player, AI and replays use the same struct. */
typedef struct AusDriverInput {
    uint32_t size;
    uint32_t version;
    /* AUS_IN_* bits. */
    uint32_t flags;
    /* Manual only. -1 or +1 for one step only: it is an edge, not a held button. */
    int32_t shift;
    /* -1 left to +1 right. */
    double steer;
    /* 0 to 1. */
    double throttle;
    double brake;
    /* 1 is the pedal on the floor. */
    double clutch;
    /* Driving aids, 0 off to 1 full. Aids move the driver's own controls. They never push the car.
     * Reduces steering lock at speed and helps countersteer. */
    double aid_steer;
    /* Eases the throttle when the driven wheels spin. */
    double aid_traction;
    /* Eases the brake when a wheel locks. */
    double aid_brake;
    double reserved[5];
} AusDriverInput;
AUS_CHECK(sizeof(AusDriverInput) == 112, "AusDriverInput layout");

/* One wheel, measured by the engine before the step. */
typedef struct AusWheelContact {
    /* 1 when the tyre touches something. */
    uint32_t grounded;
    /* AUS_SURFACE_*. */
    uint32_t surface;
    /* Suspension compression from full droop, m, and its rate, m/s, positive in bump. */
    double compression;
    double compression_speed;
    /* Velocity of the body at this wheel over the ground, in the vehicle frame, m/s.
     * Do not rotate it by the steering angle. */
    double velocity_x;
    double velocity_y;
    /* Standing water, m. */
    double water;
    /* 0 firm to 1 loose top layer: a shoulder, the edge of a gravel strip. */
    double loose;
    /* Normal load from the engine, N. Used instead of the suspension model when above 0. */
    double load_override;
} AusWheelContact;
AUS_CHECK(sizeof(AusWheelContact) == 64, "AusWheelContact layout");

typedef struct AusVehicleContact {
    uint32_t size;
    uint32_t version;
    /* Velocity of the centre of mass in the vehicle frame, m/s. */
    double velocity_x;
    double velocity_y;
    double velocity_z;
    /* Positive turns right, as Unreal yaw. */
    double yaw_rate;
    /* Rise over run along the nose. Positive uphill. */
    double grade;
    /* Rise over run to the right. */
    double camber;
    AusWheelContact wheels[6];
    double reserved[4];
} AusVehicleContact;
AUS_CHECK(sizeof(AusVehicleContact) == 472, "AusVehicleContact layout");

/* Everything a car remembers. Copy it to save, compare or rewind. */
typedef struct AusVehicleState {
    uint32_t size;
    uint32_t version;
    /* -1 reverse, 0 neutral, 1 and up forward. */
    int32_t gear;
    int32_t gear_target;
    /* 1 while the engine turns by itself. */
    uint32_t engine_on;
    /* 1 while the front axle and low range are engaged. */
    uint32_t low_engaged;
    uint64_t steps;
    /* Crank speed. */
    double rpm;
    /* 0 open to 1 locked. */
    double clutch;
    /* Seconds left of the current shift. */
    double shift_left;
    /* Seconds before the automatic may shift again. */
    double shift_hold;
    double throttle;
    double brake;
    /* Rack position, -1 left to +1 right. */
    double steer;
    double boost;
    /* Seconds of cranking so far. */
    double crank;
    /* Seconds held at a standstill on the brake, before reverse. */
    double hold;
    double wheel_speed[6];
    /* Rolling angle for the visual wheel, radians, wrapped. */
    double wheel_angle[6];
    /* Lagged tyre slip, along and across. */
    double slip_x[6];
    double slip_y[6];
    /* 0 sound to 1 flat. Written by the caller. */
    double tyre_damage[6];
    /* Panel damage, 0 to 1. Written by the caller. Front costs power, rear costs grip,
     * left and right bend the steering. */
    double damage_front;
    double damage_rear;
    double damage_left;
    double damage_right;
    /* 0 empty to 1 full. An empty tank stops the engine. Written by the caller. */
    double fuel;
    /* Cargo shift behind the body, m/s2 equivalent. x forward, y right. */
    double cargo_x;
    double cargo_y;
    double cargo_rate_x;
    double cargo_rate_y;
    double reserved[10];
} AusVehicleState;
AUS_CHECK(sizeof(AusVehicleState) == 504, "AusVehicleState layout");

typedef struct AusWheelOutput {
    /* Force of the ground on the tyre in the vehicle frame, N. Apply it at the contact point. */
    double force_x;
    double force_y;
    /* Suspension force on the body, up, N. Do not apply it when you sent load_override. */
    double force_z;
    /* Road-wheel angle, radians, positive right. */
    double steer_angle;
    /* From the engine and to the brakes, N m. For Chaos wheels instead of force_x and force_y. */
    double drive_torque;
    double brake_torque;
    /* rad/s. */
    double angular_speed;
    double load;
    /* Slip ratio, and slip angle in radians. */
    double slip_ratio;
    double slip_angle;
    /* Grip in use: 1 is the peak, above 1 the tyre slides. Drive sound and smoke with it. */
    double saturation;
    /* 0 rolling on the road to 1 floating on water. */
    double aquaplane;
} AusWheelOutput;
AUS_CHECK(sizeof(AusWheelOutput) == 96, "AusWheelOutput layout");

typedef struct AusVehicleOutput {
    uint32_t size;
    uint32_t version;
    int32_t gear;
    /* 1 during a gear change. */
    uint32_t shifting;
    uint32_t engine_on;
    /* 1 in the step in which the engine stalled. */
    uint32_t stalled;
    double rpm;
    /* Forward speed, m/s. Negative in reverse. */
    double speed;
    double clutch;
    double throttle;
    double brake;
    /* Rack position, -1 to +1. Times steer_lock and steer_ratio is the steering wheel. */
    double steer;
    /* Crank torque, N m. Negative on engine braking. */
    double engine_torque;
    /* Share of the torque available at this rpm, 0 to 1. */
    double engine_load;
    double boost;
    /* Air drag along the nose, N, negative when moving forward. Apply at the centre of mass. */
    double drag_x;
    /* Extra moments from the shifting load, N m: nose up, right side down. Apply to the body. */
    double cargo_pitch;
    double cargo_roll;
    /* Self-aligning torque at the rack, -1 to 1. For a wheel or trigger resistance. */
    double steer_feedback;
    /* Largest saturation of any grounded tyre. */
    double slip;
    AusWheelOutput wheels[6];
    double reserved[8];
} AusVehicleOutput;
AUS_CHECK(sizeof(AusVehicleOutput) == 776, "AusVehicleOutput layout");

/* A reference chassis on a sloping plane: springs, pitch, roll and yaw. Tests, tuning and
 * distant AI cars use it. The player's car in the game is a Chaos body. */
typedef struct AusRig {
    uint32_t size;
    uint32_t version;
    /* Same surface under every wheel unless split. */
    uint32_t surface;
    /* Surface under the right wheels when split is 1. */
    uint32_t surface_right;
    uint32_t split;
    uint32_t reserved_flags;
    /* Ground, m. x forward and y right at yaw 0, as Unreal. */
    double x;
    double y;
    /* Height of the centre of mass above the plane, m. */
    double z;
    /* Radians. Positive yaw turns right, positive pitch lifts the nose, positive roll drops the right side. */
    double yaw;
    double pitch;
    double roll;
    /* Vehicle frame, m/s and rad/s. */
    double velocity_x;
    double velocity_y;
    double velocity_z;
    double yaw_rate;
    double pitch_rate;
    double roll_rate;
    /* Slope of the plane along world x: positive climbs. */
    double grade;
    /* Slope of the plane along world y. */
    double camber;
    double water;
    double loose;
    /* Travelled along the nose, m. */
    double distance;
    /* Acceleration felt in the last step, m/s2. */
    double accel_x;
    double accel_y;
    double reserved[8];
} AusRig;
AUS_CHECK(sizeof(AusRig) == 240, "AusRig layout");

/* ---- Events ---- */

/* Rules answer with events. `a`, `b` and `value` depend on the kind. */
#define AUS_MAX_EVENTS 32u

typedef struct AusEvent {
    /* AUS_EV_*. */
    uint32_t kind;
    int32_t a;
    int32_t b;
    int32_t reserved;
    double value;
} AusEvent;
AUS_CHECK(sizeof(AusEvent) == 24, "AusEvent layout");

/* Every call that takes AusEvents starts by clearing it. */
typedef struct AusEvents {
    uint32_t size;
    uint32_t version;
    uint32_t count;
    /* Events that did not fit. Always 0 with the current rules. */
    uint32_t dropped;
    AusEvent items[32];
} AusEvents;
AUS_CHECK(sizeof(AusEvents) == 784, "AusEvents layout");

/* Story stage changed. a: old stage, b: new stage. Show its beat and save a checkpoint. */
#define AUS_EV_STAGE 1u
/* The neighbours paid. a: lei, b: AUS_PAY_*. */
#define AUS_EV_PAY 2u
/* Set the wanted level to a. Pass it to aus_pursuit_set_stars. */
#define AUS_EV_STARS 3u
/* Say a line. a: AUS_LINE_*, b: which one. */
#define AUS_EV_LINE 4u
/* Write a checkpoint without a change of stage. */
#define AUS_EV_SAVE 5u
/* Open a panel. a: AUS_PANEL_*. */
#define AUS_EV_PANEL 6u
/* Close the open panel. a: AUS_PANEL_*. */
#define AUS_EV_PANEL_DONE 7u
/* A register entry with the wrong serial. a: entry. */
#define AUS_EV_WRONG_SERIAL 8u
/* Pipe struck. a: 0 left (tur) or 1 right (retur), b: 1 correct, 0 wrong and the floor restarts. */
#define AUS_EV_PIPE 9u
/* A floor signed. a: floor from 0. */
#define AUS_EV_FLOOR 10u
/* Feed locked. a: channel from 0. */
#define AUS_EV_FEED 11u
/* E pressed off the green band. a: channel. */
#define AUS_EV_OFF_BAND 12u
/* Radio relay taken over. a: relay from 0, b: relays taken so far. */
#define AUS_EV_RELAY 13u
/* The block opened the city circuit. For good. */
#define AUS_EV_SHARED 14u
/* Warm water. value: seconds of sprint. */
#define AUS_EV_SPRINT 15u
/* Ilie was detained. a: how many times now. The neighbours pay: money does not change. */
#define AUS_EV_FINE 16u
/* The final notice is due. a: whole minutes, or -1 if unknown. b: fines. value: 38 or 60 degrees. */
#define AUS_EV_ACCOUNTS 17u
/* The lift moved. a: 1 upstairs, 0 street. */
#define AUS_EV_LIFT 18u
/* The chase starts over quietly: pass value to aus_pursuit_calm. */
#define AUS_EV_CALM 19u
/* Stars changed. a: old, b: new. */
#define AUS_EV_WANTED 32u
/* The patrol saw the player again after a search. */
#define AUS_EV_SPOTTED 33u
/* Contact lost. The stars turn blue. */
#define AUS_EV_SEARCHING 34u
/* Last star gone. */
#define AUS_EV_ESCAPED 35u
/* Detained. Pass AUS_ACT_DETAINED to the story, then aus_pursuit_detained. */
#define AUS_EV_ARREST 36u
/* Send the two reserve cruisers to block the road ahead, once per pursuit. value: metres
 * ahead along the road. Leave the side open that the player is not on. */
#define AUS_EV_ROADBLOCK 37u
/* Roadblock passed cleanly: one star less. */
#define AUS_EV_SLIPPED 38u
/* An officer raises a pistol. a: officer index. value: seconds until the shot. */
#define AUS_EV_AIM 39u
/* The bearing is fixed: a sidestep now avoids the shot. a: officer index. */
#define AUS_EV_AIM_FIXED 40u
/* Fire along the fixed bearing. a: officer index. value: damage on foot. */
#define AUS_EV_SHOT 41u
/* The aim was broken. a: officer index. */
#define AUS_EV_AIM_LOST 42u

/* ---- Story ---- */

#define AUS_STAGE_BRIEF 0u
#define AUS_STAGE_METER 1u
#define AUS_STAGE_LOAD 2u
#define AUS_STAGE_ESCAPE 3u
#define AUS_STAGE_ALEX 4u
#define AUS_STAGE_NICU 5u
#define AUS_STAGE_EVADE 6u
#define AUS_STAGE_PETITION 7u
#define AUS_STAGE_TOWER 8u
#define AUS_STAGE_HOLD 9u
#define AUS_STAGE_GATE 10u
#define AUS_STAGE_LIFT 11u
#define AUS_STAGE_DESK 12u
#define AUS_STAGE_FREE 13u
#define AUS_STAGE_COUNT 14u
/* Not decided yet. */
#define AUS_SUPPLY_NONE 0u
/* 60 degrees, only for Scara B. */
#define AUS_SUPPLY_BLOCK 1u
/* 38 degrees for all of Bucharest. */
#define AUS_SUPPLY_CITY 2u
/* Mara, petrol money: 45 lei on reaching the alex stage. */
#define AUS_PAY_MARA 0
/* Scara B, whip-round: 90 lei on reaching the tower stage. */
#define AUS_PAY_WHIPROUND 1
/* Scara B, water adjustment: 240 lei for the city ending. */
#define AUS_PAY_ADJUSTMENT 2
/* Scara A, showers by the hour: 240 lei for the block ending. */
#define AUS_PAY_SHOWERS 3
/* The stage's own line. b: stage. The ending has none: AUS_LINE_MAMA follows the news. */
#define AUS_LINE_BEAT 0
/* Cut into the broadcast. b: 0 to 2. */
#define AUS_LINE_ON_AIR 1
/* Mara after a detention. */
#define AUS_LINE_DETAINED 2
/* Tanti Anica when the block shares its water. */
#define AUS_LINE_SHARED 3
/* Mama's call after the news. b: AUS_SUPPLY_*. */
#define AUS_LINE_MAMA 4
#define AUS_PANEL_BILL 0
#define AUS_PANEL_REGISTER 1
#define AUS_PANEL_PIPES 2
#define AUS_PANEL_TUNER 3
#define AUS_PANEL_VALVES 4
/* E at the story marker. Opens the panel for brief, alex, petition, tower and desk.
 * Advances meter, nicu, gate on foot and lift. At load the engine opens the car door instead. */
#define AUS_ACT_USE 0u
/* Take the bill in its panel. */
#define AUS_ACT_TAKE_BILL 1u
/* Pick a register entry. arg: 0 canteen 2463, 1 protocol pool 2436, 2 laundry 2346. */
#define AUS_ACT_REGISTER 2u
/* Strike a pipe. arg: 0 left, 1 right. */
#define AUS_ACT_PIPE 3u
/* E while tuning. */
#define AUS_ACT_TUNE 4u
/* Turn the valves. arg: AUS_SUPPLY_BLOCK or AUS_SUPPLY_CITY. */
#define AUS_ACT_VALVES 5u
/* Take over a radio relay. arg: 0 to 5. */
#define AUS_ACT_RELAY 6u
/* Hit the Ministry gate with a car. value: closing speed, m/s. Opens at 25 km/h. */
#define AUS_ACT_RAM_GATE 7u
/* Use the Ministry lift. */
#define AUS_ACT_LIFT 8u
/* Da si la vecini, at the noticeboard at home. Needs three relays. */
#define AUS_ACT_SHARE 9u
/* Warm up. arg: 0 at the Scara B noticeboard, 1 to 4 at a river fountain. */
#define AUS_ACT_WARM 10u
/* The Militia caught Ilie. */
#define AUS_ACT_DETAINED 11u
/* Close a panel without finishing. Signed floors stay signed. The tuner starts again. */
#define AUS_ACT_LEAVE_PANEL 12u
#define AUS_RELAY_COUNT 6u
#define AUS_FLOOR_COUNT 3u
#define AUS_FEED_COUNT 3u
/* Metres from the Ministry marker that end the escape. */
#define AUS_ESCAPE_DISTANCE 180.0
/* Seconds on air, and how far from the tower they count. */
#define AUS_HOLD_SECONDS 25.0
#define AUS_HOLD_RADIUS 55.0
/* 25 km/h. */
#define AUS_GATE_SPEED 6.94

/* What the engine sees around the player this step. */
typedef struct AusStoryWorld {
    uint32_t size;
    uint32_t version;
    /* In the driver's seat, doors shut. */
    uint32_t driving;
    /* Between street and seat, or being pulled out. */
    uint32_t in_transfer;
    /* The marker of the current stage is in reach on foot (3.05 m, 3.8 m at the gate) with a
     * clear line to it. */
    uint32_t at_marker;
    /* Within 2.7 m of the lift on the current floor. */
    uint32_t at_lift;
    int32_t stars;
    uint32_t reserved_flags;
    /* Straight-line distance over the ground, m. */
    double ministry_distance;
    double tower_distance;
    /* 0 to 100. */
    double health;
    double reserved[5];
} AusStoryWorld;
AUS_CHECK(sizeof(AusStoryWorld) == 96, "AusStoryWorld layout");

/* The campaign. Plain data with no pointers: a checkpoint is a copy of it. */
typedef struct AusStoryState {
    uint32_t size;
    uint32_t version;
    /* AUS_STAGE_*. */
    uint32_t stage;
    /* AUS_SUPPLY_*. */
    uint32_t supply;
    uint32_t upstairs;
    /* Bit per relay taken over. */
    uint32_t relays;
    /* Broadcast cuts already heard. */
    uint32_t cuts;
    /* Times detained. */
    uint32_t fines;
    /* Open panel, AUS_PANEL_*, or -1. */
    int32_t panel;
    /* Pipes: floors signed and knocks right on the current floor. */
    uint32_t floor;
    uint32_t note;
    /* Tuner: feeds locked. */
    uint32_t feed;
    /* 1 once the final notice has been shown. */
    uint32_t accounts_shown;
    uint32_t reserved_flags;
    /* Needle, 0 to 1, and its phase. */
    double needle;
    double needle_phase;
    /* Seconds on air, 0 to 25. */
    double signal;
    /* Seconds spent on the story, or -1 in an old save. */
    double clock;
    /* Seconds in this stage since it began or was loaded. */
    double stage_time;
    /* Seconds since the ending began: valve open at 1.25, news until 6.45, Mama until 12.45. */
    double epilogue;
    /* Seconds of faster running left. */
    double sprint;
    double reserved[8];
} AusStoryState;
AUS_CHECK(sizeof(AusStoryState) == 176, "AusStoryState layout");

/* What the objective card and the tuner need, worked out from the state. */
typedef struct AusStoryView {
    uint32_t size;
    uint32_t version;
    /* 0 to 4. Act 4 is after the ending. */
    uint32_t act;
    /* 1 when the needle is in the green band. */
    uint32_t in_band;
    /* Centre of the band for the current feed, 0 to 1, and its half width. */
    double band;
    double band_half;
    /* Progress of the stage, 0 to 1, or -1 for no bar. */
    double progress;
    /* How far the last valve is open, 0 to 1. */
    double valve;
    /* Next pipe to strike: 0 left, 1 right, -1 none. */
    int32_t next_pipe;
    /* Knocks on the current floor. */
    uint32_t knocks;
    /* Relays still needed before the block can share, 0 to 3. */
    uint32_t relays_needed;
    uint32_t reserved_flags;
    double reserved[4];
} AusStoryView;
AUS_CHECK(sizeof(AusStoryView) == 96, "AusStoryView layout");

/* ---- Wanted level and pursuit ---- */

/* Offences for aus_pursuit_offence. Each raises the stars to a floor or by one, never down.
 * Took a civilian's car: at least 2. */
#define AUS_CRIME_TAKEOVER 0u
/* Took a patrol car: at least 3. */
#define AUS_CRIME_PATROL_CAR 1u
/* Ran someone over: at least 2, or one more. */
#define AUS_CRIME_RUN_OVER 2u
/* Ran an officer over: at least 3, or one more. */
#define AUS_CRIME_RUN_OVER_OFFICER 3u
/* Hit a passer-by: at least 2. */
#define AUS_CRIME_ASSAULT 4u
/* Hit an officer or shot a Ministry van: at least 3. */
#define AUS_CRIME_ASSAULT_OFFICER 5u
/* Damaged someone's car: at least 1. */
#define AUS_CRIME_DAMAGE 6u
/* A crash above 0.46 severity: one more. Not in the evade and lift stages. */
#define AUS_CRIME_CRASH 7u
/* Brought down a lamp post or traffic light: 1 if there were none. */
#define AUS_CRIME_POLE 8u

/* What the engine sees of the chase this step. */
typedef struct AusPursuitInput {
    uint32_t size;
    uint32_t version;
    uint32_t driving;
    uint32_t in_transfer;
    /* Indoors, on another floor, in a panel or a cutscene: the chase waits. */
    uint32_t sheltered;
    /* At least one active officer or car sees the player now. Use aus_pursuit_can_see for
     * range and facing, then trace the line yourself. */
    uint32_t seen;
    /* Officers and cars chasing now. */
    uint32_t pursuers;
    /* AUS_STAGE_*. Gate and hold keep their stars, evade ends when the stars do. */
    uint32_t stage;
    /* Largest aus_pursuit_pressure of any pursuer. */
    double pressure;
    /* Nearest patrol vehicle, m. A large number if none. */
    double nearest_car;
    /* Player position and velocity over the ground, original or Unreal axes, m. */
    double x;
    double y;
    double velocity_x;
    double velocity_y;
    /* The player's street runs straight for the roadblock distance and is free. */
    uint32_t road_clear;
    /* The player passed the roadblock: 0 no, 1 cleanly through the open side, 2 otherwise. */
    uint32_t roadblock_passed;
    double reserved[4];
} AusPursuitInput;
AUS_CHECK(sizeof(AusPursuitInput) == 120, "AusPursuitInput layout");

typedef struct AusPursuitState {
    uint32_t size;
    uint32_t version;
    /* 0 to 5. */
    int32_t stars;
    /* 1 when contact is lost: blue stars. */
    uint32_t searching;
    /* 0 none, 1 set up now, 2 used in this pursuit. */
    uint32_t roadblock;
    uint32_t reserved_flags;
    double time;
    /* 0 to 1. At 1 Ilie is detained. */
    double pressure;
    /* 0 to 5 s of clear road. At 5 one star goes. */
    double escape;
    /* Seconds in which nothing can be detained or lost. */
    double grace;
    /* Seconds before patrols regroup after a detention. */
    double regroup;
    /* Seconds since the last sighting, and where and how fast it was. */
    double unseen;
    double last_x;
    double last_y;
    double last_vx;
    double last_vy;
    /* Seconds at four stars or more. */
    double alert;
    double warned;
    double offence_wait;
    /* Seconds left of the current roadblock. */
    double roadblock_left;
    double reserved[8];
} AusPursuitState;
AUS_CHECK(sizeof(AusPursuitState) == 200, "AusPursuitState layout");

/* How many of each to put on the street and how they move, for these stars. */
typedef struct AusPatrolPlan {
    uint32_t size;
    uint32_t version;
    uint32_t officers;
    uint32_t cruisers;
    uint32_t vans;
    uint32_t helicopter;
    /* Full speed toward the player, m/s. */
    double cruiser_speed;
    double van_speed;
    double officer_speed;
    /* How far away a unit can see the player, m. */
    double sight;
    double reserved[4];
} AusPatrolPlan;
AUS_CHECK(sizeof(AusPatrolPlan) == 88, "AusPatrolPlan layout");

#define AUS_UNIT_OFFICER 0u
#define AUS_UNIT_CRUISER 1u
#define AUS_UNIT_VAN 2u

/* ---- Officers' pistols ---- */

#define AUS_MAX_OFFICERS 8u

typedef struct AusOfficer {
    /* Up, armed, on the player's floor and not punching, stunned or in the water. */
    uint32_t can_fire;
    /* Clear line to the player, with no bystander in it. */
    uint32_t clear;
    double distance;
    /* Angle between the officer's facing and the player, radians. */
    double angle;
} AusOfficer;
AUS_CHECK(sizeof(AusOfficer) == 24, "AusOfficer layout");

typedef struct AusFireInput {
    uint32_t size;
    uint32_t version;
    int32_t stars;
    uint32_t driving;
    /* Grace, transfer, search, panel, bout or shelter: no shooting. */
    uint32_t blocked;
    /* Entries used in officers. */
    uint32_t count;
    /* Player speed, m/s. */
    double speed;
    AusOfficer officers[8];
    double reserved[2];
} AusFireInput;
AUS_CHECK(sizeof(AusFireInput) == 240, "AusFireInput layout");

/* One officer aims at a time. The others keep closing in. */
typedef struct AusFireState {
    uint32_t size;
    uint32_t version;
    /* Index into officers, or -1. */
    int32_t officer;
    /* 1 once the bearing is fixed. */
    uint32_t fixed;
    /* What the officer aims at: 1 a driver, 0 someone on foot. */
    uint32_t driving;
    uint32_t reserved_flags;
    double elapsed;
    double duration;
    /* Seconds before anyone may aim. */
    double wait;
    double reserved[4];
} AusFireState;
AUS_CHECK(sizeof(AusFireState) == 80, "AusFireState layout");

/* ---- Library ---- */

/* AUS_ABI_VERSION of the linked library. Compare it with the header once at startup. */
uint32_t aus_abi_version(void);
/* AUS_ABI_MINOR of the linked library. */
uint32_t aus_abi_minor(void);
int32_t aus_events_init(AusEvents *events);

/* ---- Vehicles ---- */

int32_t aus_vehicle_params_init(AusVehicleParams *params);
/* Read one car from the text of Data/vehicles/fleet.json. Allocates, so load at startup. */
int32_t aus_fleet_load(const uint8_t *json, size_t json_len, int32_t style, AusVehicleParams *params);
/* Check the parameters and work out ride heights, loads and speeds. */
int32_t aus_vehicle_derive(const AusVehicleParams *params, AusVehicleDerived *derived);
int32_t aus_driver_input_init(AusDriverInput *input);
int32_t aus_vehicle_contact_init(AusVehicleContact *contact);
/* A parked, undamaged car with the engine off and a full tank. */
int32_t aus_vehicle_state_init(const AusVehicleParams *params, AusVehicleState *state);
int32_t aus_vehicle_output_init(AusVehicleOutput *out);
/* Advance one car by one fixed step of 1 / AUS_VEHICLE_HZ. Measure contacts, call this,
 * apply the wheel forces and drag, then step the body. Gravity stays with the engine. */
int32_t aus_vehicle_step(const AusVehicleParams *params, const AusDriverInput *input, const AusVehicleContact *contact, AusVehicleState *state, AusVehicleOutput *out, double dt);
/* The reference chassis at rest on level, dry asphalt. */
int32_t aus_rig_init(const AusVehicleParams *params, AusRig *rig);
/* Contacts, aus_vehicle_step and body motion in one call. */
int32_t aus_rig_step(const AusVehicleParams *params, const AusDriverInput *input, AusVehicleState *state, AusRig *rig, AusVehicleOutput *out, double dt);

/* ---- Story ---- */

/* A new campaign at the bill. */
int32_t aus_story_init(AusStoryState *state);
int32_t aus_story_world_init(AusStoryWorld *world);
/* Something the player did. An action that does not fit the stage is ignored: AUS_OK and
 * no events. `arg` and `value` are described with each AUS_ACT_*. */
int32_t aus_story_act(AusStoryState *state, const AusStoryWorld *world, uint32_t action, int32_t arg, double value, AusEvents *events);
/* Time passes. Call at AUS_RULES_HZ, also while the tuner is open. Not while paused. */
int32_t aus_story_step(AusStoryState *state, const AusStoryWorld *world, AusEvents *events, double dt);
/* Call on a loaded checkpoint before the first step. It repairs what a damaged file got
 * wrong and keeps the chapter, the relays and the ending. Panels start closed. */
int32_t aus_story_restore(AusStoryState *state);
int32_t aus_story_view(const AusStoryState *state, const AusStoryWorld *world, AusStoryView *view);

/* ---- Wanted level and pursuit ---- */

int32_t aus_pursuit_init(AusPursuitState *state);
int32_t aus_pursuit_input_init(AusPursuitInput *input);
/* Set the stars outright, as the story does. Gives AUS_EV_WANTED if they change. */
int32_t aus_pursuit_set_stars(AusPursuitState *state, int32_t stars, AusEvents *events);
/* Report an AUS_CRIME_*. `stage` is the current AUS_STAGE_*. */
int32_t aus_pursuit_offence(AusPursuitState *state, uint32_t offence, uint32_t stage, AusEvents *events);
/* Clear the arrest pressure and give at least `seconds` of grace: 3.5 when the story moves
 * on, 2.8 after a takeover, 6 after a load. */
int32_t aus_pursuit_calm(AusPursuitState *state, double seconds);
int32_t aus_pursuit_step(AusPursuitState *state, const AusPursuitInput *input, AusEvents *events, double dt);
/* Finish an arrest: the stars the stage keeps, 9 s of grace and 5 s before patrols regroup. */
int32_t aus_pursuit_detained(AusPursuitState *state, uint32_t stage, AusEvents *events);
int32_t aus_pursuit_plan(int32_t stars, uint32_t driving, AusPatrolPlan *plan);
/* Arrest pressure of one unit, 0 to 1. Send the largest in AusPursuitInput.pressure. Only for
 * units with a clear line to the player. `half_lengths` is half the unit's length plus half
 * the player's car. `kind` is AUS_UNIT_*. */
double aus_pursuit_pressure(uint32_t kind, int32_t stars, uint32_t driving, double distance, double player_speed, double half_lengths);
/* 1 if a unit could see the player with nothing in between, else 0. `facing` is the cosine of
 * the angle between the unit's nose and the player. */
int32_t aus_pursuit_can_see(uint32_t kind, int32_t stars, uint32_t driving, double distance, double facing);

/* ---- Officers' pistols ---- */

int32_t aus_fire_init(AusFireState *state);
int32_t aus_fire_input_init(AusFireInput *input);
/* On AUS_EV_SHOT trace the fixed bearing yourself. A bystander in the line stops the shot. A
 * dodge at that moment avoids it. */
int32_t aus_fire_step(AusFireState *state, const AusFireInput *input, AusEvents *events, double dt);
/* Severity of a hit on the player's car, for the damage model. */
double aus_fire_car_severity(int32_t stars);

/* ---- Blood runtime ---- */

/* Why the last aus_* call on this thread returned AUS_TRAPPED. 0 if it did not trap. */
int32_t aus_rt_last_trap_code(void);
const char *aus_rt_last_trap_msg(void);
/* Only for threads that call aus_fleet_load, the one function that allocates: leave
 * returns the thread's arena before the thread ends. */
int32_t aus_rt_thread_enter(void);
void aus_rt_thread_leave(void);

#undef AUS_CHECK
#ifdef __cplusplus
}
#endif
#endif
