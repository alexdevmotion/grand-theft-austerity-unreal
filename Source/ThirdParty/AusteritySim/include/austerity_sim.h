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
#define AUS_ABI_MINOR 3u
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
/* A slot was taken in hand. a: AUS_SLOT_*, b: the old one. */
#define AUS_EV_SLOT 48u
/* A blow starts. a: 1 to 3 in the combo, b: AUS_BLOW_*. value: seconds it lasts. */
#define AUS_EV_SWING 49u
/* The fist or spanner is out. Find who is in reach and call aus_fight_land. a: 1 to 3,
 * b: AUS_BLOW_*. value: reach, m. */
#define AUS_EV_CONTACT 50u
/* Fire along the reticle. a: AUS_SLOT_*. value: range, m. Take a flare from the pocket for
 * the signal pistol and report AUS_CRIME_FLARE. */
#define AUS_EV_FIRE 51u
/* Nothing to fire. a: AUS_SLOT_*. */
#define AUS_EV_EMPTY 52u
/* Recharging. a: AUS_SLOT_*. value: seconds. */
#define AUS_EV_RELOAD 53u
/* Ready again. a: AUS_SLOT_*. */
#define AUS_EV_LOADED 54u
/* The guard went up or down. a: 1 or 0. */
#define AUS_EV_GUARD 55u
/* A blow caught on the guard. value: health lost. */
#define AUS_EV_BLOCK 56u
/* A blow turned aside. Pass it to aus_foe_parried. A counter is ready for 0.9 s. */
#define AUS_EV_PARRY 57u
/* A dodge starts. */
#define AUS_EV_DODGE 58u
/* A blow or shot missed because of a dodge. */
#define AUS_EV_EVADED 59u
/* Ilie is hit. value: health lost. Push him back at 2.4 m/s. */
#define AUS_EV_HURT 60u
/* No health left. value: seconds on the ground. */
#define AUS_EV_DOWN 61u
/* The neighbours are here: pass AUS_ACT_DETAINED to the story, then aus_pursuit_detained.
 * In the ring the bout ends instead. */
#define AUS_EV_RESCUED 62u
/* Pass value to aus_pursuit_ease. */
#define AUS_EV_EASE 63u
/* Someone starts a blow at Ilie. value: seconds until it lands. */
#define AUS_EV_FOE_SWING 64u
/* The blow lands now: call aus_fight_defend unless grace or a transfer protects him.
 * value: health it costs. */
#define AUS_EV_FOE_CONTACT 65u
/* Someone went down. a: AUS_TARGET_*, b: 1 for good. */
#define AUS_EV_FOE_DOWN 66u
/* A round begins: put the rival 3.85 m in front of Ilie inside the circle, face to face, and
 * ring the bell. a: AUS_RIVAL_*. value: seconds before either may strike. */
#define AUS_EV_ROUND 67u
/* Someone is on the canvas. a: AUS_RIVAL_*, b: 1 Ilie won it. value: seconds until the next. */
#define AUS_EV_ROUND_OVER 68u
/* The bout is over and Ilie has his old health back. a: AUS_BOUT_*, b: AUS_RIVAL_*. value:
 * seconds it took. Pay AUS_PRIZE_BOUT for a win. */
#define AUS_EV_BOUT_END 69u
/* The rival caught Ilie's blow. a: AUS_RIVAL_*. value: seconds until a blow may come back. */
#define AUS_EV_RIVAL_BLOCK 70u
/* The blow went through a raised guard. a: AUS_RIVAL_*. */
#define AUS_EV_GUARD_BREAK 71u
/* The pocket changed: save it. a: lei in or out, b: AUS_POCKET_*. value: its arg. */
#define AUS_EV_RECEIPT 80u
/* The pocket did not change. a: AUS_NO_*, b: AUS_POCKET_*. value: lei missing, for AUS_NO_MONEY. */
#define AUS_EV_REFUSED 81u
/* Food. value: pass it to aus_fight_heal. */
#define AUS_EV_HEAL 82u
/* The line moved up. a: AUS_LINE_UP_*, b: people ahead. 0 is Ilie's turn. */
#define AUS_EV_QUEUE 83u
/* The place in the line is gone. a: AUS_LINE_UP_*, b: 0 given up, 1 the bag was called and
 * nobody came. */
#define AUS_EV_QUEUE_LOST 84u
/* A part was judged. a: AUS_PART_*, b: 1 right, 0 wrong. */
#define AUS_EV_PART 85u
/* Eight parts done. a: lei for AUS_POCKET_WORK, b: 1 for a perfect shift. */
#define AUS_EV_SHIFT 86u
/* A letter at the typewriter. a: AUS_KEY_*, b: line from 0. */
#define AUS_EV_KEY 90u
/* A switchboard tile was turned. a: sockets lit now, b: how many were before. */
#define AUS_EV_TILE 91u
/* A street job starts its clock. a: AUS_JOB_*. value: seconds it may take. */
#define AUS_EV_RUN 92u
/* A checkpoint, a copy delivered or a stop served. a: from 0, b: 1 if it was the last. value:
 * seconds so far. The rally compares it with aus_job_split. */
#define AUS_EV_RUN_GATE 93u
/* The run is over without pay. a: AUS_LOST_*. */
#define AUS_EV_RUN_LOST 94u
/* A job is finished. a: AUS_JOB_*. value: the score for aus_jobs_file. */
#define AUS_EV_JOB 95u
/* The job went into the plan: save it. a: lei for AUS_POCKET_PAY, b: 1 a new best, 2 also the
 * last of the five. value: the score as recorded. */
#define AUS_EV_JOB_FILED 96u
/* Something for the archive was found the first time. a: AUS_FOUND_*, b: tapes so far. value:
 * 1 when it opened Radio 89,9. */
#define AUS_EV_FOUND 97u
/* The petrol run moved on. a: AUS_SUNDAY_*. value depends on it. */
#define AUS_EV_SUNDAY 100u
/* A night event moved on. a: AUS_NIGHT_* step, b: AUS_EVENT_*. value: seconds so far. */
#define AUS_EV_NIGHT 101u
/* The mountain rally moved on. a: AUS_PASS_*, b and value depend on it. */
#define AUS_EV_PASS 102u
/* A note on the tambal. a: AUS_NOTE_*, b: lane. value: seconds off, early below 0. */
#define AUS_EV_NOTE 103u
/* The tune is over. a: lei for AUS_POCKET_PAY, b: percent. */
#define AUS_EV_CONCERT 104u
/* The volleyball went on. a: AUS_VOLLEY_*, b depends on it. */
#define AUS_EV_VOLLEY 105u
/* The dance is over. a: percent. */
#define AUS_EV_DANCE 106u
/* In the water. a: AUS_SWIM_* step, b and value depend on it. */
#define AUS_EV_SWIM 107u
/* On the giant board. a: AUS_CHESS_*, b and value depend on it. */
#define AUS_EV_CHESS 108u
/* At the relay desk. a: AUS_DESK_*, b depends on it. */
#define AUS_EV_RELAY_DESK 109u
/* Entered in the summer or mountain book: save it. a: lei paid out or in, b: AUS_TRIP_*.
 * value: stamps of the summer so far. */
#define AUS_EV_TRIP 110u
/* An achievement is earned: save the ledger. a: AUS_MERIT_*, b: how many so far. */
#define AUS_EV_MERIT 111u
/* The midnight circuit. a: AUS_MIDNIGHT_*, b: gate from 0. value: seconds. */
#define AUS_EV_MIDNIGHT 112u
/* A paper from a counter. a: AUS_PAPER_*, b: papers in order so far, 0 to 3. value: 1 when
 * this one was new: save it. */
#define AUS_EV_PAPER 113u
/* The car is as new: aus_vehicle damage back to 0, health 100. Save it. */
#define AUS_EV_REPAIRED 114u
/* A metro train arrives at the next station. a: its direction. */
#define AUS_EV_TRAIN 115u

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
/* Fired the signal pistol: 1 if there were none. */
#define AUS_CRIME_FLARE 9u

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

/* ---- Fighting on foot ---- */

/* Belt slots, in the order of the number keys 1 to 8. */
#define AUS_SLOT_FISTS 0u
#define AUS_SLOT_PULSE 1u
#define AUS_SLOT_SCATTER 2u
#define AUS_SLOT_ARC 3u
#define AUS_SLOT_SPANNER 4u
#define AUS_SLOT_SIGNAL 5u
/* Lent by mountain rescue, only on the Transfagarasan. */
#define AUS_SLOT_BOW 6u
#define AUS_SLOT_SPRAY 7u
#define AUS_SLOT_COUNT 8u
/* Buttons for AusFightInput.held and pressed.
 * Left mouse. Strikes with fists or spanner, fires anything else. Held fists keep the combo going. */
#define AUS_FIGHT_ATTACK 1u
/* V. A heavy blow with whatever is in hand. */
#define AUS_FIGHT_HEAVY 2u
/* Q. A parry needs a fresh press in the last 0.23 s before contact. */
#define AUS_FIGHT_GUARD 4u
#define AUS_FIGHT_DODGE 8u
/* Right mouse. With fists or spanner it raises the last emitter. */
#define AUS_FIGHT_AIM 16u
#define AUS_FIGHT_RELOAD 32u
#define AUS_BLOW_HIT 0u
/* The other hand: quick and light. */
#define AUS_BLOW_SECOND 1u
/* Third of a combo. */
#define AUS_BLOW_FINISH 2u
#define AUS_BLOW_HEAVY 3u
/* After a parry or a dodge. */
#define AUS_BLOW_COUNTER 4u
/* Heavy blow with the spanner. Hits up to two more in an arc. */
#define AUS_BLOW_SWEEP 5u
/* From an emitter, an arrow or a flare. */
#define AUS_BLOW_SHOT 6u
#define AUS_TARGET_PASSER_BY 0u
/* Story contacts and shopkeepers. They stagger and never go down. */
#define AUS_TARGET_FRIEND 1u
#define AUS_TARGET_OFFICER 2u
#define AUS_TARGET_CAR 3u
/* Militia or Ministry van. */
#define AUS_TARGET_VAN 4u
#define AUS_TARGET_PROP 5u
/* Opponent in the ring. */
#define AUS_TARGET_RIVAL 6u
#define AUS_TARGET_BEAR 7u
/* Top speeds on foot, m/s. */
#define AUS_PACE_STROLL 1.53
#define AUS_PACE_JOG 4.1
#define AUS_PACE_SPRINT 7.4
/* Sprint after coffee, a warm fountain or a hot meal. */
#define AUS_PACE_ENERGY 8.67
/* With the meter in his arms. */
#define AUS_PACE_CARRY 3.3
#define AUS_JUMP_SPEED 5.82
/* Gravity on foot, m/s2. A jump is 1.16 m high and lasts 0.8 s. */
#define AUS_JUMP_GRAVITY 14.55
/* Seconds on the ground after health runs out. */
#define AUS_DOWN_SECONDS 1.9
/* Half the arc a guard covers, radians. */
#define AUS_GUARD_ARC 1.99
/* Scatter fires five fronts: part 0 on the reticle, 1 at one step either side, 2 at two.
 * Someone in several fronts takes only the first, in that order. */
#define AUS_SCATTER_STEP 0.132
/* Arc hits part 0, then jumps to the nearest officer, vehicle or metal prop in the clear
 * within this many metres for part 1, and from there for part 2. */
#define AUS_ARC_HOP 8.5
/* A flare leaves the shoulder at this speed, falls, and bursts on contact or at the fuse. */
#define AUS_FLARE_SPEED 27.0
#define AUS_FLARE_GRAVITY 11.2
#define AUS_FLARE_FUSE 1.32
/* Its light dazzles officers, patrol cars and bears with a clear line this far away, m. */
#define AUS_FLARE_RADIUS 11.5
#define AUS_FLARE_CAPACITY 12u
#define AUS_ARROW_SPEED 47.0
#define AUS_ARROW_GRAVITY 9.81
/* Bear spray: how far it carries, m, and half its cone, radians. */
#define AUS_SPRAY_REACH 7.2
#define AUS_SPRAY_ARC 0.46

typedef struct AusFightInput {
    uint32_t size;
    uint32_t version;
    /* On foot and free: no panel, transfer, tumble, water, cutscene or wheel. Otherwise time
     * passes and nothing else happens. */
    uint32_t enabled;
    /* AUS_FIGHT_* bits down now, and pressed since the last step. Send a press once. */
    uint32_t held;
    uint32_t pressed;
    /* Bit per slot that may be drawn here. Fists always may. */
    uint32_t owned;
    /* Slot to take in hand, or -1. 0 puts everything away. */
    int32_t select;
    /* Mouse wheel: 1 next slot, -1 previous. */
    int32_t cycle;
    /* Off the ground: no blows, guard or dodge. Shooting works. */
    uint32_t airborne;
    /* 0 street, 1 in the ring between rounds, 2 in a live round. Fists only in the ring. */
    uint32_t bout;
    /* Flares in the pocket. */
    uint32_t flares;
    uint32_t reserved_flags;
    double reserved[4];
} AusFightInput;
AUS_CHECK(sizeof(AusFightInput) == 80, "AusFightInput layout");

typedef struct AusFightState {
    uint32_t size;
    uint32_t version;
    /* AUS_SLOT_* in hand. */
    uint32_t slot;
    /* Emitter that aiming raises, 1 to 3. */
    uint32_t emitter;
    /* Current or last blow: 1 to 3 in the combo, AUS_BLOW_*, and whether it is the spanner. */
    uint32_t combo;
    uint32_t blow;
    uint32_t iron;
    /* The last blow landed on a person, so the next one continues the combo. */
    uint32_t connected;
    uint32_t guarding;
    /* A press waiting for the hands to come free: 0 none, 1 light, 2 heavy. */
    uint32_t buffered;
    /* The attack button is held since a press that counted, and began with the fists. */
    uint32_t firing;
    uint32_t fists_held;
    /* The guard press is fresh enough for a parry. */
    uint32_t parry_armed;
    uint32_t reserved_flags;
    /* Charges per slot: Pulse 12, Scatter 5, Arc 7, bow 1, spray 5. */
    uint32_t ammo[8];
    /* Seconds of recharge left per slot. */
    double reload[8];
    double time;
    /* 0 to 100. */
    double health;
    /* Progress of the blow and of the dodge, 0 when idle to 1. */
    double punch;
    double dodge;
    /* Seconds the blow takes from start to end. */
    double swing_time;
    /* 0 down to 1 up. */
    double guard;
    /* 0 to 1, for the camera and the arms. */
    double aim;
    double recoil;
    /* Seconds without control after a hit. */
    double stunned;
    /* Seconds before he can jump after a hit. */
    double recovery;
    /* Seconds left on the ground. */
    double down;
    /* Seconds in which nothing hurts. Keeps falling: under -5 health returns. */
    double immune;
    /* Seconds left of each window. Zero or less is over. */
    double riposte;
    double parry;
    double parry_wait;
    double dodge_wait;
    double sequence;
    double stance;
    double buffer_left;
    double swing_wait;
    double shot_wait;
    double spray_wait;
    /* Seconds since the guard button went down. */
    double guard_age;
    double reserved[7];
} AusFightState;
AUS_CHECK(sizeof(AusFightState) == 392, "AusFightState layout");

/* What the camera, the arms, the feet and the HUD need. */
typedef struct AusFightView {
    uint32_t size;
    uint32_t version;
    /* Free to act. */
    uint32_t ready;
    /* Hands up: face the opponent and walk around them. */
    uint32_t fighting;
    /* Something that shoots is raised. */
    uint32_t aiming;
    /* The next blow is a counter. */
    uint32_t riposte;
    /* A dodge avoids blows and shots now. */
    uint32_t evading;
    /* What fires or strikes now: the emitter while aiming with empty hands. */
    uint32_t slot;
    /* Charges left and in all. 0 and 0 for hands and spanner. */
    uint32_t ammo;
    uint32_t ammo_max;
    /* Recharge done, 0 to 1. 1 when ready. */
    double loaded;
    /* Part of the blow at which it lands, 0.43 or 0.52. */
    double contact;
    /* How far to look for a target: reach at contact, m. */
    double reach;
    /* Before contact Ilie steps in at up to this speed, until stand_off metres remain. */
    double lunge;
    double stand_off;
    /* Speed of the dodge now, m/s. */
    double dash;
    /* Top speed while fighting or aiming, m/s. 0 leaves the pace to the legs. */
    double pace;
    double reserved[5];
} AusFightView;
AUS_CHECK(sizeof(AusFightView) == 136, "AusFightView layout");

/* One hit, worked out. Turn the push away from Ilie. */
typedef struct AusBlow {
    uint32_t size;
    uint32_t version;
    /* AUS_BLOW_*. */
    uint32_t kind;
    /* AUS_CRIME_* to report, or -1. Not indoors, and not for Ilie's own car. */
    int32_t crime;
    /* Health it costs a person. Divide by 200 for the severity of a dent. */
    double damage;
    /* Speed it gives, m/s. */
    double force;
    /* Seconds without control. */
    double stun;
    /* Up to more others within more_arc radians either side of the target take this. */
    uint32_t more;
    uint32_t reserved_flags;
    double more_arc;
    double more_damage;
    double more_force;
    /* Camera shake, 0 to 1. */
    double shake;
    double reserved[4];
} AusBlow;
AUS_CHECK(sizeof(AusBlow) == 112, "AusBlow layout");

/* Health and fists of someone who is not Ilie. */
typedef struct AusFoeState {
    uint32_t size;
    uint32_t version;
    /* AUS_TARGET_*. */
    uint32_t kind;
    /* Brought down, or a vehicle with no health left. Officers stay down for this pursuit: do not send another in their place. */
    uint32_t out;
    /* 0 to 100. */
    double health;
    double stunned;
    /* 0 standing to 1 on the ground. */
    double down;
    /* Progress of a blow, 0 to 1. It lands at 0.46. */
    double punch;
    /* Seconds before the next blow. */
    double wait;
    /* Seconds of fear left: a passer-by runs. */
    double panic;
    double reserved[4];
} AusFoeState;
AUS_CHECK(sizeof(AusFoeState) == 96, "AusFoeState layout");

typedef struct AusFoeInput {
    uint32_t size;
    uint32_t version;
    /* Chasing Ilie, who is on foot and up, with a clear line and nobody about to shoot past. */
    uint32_t can_strike;
    int32_t stars;
    double distance;
    /* How far Ilie's feet are above the foe's, m. */
    double lift;
    double reserved[2];
} AusFoeInput;
AUS_CHECK(sizeof(AusFoeInput) == 48, "AusFoeInput layout");

/* Shared by everyone who fights Ilie, so that one commits at a time. */
typedef struct AusBrawlState {
    uint32_t size;
    uint32_t version;
    /* For the pauses between blows. Any number. */
    uint32_t seed;
    uint32_t reserved_flags;
    /* Seconds before anyone may start a blow. aus_brawl_step counts it down. */
    double wait;
    double reserved[3];
} AusBrawlState;
AUS_CHECK(sizeof(AusBrawlState) == 48, "AusBrawlState layout");

/* ---- The night shift ring ---- */

#define AUS_RIVAL_DORU 0u
#define AUS_RIVAL_VERA 1u
#define AUS_RIVAL_ANTON 2u
#define AUS_BOUT_WON 1u
#define AUS_BOUT_LOST 2u
/* Out of the circle for 1.3 s, or AusBoutInput.left. */
#define AUS_BOUT_LEFT 3u
/* Lei for AUS_POCKET_PAY after a win. */
#define AUS_PRIZE_BOUT 125
/* Radius of the circle, m. */
#define AUS_RING_RADIUS 8.6
#define AUS_HINT_NONE 0u
/* Return to the painted circle. */
#define AUS_HINT_RETURN 1u
#define AUS_HINT_ROUND_WON 2u
/* On the canvas. */
#define AUS_HINT_CANVAS 3u
/* Show the number of the round. */
#define AUS_HINT_ROUND 4u
/* Counter now. */
#define AUS_HINT_COUNTER 5u
/* Guard now. */
#define AUS_HINT_GUARD 6u
/* Anton is braced for a heavy blow: quick combo. */
#define AUS_HINT_COMBO 7u
/* Heavy blow to break the guard. */
#define AUS_HINT_BREAK 8u
/* Hold the attack button for a combo. */
#define AUS_HINT_HOLD 9u

typedef struct AusBoutInput {
    uint32_t size;
    uint32_t version;
    /* Nothing between the two, both standing and at the same height within 0.81 m. */
    uint32_t clear;
    /* Ilie got into a car, has stars, or fell: the bout is off. */
    uint32_t left;
    /* Between the two, m. */
    double distance;
    /* Between Ilie's facing and the rival, radians. */
    double angle;
    /* Ilie from the middle of the circle, m. */
    double from_centre;
    double reserved[3];
} AusBoutInput;
AUS_CHECK(sizeof(AusBoutInput) == 64, "AusBoutInput layout");

/* Three rounds. Each step: aus_fight_step with AusFightInput.bout = 1 + live, then
 * aus_bout_land if it gave AUS_EV_CONTACT and the rival is in reach, then aus_bout_step. */
typedef struct AusBoutState {
    uint32_t size;
    uint32_t version;
    /* AUS_RIVAL_* in front of Ilie. */
    uint32_t round;
    /* 0 going on, else AUS_BOUT_*. */
    uint32_t result;
    /* Both may strike. */
    uint32_t live;
    /* The rival's blow: 1 to 3 in the combo, and whether it is heavy. */
    uint32_t combo;
    uint32_t heavy;
    /* Blows the rival started in this round. */
    uint32_t count;
    /* AUS_HINT_* for the HUD. */
    uint32_t hint;
    uint32_t reserved_flags;
    double time;
    /* The rival. */
    double health;
    double health_max;
    double stunned;
    /* Progress of the rival's blow, 0 to 1. It lands at 0.43, a heavy one at 0.52. */
    double punch;
    /* The rival's guard, 0 down to 1 up. It catches blows above 0.5. */
    double guard;
    double swing_time;
    /* 0, or how close the blow is, to 1. Show the guard cue with it. */
    double warning;
    /* Walk the rival at this speed, m/s, this many radians off the line to Ilie, facing him. */
    double walk_speed;
    double walk_turn;
    /* Moments on `time`. */
    double next_attack;
    double open_until;
    double return_at;
    double braced_until;
    double cover_until;
    double ready_at;
    double end_at;
    /* Seconds outside the circle. */
    double outside;
    /* Health Ilie gets back afterwards. */
    double own_health;
    double reserved[6];
} AusBoutState;
AUS_CHECK(sizeof(AusBoutState) == 240, "AusBoutState layout");

/* ---- Money and the bag ---- */

#define AUS_ITEM_BREAD 0u
#define AUS_ITEM_MILK 1u
#define AUS_ITEM_ORANGE 2u
#define AUS_ITEM_OIL 3u
/* Tinned peas. */
#define AUS_ITEM_TINNED 4u
#define AUS_ITEM_CAKE 5u
/* Brifcor. */
#define AUS_ITEM_FIZZ 6u
/* Nechezol. */
#define AUS_ITEM_COFFEE 7u
/* Pomana porcului. Not for sale. */
#define AUS_ITEM_PORK 8u
/* Trusa auto: repairs a car on the spot. */
#define AUS_ITEM_KIT 9u
#define AUS_ITEM_COUNT 10u
/* Outfits, bits of AusPocketState.outfits. Courier, winter coat, beach and trail are his from the start. */
#define AUS_OUTFIT_COURIER 0u
#define AUS_OUTFIT_COJOC 1u
#define AUS_OUTFIT_SALOPETA 2u
#define AUS_OUTFIT_TRENING 3u
#define AUS_OUTFIT_TRIBUNA 4u
#define AUS_OUTFIT_PALTON 5u
#define AUS_OUTFIT_VACANTA 6u
#define AUS_OUTFIT_MUNTE 7u
#define AUS_OUTFIT_COUNT 8u
/* Actions for aus_pocket_act. The engine checks that Ilie stands at the right counter.
 * Money from anywhere else: story pay, jobs, car hire, prizes. arg: lei, negative to spend. */
#define AUS_POCKET_PAY 0u
/* arg: AUS_ITEM_*. Pork is not for sale. */
#define AUS_POCKET_BUY 1u
/* arg: AUS_ITEM_*. Gives AUS_EV_HEAL, and AUS_EV_SPRINT for coffee and Brifcor. Refuse it
 * yourself at full health, except for those two. */
#define AUS_POCKET_EAT 2u
/* Use a repair kit on a damaged car at rest. */
#define AUS_POCKET_REPAIR 3u
/* Ration parcel at the till: 0 bread and milk 9 lei, 1 two loaves and oil 25, 2 bread, milk
 * and oil 26. Once for each paid shift. */
#define AUS_POCKET_RATION 4u
/* Fruit: 0 two oranges 14 lei, 1 one orange 7. Once for each paid shift. */
#define AUS_POCKET_FRUIT 5u
/* Wages. arg: lei from AUS_EV_SHIFT, value: 1 for a perfect shift. Restocks both shops and
 * the empties. The first perfect shift earns the spanner. */
#define AUS_POCKET_WORK 6u
/* Bread, milk and an orange for the neighbours: 42 lei. */
#define AUS_POCKET_BASKET 7u
/* Pick up a blue carrier of empties. arg: 0 to 11. */
#define AUS_POCKET_GLASS 8u
/* Nina's window. arg: 0 a leu for each pair, 1 a loaf for six. */
#define AUS_POCKET_RETURN_GLASS 9u
/* Tehnometal: 54 lei. */
#define AUS_POCKET_SPANNER 10u
/* Tehnometal: 65 lei with four flares, then three more flares for 12. */
#define AUS_POCKET_SIGNAL 11u
/* The first patrol car taken has a signal pistol and four flares. Later ones have a flare
 * if there is none left. */
#define AUS_POCKET_FIND_SIGNAL 12u
/* The signal pistol fired. */
#define AUS_POCKET_FLARE 13u
/* arg: AUS_OUTFIT_*, value: 1 at the Unirea counter, which sells it, 0 at home. */
#define AUS_POCKET_WEAR 14u
/* Unirea: portable radio 96 lei, enamel pot 45. Peas from the pot restore twice as much. */
#define AUS_POCKET_RADIO 15u
#define AUS_POCKET_POT 16u
/* CEC. arg: lei to deposit, negative to withdraw. */
#define AUS_POCKET_SAVE 17u
/* Dad's savings book, in order. arg: 1 found at home, 2 registered at CEC, 3 number found
 * in the paper, 4 the red Dacia 1300 handed over. From 2 on, 200 lei must stay deposited. */
#define AUS_POCKET_PASSBOOK 18u
/* A front page dated right. arg: 0 to 3. 6 lei each. */
#define AUS_POCKET_PAPER 19u
/* A postcard stop. arg: 0 to 7. */
#define AUS_POCKET_VISIT 20u
/* Fotoclub: 10 lei a view, 55 for the last of a series. arg: 0 to 7 city, 12 to 19 travel. */
#define AUS_POCKET_PHOTO 21u
/* Reached a metro station. arg: 0 to 3, value: 1 to buy a ticket for 1 leu. */
#define AUS_POCKET_METRO 22u
/* Lost property on the metro. arg: 0 to 3. One at a time. */
#define AUS_POCKET_FIND_PARCEL 23u
/* Hand it in. arg: station. 23 lei, 63 for the last. */
#define AUS_POCKET_RETURN_PARCEL 24u
/* Dinner in apartment 16. arg: 0 bread and milk, 1 peas, with oil unless there is a pot. */
#define AUS_POCKET_COOK 25u
/* Take it to No. 17: two oranges back. */
#define AUS_POCKET_SHARE 26u
/* Ignat in Satul Nou: two portions of pork. */
#define AUS_POCKET_IGNAT 27u
/* Serve a neighbour. arg: 0 to 2. The third brings one more portion. */
#define AUS_POCKET_SERVE 28u
/* A bus ticket: 1 leu, or free with an empty pocket. */
#define AUS_POCKET_BUS 29u
/* A Sunday delivery with petrol from PECO. arg: 0 Satul Nou, 1 Casa Scinteii, value: lei. */
#define AUS_POCKET_SUNDAY 30u
/* Why the pocket refused. */
#define AUS_NO_MONEY 0
/* Something needed is not in the bag. */
#define AUS_NO_GOODS 1
/* Done, owned or stamped already. */
#define AUS_NO_AGAIN 2
/* Not before an earlier step. */
#define AUS_NO_YET 3
/* No room, or not for sale. */
#define AUS_NO_ROOM 4

/* What Ilie owns in 1989. Plain data: save it as it is, and pass a loaded one to
 * aus_pocket_restore. */
typedef struct AusPocketState {
    uint32_t size;
    uint32_t version;
    /* 75 at the start. */
    int32_t lei;
    /* At CEC. 200 make small hire cars free. */
    int32_t savings;
    /* By AUS_ITEM_*, up to 99 each. */
    uint32_t bag[10];
    /* Empty bottles and jars, and a bit per carrier collected since the last paid shift. */
    uint32_t empties;
    uint32_t collected;
    /* Coupons stamped since the last paid shift. */
    uint32_t ration;
    uint32_t fruit;
    /* Paid shifts, and perfect ones. */
    uint32_t shifts;
    uint32_t perfect_shifts;
    uint32_t spanner;
    uint32_t signal;
    uint32_t flares;
    uint32_t radio;
    uint32_t pot;
    /* Dinner is packed. */
    uint32_t packed;
    uint32_t dinners;
    uint32_t outfits;
    uint32_t wearing;
    /* Bits: front pages 4, postcards 8, city views 8, travel views 8, metro stations 4,
     * parcels returned 4, plates served 3, Sundays 2. */
    uint32_t papers;
    uint32_t visits;
    uint32_t prints;
    uint32_t travel_prints;
    uint32_t metro;
    uint32_t returned;
    uint32_t portions;
    uint32_t sundays;
    /* Parcel in hand, 1 to 4, or 0. */
    uint32_t parcel;
    uint32_t baskets;
    uint32_t ignat;
    /* Steps of Dad's savings book done, 0 to 4. */
    uint32_t passbook;
    uint32_t reserved[31];
} AusPocketState;
AUS_CHECK(sizeof(AusPocketState) == 288, "AusPocketState layout");

/* ---- Queues at the Alimentara ---- */

/* Milk and bread: 8 ahead, 2.48 s each. Fruit: 3 ahead, 2.35 s each. */
#define AUS_LINE_UP_RATION 0u
#define AUS_LINE_UP_FRUIT 1u
#define AUS_QUEUE_IDLE 0u
/* Ilie stands in the line. */
#define AUS_QUEUE_WAITING 1u
/* His bag or bottles hold the place. He may join the other line meanwhile. */
#define AUS_QUEUE_HELD 2u
/* Served. Opens again after a paid shift. */
#define AUS_QUEUE_CLOSED 3u
/* Join at the back, or take the place back from the bag. */
#define AUS_QUEUE_JOIN 0u
/* Leave a bag. */
#define AUS_QUEUE_LEAVE 1u
#define AUS_QUEUE_CANCEL 2u
/* The parcel is paid for. */
#define AUS_QUEUE_SERVED 3u

typedef struct AusQueueState {
    uint32_t size;
    uint32_t version;
    /* AUS_LINE_UP_*. */
    uint32_t line;
    /* AUS_QUEUE_IDLE to _CLOSED. */
    uint32_t status;
    uint32_t ahead;
    uint32_t reserved_flags;
    /* Seconds served of the customer at the till. */
    double time;
    /* Seconds a called bag waits, from 24. */
    double grace;
    double reserved[3];
} AusQueueState;
AUS_CHECK(sizeof(AusQueueState) == 64, "AusQueueState layout");

/* ---- A shift at Uzina 23 August ---- */

#define AUS_WORK_INSPECTION 0u
#define AUS_WORK_PRESS 1u
#define AUS_PART_PASS 0u
#define AUS_PART_RETURN 1u
#define AUS_PART_STAMP 2u
/* Nobody decided in time. */
#define AUS_PART_MISS 3u
#define AUS_SHIFT_PARTS 8u

/* Eight parts. Inspection: pass a part of 62 to 66 mm with four holes, return any other.
 * Press: stamp with the pointer in the band. */
typedef struct AusShiftState {
    uint32_t size;
    uint32_t version;
    /* AUS_WORK_*. */
    uint32_t work;
    /* Paid shifts before this one. It decides the parts and the pace. */
    uint32_t sequence;
    /* Part at the station, 0 to 8. */
    uint32_t index;
    uint32_t passed;
    uint32_t correct;
    uint32_t streak;
    /* Parts decided, not missed. Four earn the base wage. */
    uint32_t decisions;
    /* AUS_PART_* while a part slides away. */
    uint32_t verdict;
    double pace;
    /* Seconds of the slide left, from 0.71. */
    double slide;
    double reserved[2];
} AusShiftState;
AUS_CHECK(sizeof(AusShiftState) == 72, "AusShiftState layout");

typedef struct AusShiftView {
    uint32_t size;
    uint32_t version;
    uint32_t complete;
    uint32_t holes;
    /* mm. */
    double diameter;
    /* Press: pointer, centre and half width of the band, 0 to 1. */
    double pointer;
    double band;
    double band_half;
    /* Seconds left to decide, or -1 for the first part, which waits. */
    double left;
    /* Slide of the part, 0 to 1. */
    double progress;
    /* Wage so far. */
    int32_t base;
    int32_t piecework;
    int32_t bonus;
    int32_t net;
    double reserved[2];
} AusShiftView;
AUS_CHECK(sizeof(AusShiftView) == 96, "AusShiftView layout");

/* ---- Planul cincinal ---- */

#define AUS_JOB_PRESS 0u
#define AUS_JOB_POWER 1u
#define AUS_JOB_VIDEO 2u
#define AUS_JOB_TAXI 3u
#define AUS_JOB_RALLY 4u
#define AUS_JOB_COUNT 5u
#define AUS_KEY_RIGHT 0u
#define AUS_KEY_WRONG 1u
/* The word is complete. */
#define AUS_KEY_LINE 2u
/* Out of time: the word starts again. */
#define AUS_KEY_CENSORED 3u
/* Left the car, or a chase or mission began. */
#define AUS_LOST_CANCELLED 1u
#define AUS_LOST_TIME 2u
#define AUS_LOST_TAPE 3u
/* Arg of aus_jobs_find: a tape 0 to 7, or one of these. */
#define AUS_FOUND_ORANGES 8u
#define AUS_FOUND_SPEED 9u
#define AUS_FOUND_PROTOCOL 10u
#define AUS_FOUND_ANNEX 11u
#define AUS_TAPE_COUNT 8u
/* A gate counts within this distance, m. The taxi bay is 9 m. */
#define AUS_GATE_RADIUS 12.0
#define AUS_TAXI_RADIUS 9.0
/* Passengers get in and out below this speed, m/s. */
#define AUS_TAXI_SPEED 1.8

/* Three censored words on the front page: PAINE, CURENT and LIBERTATE without the accents.
 * The clock of a word starts with its first right letter. */
typedef struct AusPressState {
    uint32_t size;
    uint32_t version;
    /* Word from 0, 3 when done, and letters right so far. */
    uint32_t row;
    uint32_t letters;
    uint32_t strikes;
    uint32_t reserved_flags;
    /* Seconds for this word, and seconds left, 0 while it waits. */
    double limit;
    double left;
    double elapsed;
    double reserved[3];
} AusPressState;
AUS_CHECK(sizeof(AusPressState) == 72, "AusPressState layout");

/* Twelve tiles in rows of four. Current comes in on the left of tile 4 and must leave on the
 * right of tiles 3, 7 and 11. */
typedef struct AusBoardState {
    uint32_t size;
    uint32_t version;
    /* Open sides of each tile: 1 up, 2 right, 4 down, 8 left. */
    uint32_t tiles[12];
    uint32_t selected;
    uint32_t turns;
    /* Bit per tile with current, and per socket: lift, kitchen, television. */
    uint32_t live;
    uint32_t sockets;
    uint32_t done;
    uint32_t reserved_flags;
    double reserved[2];
} AusBoardState;
AUS_CHECK(sizeof(AusBoardState) == 96, "AusBoardState layout");

typedef struct AusRunInput {
    uint32_t size;
    uint32_t version;
    /* In the driver's seat, and no chase, mission or event began. */
    uint32_t ready;
    /* The driver presses the throttle or the brake, or the car does 2 m/s: this starts the clock. */
    uint32_t moving;
    /* Taxi, for one step: everyone for this stop is out or in and the door is shut. At each stop
     * the last passenger leaves first, then the next one gets in. Ask with the horn. */
    uint32_t served;
    int32_t stars;
    /* Car to the current gate, m. */
    double goal;
    double reserved[3];
} AusRunInput;
AUS_CHECK(sizeof(AusRunInput) == 56, "AusRunInput layout");

/* The video, taxi and rally jobs. */
typedef struct AusRunState {
    uint32_t size;
    uint32_t version;
    /* AUS_JOB_*. */
    uint32_t job;
    /* Gate or stop ahead. Video: 3 means lose the Militia. */
    uint32_t index;
    uint32_t started;
    /* 0 going on, 1 finished, else 1 + AUS_LOST_*. */
    uint32_t result;
    double time;
    double limit;
    /* Taxi: lei off the tip for damage. Tip as it stands. */
    double penalty;
    double tips;
    /* Video: percent of the tape that is still good. */
    double tape;
    /* Seconds at each gate passed. */
    double splits[5];
    double reserved[4];
} AusRunState;
AUS_CHECK(sizeof(AusRunState) == 136, "AusRunState layout");

/* The plan's file: survives a new campaign. */
typedef struct AusJobsState {
    uint32_t size;
    uint32_t version;
    /* Bit per AUS_JOB_* done, and per AUS_FOUND_* found. */
    uint32_t done;
    uint32_t found;
    /* Seconds, turns of the switchboard, or lei for the taxi. 0 before the first. */
    double best[5];
    double reserved[3];
} AusJobsState;
AUS_CHECK(sizeof(AusJobsState) == 80, "AusJobsState layout");

/* Where the state's car is in the rally. Unreal axes, m and radians. */
typedef struct AusPace {
    uint32_t size;
    uint32_t version;
    double x;
    double y;
    double yaw;
    double reserved;
} AusPace;
AUS_CHECK(sizeof(AusPace) == 40, "AusPace layout");

/* ---- Duminica pe sosea ---- */

#define AUS_SUNDAY_NONE 0u
/* Phases of AusSundayState. */
#define AUS_SUNDAY_QUEUE 1u
#define AUS_SUNDAY_PUMP 2u
#define AUS_SUNDAY_DRIVE 3u
/* Further steps in AUS_EV_SUNDAY. The plate is for the other Sunday. value: 1 if it is odd. */
#define AUS_SUNDAY_WRONG_DAY 4u
/* Ilie's turn at the pump. value: litres the trip needs. */
#define AUS_SUNDAY_TURN 5u
#define AUS_SUNDAY_FLOW 6u
/* At least five litres. value: litres so far. */
#define AUS_SUNDAY_MINIMUM 7u
/* Off he goes. value: litres in the tank. */
#define AUS_SUNDAY_LEAVE 8u
/* 1.5 L left. */
#define AUS_SUNDAY_LOW 9u
/* No charge for these three: left the car or it broke down, stars, no fuel left. */
#define AUS_SUNDAY_CANCELLED 10u
#define AUS_SUNDAY_INTERRUPTED 11u
#define AUS_SUNDAY_EMPTY 12u
/* Pass value to AUS_POCKET_SUNDAY. */
#define AUS_SUNDAY_DELIVERED 13u
/* Satul Nou, for even plates. */
#define AUS_ROUTE_VILLAGE 0u
/* Casa Scinteii, for odd plates. */
#define AUS_ROUTE_PRESS 1u
/* How close to the parcel's address, m, and how slow, m/s. */
#define AUS_SUNDAY_RADIUS 13.0
#define AUS_SUNDAY_SPEED 2.0

typedef struct AusSundayInput {
    uint32_t size;
    uint32_t version;
    /* In the car that joined the queue, and it still runs. */
    uint32_t driving;
    /* The Dacia from Dad's savings book. */
    uint32_t family;
    int32_t stars;
    uint32_t reserved_flags;
    /* Since the last step, m. */
    double moved;
    double speed;
    /* Sideways angle of the car, radians. */
    double slip;
    /* Engine load, 0 to 1. */
    double load;
    /* 0 to 100. */
    double car_health;
    /* To the address, m. */
    double goal;
    double reserved[2];
} AusSundayInput;
AUS_CHECK(sizeof(AusSundayInput) == 88, "AusSundayInput layout");

/* The queue at PECO, the pump and the delivery. */
typedef struct AusSundayState {
    uint32_t size;
    uint32_t version;
    /* AUS_SUNDAY_NONE, _QUEUE, _PUMP or _DRIVE. */
    uint32_t phase;
    /* AUS_ROUTE_*. */
    uint32_t route;
    uint32_t flowing;
    /* No visible damage since the start, for the bonus. */
    uint32_t clean;
    /* Cars ahead of Ilie. */
    uint32_t ahead;
    uint32_t low;
    /* Seconds since he joined. */
    double age;
    double litres;
    double remaining;
    double metres;
    double car_health;
    double reserved[3];
} AusSundayState;
AUS_CHECK(sizeof(AusSundayState) == 96, "AusSundayState layout");

typedef struct AusSundayBill {
    uint32_t size;
    uint32_t version;
    /* Lei: fee, fuel at 9 a litre, no scratches, Dad's Dacia, and what is left. */
    int32_t fee;
    int32_t fuel;
    int32_t clean;
    int32_t family;
    int32_t net;
    /* Litres the trip needs without hurry. */
    int32_t budget;
} AusSundayBill;
AUS_CHECK(sizeof(AusSundayBill) == 32, "AusSundayBill layout");

/* ---- Night events ---- */

/* Take the Ministry van and lose the patrols. */
#define AUS_EVENT_MOTORCADE 0u
/* Fifteen floating speakers in three banks. */
#define AUS_EVENT_SOUND_CHECK 1u
/* One lap of the ring road through 32 gates. */
#define AUS_EVENT_CIRCUIT 2u
/* Steps in AUS_EV_NIGHT. The clock starts. */
#define AUS_NIGHT_START 0u
/* In the van: AUS_EV_STARS follows with 4. */
#define AUS_NIGHT_SEATED 1u
/* A gate passed or a bank cleared. */
#define AUS_NIGHT_GATE 2u
/* value: seconds. Pay aus_night_prize. */
#define AUS_NIGHT_WON 3u
#define AUS_NIGHT_LOST 4u
/* Walked or drove away before it counted. */
#define AUS_NIGHT_LEFT 5u
#define AUS_CIRCUIT_GATES 32u
/* Metres from a gate, and from the steelworks to get clear. */
#define AUS_CIRCUIT_RADIUS 11.5
#define AUS_MOTORCADE_CLEAR 650.0

typedef struct AusNightInput {
    uint32_t size;
    uint32_t version;
    uint32_t driving;
    /* Motorcade: the car he drives is the van, and the van still runs. */
    uint32_t in_van;
    uint32_t van_runs;
    /* Between street and seat, fallen or knocked down. */
    uint32_t busy;
    int32_t stars;
    /* Sound check: speakers lit in this step. */
    uint32_t hits;
    double speed;
    /* To the van, the stand or the next gate, m. */
    double goal;
    /* From the steelworks, m. */
    double away;
    double reserved[3];
} AusNightInput;
AUS_CHECK(sizeof(AusNightInput) == 80, "AusNightInput layout");

typedef struct AusNightState {
    uint32_t size;
    uint32_t version;
    /* AUS_EVENT_*. */
    uint32_t event;
    /* 0 going on, else AUS_NIGHT_WON, _LOST or _LEFT. */
    uint32_t result;
    /* Motorcade: in the van. Circuit: under way. */
    uint32_t started;
    /* Gate ahead or bank on show, from 0. */
    uint32_t stage;
    /* Speakers lit in this bank, of 3, 5 and 7, and in all. */
    uint32_t lit;
    uint32_t count;
    double time;
    /* Seconds before the next bank rises. */
    double wait;
    double reserved[4];
} AusNightState;
AUS_CHECK(sizeof(AusNightState) == 80, "AusNightState layout");

/* A speaker of the sound check, from the stand, m. It lights when a shot passes within
 * 1.18 m of its middle, 1.35 m for the scatter emitter. Arc jumps to the nearest dark one in
 * the clear within 5.7 m, twice. */
typedef struct AusLamp {
    uint32_t size;
    uint32_t version;
    double right;
    double up;
    double ahead;
} AusLamp;
AUS_CHECK(sizeof(AusLamp) == 32, "AusLamp layout");

/* ---- The mountain rally ---- */

#define AUS_COURSE_DAM 0u
#define AUS_COURSE_TUNNEL 1u
#define AUS_COURSE_HAIRPINS 2u
#define AUS_COURSE_FULL 3u
#define AUS_COURSE_COUNT 4u
#define AUS_MAX_SECTORS 24u
/* Steps in AUS_EV_PASS. The flag drops. */
#define AUS_PASS_GO 0u
/* b: sector from 0. value: hundredths of a second against the best, 0 without one. */
#define AUS_PASS_SPLIT 1u
/* b: AUS_MEDAL_*. value: lei for AUS_POCKET_PAY. */
#define AUS_PASS_FINISH 2u
/* Off the road or 29 m behind his best: turn round. */
#define AUS_PASS_WRONG 3u
#define AUS_MEDAL_BRONZE 1u
#define AUS_MEDAL_SILVER 2u
#define AUS_MEDAL_GOLD 3u
#define AUS_TURN_LEFT (-1)
#define AUS_TURN_STRAIGHT 0
#define AUS_TURN_RIGHT 1
#define AUS_BEND_EASY 0u
#define AUS_BEND_MEDIUM 1u
#define AUS_BEND_TIGHT 2u
#define AUS_BEND_HAIRPIN 3u
/* The dam, the tunnel, a village or the finish. */
#define AUS_BEND_LANDMARK 4u

/* One course of the A.C.R. on the Transfagarasan. `s` is metres along the road centreline from
 * the start of the pass. */
typedef struct AusPassState {
    uint32_t size;
    uint32_t version;
    /* AUS_COURSE_*. */
    uint32_t course;
    uint32_t sectors;
    /* Sectors done. */
    uint32_t done;
    /* On the road and in order. */
    uint32_t valid;
    uint32_t wrong;
    /* AUS_MEDAL_* once finished. */
    uint32_t medal;
    double start;
    double end;
    /* Next time control, m. */
    double next;
    double s;
    /* Furthest point reached in order. */
    double high;
    double countdown;
    double seconds;
    double penalty;
    /* Seconds off the road. */
    double away;
    /* Hundredths at each time control, and those of the best run. Write `best` after
     * aus_pass_begin. Copy `tape` over the record if aus_pass_better says so. */
    uint32_t tape[24];
    uint32_t best[24];
    double reserved[4];
} AusPassState;
AUS_CHECK(sizeof(AusPassState) == 328, "AusPassState layout");

/* What the co-driver says. Say `voice` once for each `number`. */
typedef struct AusPaceNote {
    uint32_t size;
    uint32_t version;
    /* 0 when there is nothing to say. */
    uint32_t present;
    /* Number of the note on the road, 34 for the finish. */
    uint32_t number;
    /* Line to say, 0 to 25, in the order of `paceLines` in the original's src/carpati/notes.ts:
     * passLeftShort, passRightShort, passLeftLong, passRising, passRightCloses, passDam,
     * passRightOpen, passLeftTight, passRightLong, passRightTight, passLeftCloses, passLongOpen,
     * passLeftOpen, passTunnel, passPortal, passSummit, passDownhill, passBrakeLeft,
     * passBrakeRight, passKeepLeft, passKeepRight, passLeftEasy, passRightEasy, passLower,
     * passVillage, passFinish. */
    uint32_t voice;
    /* AUS_TURN_*. */
    int32_t turn;
    /* AUS_BEND_*. */
    uint32_t bend;
    uint32_t reserved_flags;
    double at;
    double distance;
} AusPaceNote;
AUS_CHECK(sizeof(AusPaceNote) == 48, "AusPaceNote layout");

/* ---- Hora tramvaielor ---- */

#define AUS_NOTE_PERFECT 0u
#define AUS_NOTE_GOOD 1u
/* Nobody played it. */
#define AUS_NOTE_MISS 2u
/* The wrong key, or no note near. */
#define AUS_NOTE_WRONG 3u
/* Seconds either side of a note that count, and that are perfect. */
#define AUS_NOTE_WINDOW 0.22
#define AUS_NOTE_PERFECT_WINDOW 0.098
/* Whole tune with the count-in and the last chord, s. Two beats a bar, 120 a minute. */
#define AUS_CONCERT_SECONDS 44.0

typedef struct AusConcertState {
    uint32_t size;
    uint32_t version;
    /* Next note. */
    uint32_t index;
    uint32_t total;
    uint32_t hits;
    uint32_t perfect;
    uint32_t slips;
    uint32_t streak;
    uint32_t best_streak;
    uint32_t finished;
    /* Hits less half of the slips, of all notes, 0 to 100. */
    uint32_t percent;
    /* Lei: 135 for 100, 100 from 85, 60 from 65, 30 from 45. */
    int32_t prize;
    double time;
    double reserved[3];
} AusConcertState;
AUS_CHECK(sizeof(AusConcertState) == 80, "AusConcertState layout");

typedef struct AusNote {
    uint32_t size;
    uint32_t version;
    /* 0 A, 1 S, 2 D, 3 Space. */
    uint32_t lane;
    /* MIDI pitches. */
    uint32_t pitch;
    uint32_t bass;
    uint32_t reserved_flags;
    double time;
} AusNote;
AUS_CHECK(sizeof(AusNote) == 32, "AusNote layout");

/* ---- Beach volleyball ---- */

/* Strokes of a player. A clip is 0 to 1 in `player_phase` and meets the ball at 0.55. */
#define AUS_STROKE_READY 0u
#define AUS_STROKE_SERVE 1u
/* Dana's or Ana's set. */
#define AUS_STROKE_SWING 2u
#define AUS_STROKE_DIG 3u
#define AUS_STROKE_SPIKE 4u
/* Steps in AUS_EV_VOLLEY. The first three are contacts, with the player in b. */
#define AUS_VOLLEY_SERVE 0u
#define AUS_VOLLEY_SET 1u
#define AUS_VOLLEY_SPIKE 2u
/* The ball lands. b: 1 when the point is Ilie's. */
#define AUS_VOLLEY_POINT 3u
/* First to five. b: 1 when Ilie and Dana won. */
#define AUS_VOLLEY_MATCH 4u
/* He pressed well: b is the stroke he will play. value: 0 to 1, perfect above 0.85. */
#define AUS_VOLLEY_READY 5u
/* He pressed too early or too late: press again. */
#define AUS_VOLLEY_WAIT 6u

/* Court axes, m from the middle of the net: x across, y along with Ilie's half above 0, z up.
 * Players: 0 Ilie, 1 Dana, 2 Mircea, 3 Ana. */
typedef struct AusVolleyState {
    uint32_t size;
    uint32_t version;
    uint32_t ours;
    uint32_t theirs;
    /* Player who serves: 0 or 2. */
    uint32_t server;
    /* Waiting for the serve. Ilie serves with aus_volley_tap. */
    uint32_t waiting;
    uint32_t done;
    /* Rallies played, contacts in this one, and points in a row for Ilie. */
    uint32_t rallies;
    uint32_t combo;
    uint32_t streak;
    uint32_t digs;
    uint32_t spikes;
    /* The ball is on its way to `to`, who plays `stroke`. */
    uint32_t flying;
    uint32_t to;
    uint32_t stroke;
    /* 0 when `to` cannot get there in time. */
    uint32_t viable;
    /* His stroke is chosen: 0, or AUS_STROKE_DIG or _SPIKE. */
    uint32_t armed;
    /* 1 while a press counts: the ring is green. */
    uint32_t green;
    uint32_t serving;
    uint32_t attack;
    /* Side he last leant to, -1, 0 or 1. The ball goes there. */
    int32_t aim;
    uint32_t player_stroke[4];
    uint32_t reserved_flags;
    double player_x[4];
    double player_y[4];
    double player_speed[4];
    double player_phase[4];
    /* Height of the jump. */
    double player_jump[4];
    double ball[3];
    /* Where the receiver must stand. */
    double mark_x;
    double mark_y;
    /* Seconds to the contact, and how long before it the ring turns green. */
    double left;
    double window;
    double from[3];
    double goal[3];
    double span;
    double elapsed;
    /* Timing of his press, 0 to 1. */
    double quality;
    /* Seconds until play goes on after a point. */
    double pause;
    double rest;
    double reserved[3];
} AusVolleyState;
AUS_CHECK(sizeof(AusVolleyState) == 432, "AusVolleyState layout");

/* ---- Disco Ring ---- */

/* Before the first beat, for free. Other grades are AUS_NOTE_*. */
#define AUS_NOTE_EARLY 4u
#define AUS_DANCE_STEPS 34u
/* Sixteen bars at 128 beats a minute, s. */
#define AUS_DANCE_SECONDS 30.0

typedef struct AusDanceState {
    uint32_t size;
    uint32_t version;
    uint32_t good;
    uint32_t perfect;
    uint32_t errors;
    uint32_t streak;
    uint32_t best_streak;
    uint32_t finished;
    /* Steps on the beat less half of the errors, of all steps, 0 to 100. 65 earns the stamp. */
    uint32_t percent;
    uint32_t reserved_flags;
    /* Grade of each step: 0 to come, else 1 + AUS_NOTE_*. */
    uint32_t grades[34];
    double time;
    double reserved[3];
} AusDanceState;
AUS_CHECK(sizeof(AusDanceState) == 208, "AusDanceState layout");

/* ---- Swimming and rowing ---- */

#define AUS_SWIM_FREE 0u
/* Six buoys by the beach. */
#define AUS_SWIM_SCHOOL 1u
/* Twelve buoys on the lagoon, by boat. */
#define AUS_SWIM_LAGOON 2u
/* Fourteen buoys round the wreck, by boat. */
#define AUS_SWIM_REGATTA 3u
/* Steps in AUS_EV_SWIM. A buoy rounded, b from 0. */
#define AUS_SWIM_MARK 0u
/* All of them. value: seconds. Pay aus_swim_prize and put him ashore. */
#define AUS_SWIM_FINISH 1u
/* Stroke on time. b: strokes in a row. value: seconds of push. */
#define AUS_SWIM_GOOD 2u
#define AUS_SWIM_EARLY 3u
#define AUS_SWIM_LATE 4u
/* Feet on the sand: walk on. */
#define AUS_SWIM_SHORE 5u
/* Against the floats, the hull or the bank. */
#define AUS_SWIM_EDGE 6u
/* He floats from this depth, m, and stands again below 0.17 m. */
#define AUS_SWIM_DEPTH 0.82

typedef struct AusSwimInput {
    uint32_t size;
    uint32_t version;
    /* Crawl, or strong strokes. */
    uint32_t fast;
    /* Oars in the water. */
    uint32_t brake;
    /* Forward alone also steers to the next buoy. */
    uint32_t guided;
    uint32_t reserved_flags;
    /* Stick, -1 to 1: right, and forward. */
    double right;
    double forward;
    /* Camera and body, radians, and the body's speed, m/s. */
    double view_yaw;
    double yaw;
    double speed;
    /* Water under him, m. */
    double depth;
    /* Room to the nearest edge, m, and the way from it as a unit vector. */
    double room;
    double away_x;
    double away_y;
    /* His place, in the level's metres: Unreal's X and Y divided by 100. */
    double x;
    double y;
    double reserved[3];
} AusSwimInput;
AUS_CHECK(sizeof(AusSwimInput) == 136, "AusSwimInput layout");

typedef struct AusSwimState {
    uint32_t size;
    uint32_t version;
    /* AUS_SWIM_FREE to _REGATTA. */
    uint32_t trial;
    uint32_t boat;
    uint32_t finished;
    uint32_t started;
    /* Next buoy, from 0. */
    uint32_t index;
    uint32_t fast;
    /* Rowing backwards. */
    uint32_t reverse;
    /* Good strokes in a row. */
    uint32_t chain;
    int32_t cycle;
    int32_t struck;
    double time;
    /* Phase of the stroke, 0 to 1. Good presses fall before 0.161 or from 0.89. */
    double phase;
    double effort;
    /* From wading, 0, to swimming, 1. */
    double afloat;
    /* Rudder to the right, -1 to 1. */
    double steer;
    double drive;
    /* Seconds left of the push from a good stroke. */
    double push;
    double warned;
    /* Give the body this heading and velocity. */
    double yaw;
    double velocity_x;
    double velocity_y;
    double reserved[3];
} AusSwimState;
AUS_CHECK(sizeof(AusSwimState) == 160, "AusSwimState layout");

/* ---- Giant chess ---- */

/* Steps in AUS_EV_CHESS. A piece moves. b: from + 64 * to. value: 1 when it is white's. */
#define AUS_CHESS_MOVE 0u
/* Mate. b: the study. */
#define AUS_CHESS_WON 1u
/* This move does not force mate. b: 0 stalemate, 1 no check, 2 the king escapes, 3 another
 * answer. value: that answer as from + 64 * to. The board starts again by itself. */
#define AUS_CHESS_FAILED 2u
/* Nothing there to pick, or out of reach. */
#define AUS_CHESS_REFUSED 3u
#define AUS_CHESS_STUDIES 3u
#define AUS_CHESS_MEN 8u
#define AUS_MAN_NONE 0u
#define AUS_MAN_PAWN 1u
#define AUS_MAN_KNIGHT 2u
#define AUS_MAN_BISHOP 3u
#define AUS_MAN_ROOK 4u
#define AUS_MAN_QUEEN 5u
#define AUS_MAN_KING 6u

/* Squares count from a1, 0, along the rank to h8, 63. */
typedef struct AusChessState {
    uint32_t size;
    uint32_t version;
    uint32_t study;
    /* Moves still allowed. */
    uint32_t left;
    uint32_t won;
    /* The side to move is in check. */
    uint32_t check;
    /* AUS_MAN_*, 1 for white, and the square. */
    uint32_t man[8];
    uint32_t white[8];
    int32_t at[8];
    int32_t cursor;
    /* Square of the piece in hand, or -1. */
    int32_t selected;
    /* The move on show, or -1. The piece slides for 0.41 s from `slide_time`. */
    int32_t slide_from;
    int32_t slide_to;
    uint32_t slide_white;
    uint32_t retry;
    /* Black's answer to come, or -1. */
    int32_t reply_from;
    int32_t reply_to;
    /* The move Dorin suggests, or -1. */
    int32_t hint_from;
    int32_t hint_to;
    double time;
    double slide_time;
    double retry_time;
    double reserved[3];
} AusChessState;
AUS_CHECK(sizeof(AusChessState) == 208, "AusChessState layout");

/* ---- The relay desk at Vidraru ---- */

/* Steps in AUS_EV_RELAY_DESK. b: the lamp pressed. */
#define AUS_DESK_HIT 0u
#define AUS_DESK_MISS 1u
#define AUS_DESK_ROUND 2u
/* Three rounds. b: lei for AUS_POCKET_PAY. */
#define AUS_DESK_DONE 3u
/* Seconds of the cable car between the waterfall and the lake. */
#define AUS_CABLE_SECONDS 46.0
/* Lei for the ticket. Free with the rescue case or on the way back. */
#define AUS_CABLE_FARE 5

typedef struct AusDeskState {
    uint32_t size;
    uint32_t version;
    uint32_t pattern[5];
    uint32_t round;
    /* Lamps to repeat in this round, and how many are right so far. */
    uint32_t length;
    uint32_t pointer;
    uint32_t hits;
    uint32_t strikes;
    /* The desk is showing the pattern: wait. */
    uint32_t calling;
    uint32_t done;
    /* Lamp alight, 0 to 3, or -1. */
    int32_t lamp;
    int32_t pressed;
    int32_t pay;
    uint32_t reserved_flags;
    double time;
    double flash;
    double error;
    double reserved[3];
} AusDeskState;
AUS_CHECK(sizeof(AusDeskState) == 120, "AusDeskState layout");

/* ---- Bears on the Transfagarasan ---- */

#define AUS_BEAR_ROAM 0u
/* Up on its hind legs, for about a second. */
#define AUS_BEAR_WARN 1u
#define AUS_BEAR_CHARGE 2u
#define AUS_BEAR_FLEE 3u
/* Bits of AusBearState.cue, for this step only. */
#define AUS_BEAR_ROARS 1u
#define AUS_BEAR_SNARLS 2u
#define AUS_BEAR_SWIPES 4u
/* The swipe lands. On foot: aus_fight_defend with 16. By car: AUS_BEAR_DENT of its health, or
 * 0.045 for a heavy vehicle, and a push of 0.85 m/s, or 0.12. */
#define AUS_BEAR_HITS 8u
#define AUS_BEAR_BITE 16.0
#define AUS_BEAR_DENT 0.115
/* Awake at once. Wake those nearest within 172 m, but not in sight: 27 m on arrival, 74 m
 * later. Let one rest beyond 214 m. A dead bear's den stays empty for 75 s. */
#define AUS_BEAR_PACK 36u
#define AUS_BEAR_WAKE 172.0
#define AUS_BEAR_REST 214.0

typedef struct AusPackInput {
    uint32_t size;
    uint32_t version;
    /* Ilie may be hunted. Not at a counter, in the cable car, during a rally or a night event,
     * indoors, in the two fenced yards, in the tunnel, in the water, dead or just rescued. */
    uint32_t quarry;
    uint32_t driving;
    double car_speed;
    /* Ilie or the middle of his car, m, and his height above the ground. */
    double x;
    double y;
    double lift;
    double reserved[2];
} AusPackInput;
AUS_CHECK(sizeof(AusPackInput) == 64, "AusPackInput layout");

typedef struct AusPackState {
    uint32_t size;
    uint32_t version;
    /* Bears that warn or charge. */
    uint32_t hunters;
    /* Nonzero once the first warning was given. */
    uint32_t warned;
    double time;
    double next_strike;
    double next_roar;
    double next_snarl;
    double next_display;
    double next_prowl;
    double reserved[2];
} AusPackState;
AUS_CHECK(sizeof(AusPackState) == 80, "AusPackState layout");

/* What the engine sees of one bear. */
typedef struct AusBearInput {
    uint32_t size;
    uint32_t version;
    /* Stunned, knocked down or falling. */
    uint32_t helpless;
    /* 1.8 m ahead it is wet or more than 3.4 m higher or lower. */
    uint32_t blocked;
    double x;
    double y;
    /* Nearest point of the car's body, or Ilie. */
    double target_x;
    double target_y;
    /* 0 to 100. Below 24 it runs, at 0 it is dead. */
    double health;
    double reserved[2];
} AusBearInput;
AUS_CHECK(sizeof(AusBearInput) == 72, "AusBearInput layout");

typedef struct AusBearState {
    uint32_t size;
    uint32_t version;
    /* 0 for an empty place in the pack. */
    uint32_t awake;
    /* AUS_BEAR_ROAM to _FLEE. */
    uint32_t mood;
    /* Its number in the pack, and that of its den. */
    uint32_t slot;
    uint32_t den;
    /* AUS_BEAR_ROARS and others. */
    uint32_t cue;
    uint32_t dead;
    /* At least 21 m from the road, so that it browses beside it. */
    double den_x;
    double den_y;
    double goal_x;
    double goal_y;
    double since;
    double until;
    /* The swipe, 0 to 1. It lands at 0.46. */
    double swipe;
    double next_swipe;
    /* Turn the body to this, and speed it up to the velocity by `accel` m/s2. */
    double yaw;
    double velocity_x;
    double velocity_y;
    double accel;
    double reserved[2];
} AusBearState;
AUS_CHECK(sizeof(AusBearState) == 144, "AusBearState layout");

/* ---- Summer and mountain book ---- */

/* A holiday pass: 62 lei, 28 after a paid shift. It covers the room, the disco and the boats. */
#define AUS_TRIP_PASS 0u
/* The key of room 208 in the sand, then Catalin at the Obelisk: 24 lei. */
#define AUS_TRIP_KEY 1u
#define AUS_TRIP_KEY_BACK 2u
/* Hotel Forum, 12 lei: full health and a minute of sprint. */
#define AUS_TRIP_ROOM 3u
/* Radio Vacanta, 1 leu. */
#define AUS_TRIP_DEDICATION 4u
/* Entry to Disco Ring, 3 lei. */
#define AUS_TRIP_DISCO 5u
/* A dance. arg: percent. The first with 65 pays 32 lei. */
#define AUS_TRIP_DANCE 6u
/* An hour with a boat, 3 lei. */
#define AUS_TRIP_BOAT 7u
/* A swimming or rowing trial. arg: AUS_SWIM_*, value: seconds. 22, 35 or 72 lei the first
 * time, and 15 for the first gold. */
#define AUS_TRIP_TRIAL 8u
/* A chess study solved. arg: 0 to 2. 12 lei the first time. */
#define AUS_TRIP_CHESS 9u
/* The volleyball is won. 45 lei the first time. */
#define AUS_TRIP_VOLLEY 10u
/* All five stamps of the summer: 55 lei, once. */
#define AUS_TRIP_SUMMER 11u
/* Road book at the mountain desks. arg: 0 A.C.R. gate, 1 Vidraru, 2 the chalet or the upper
 * cable station, 3 Salvamont or the lower one, 4 Cartisoara. The fifth stamp pays 55 lei. */
#define AUS_TRIP_STAMP 12u
/* Cable car. arg: 1 up, 0 down. 5 lei, or free with the rescue case or the stamped return. */
#define AUS_TRIP_CABLE 13u
/* The hikers. arg: 1 take the case at Salvamont, 2 give it to Ina, 3 tell Aurel: 72 lei. */
#define AUS_TRIP_RESCUE 14u
/* Leana's cheese. arg: 0 take it, 1 bring it to the chalet: 58 lei. */
#define AUS_TRIP_CHEESE 15u
/* At the chalet. arg: 0 bean soup 7 lei, 42 health, 1 bilberry tea 3 lei, 65 s of sprint. */
#define AUS_TRIP_CHALET 16u
/* The relay desk at Vidraru. arg: AusDeskState.pay. */
#define AUS_TRIP_DESK 17u
/* A postcard to Tanti Anica, 2 lei. arg: 0 to 3. */
#define AUS_TRIP_POSTCARD 18u
/* Her answer at home: a cake. */
#define AUS_TRIP_ANSWER 19u
/* Bread in Cartisoara, 4 lei. It uses the coupon of the Alimentara. */
#define AUS_TRIP_BREAD 20u
/* A stage of the mountain rally. arg: lei from AUS_PASS_FINISH. */
#define AUS_TRIP_RALLY 21u
#define AUS_TRIP_COUNT 22u

typedef struct AusTripState {
    uint32_t size;
    uint32_t version;
    uint32_t pass;
    uint32_t forum;
    /* 1 found, 2 given back. */
    uint32_t key;
    /* Bit for each chess study. */
    uint32_t mates;
    uint32_t volley_wins;
    /* Best dance, percent. */
    uint32_t dance;
    uint32_t summer;
    uint32_t dedications;
    /* Best times in hundredths, by AUS_SWIM_*. The first is unused. */
    uint32_t trials[4];
    /* Stamps of the summer, 0 to 5. */
    uint32_t stamps;
    /* Bit for each mountain desk. */
    uint32_t road_book;
    /* Steps of the rescue done, 0 to 3. */
    uint32_t rescue;
    /* The way down is paid by Salvamont. */
    uint32_t free_return;
    /* The cheese is with Ilie. */
    uint32_t cheese;
    uint32_t deliveries;
    uint32_t crossings;
    uint32_t desks;
    /* 1 + the postcard sent, and whether she answered. */
    uint32_t letter;
    uint32_t answered;
    uint32_t reserved[8];
} AusTripState;
AUS_CHECK(sizeof(AusTripState) == 128, "AusTripState layout");

/* ---- Accidents ---- */

/* What a car ran into, for aus_crash_severity. */
#define AUS_HIT_WALL 0u
#define AUS_HIT_CAR 1u
#define AUS_HIT_PERSON 2u
#define AUS_HIT_BEAR 3u
/* Crates, drums and cones. */
#define AUS_HIT_PROP 4u
/* A lamp post that is already down. */
#define AUS_HIT_FALLEN 5u
/* A sign, a fence or a stall that gives way. It has a `resistance`, 0 to 1. */
#define AUS_HIT_BREAKABLE 6u
/* Health a car loses at severity 1, of 100. */
#define AUS_CRASH_HEALTH 53.0
/* Above this Ilie's crash is an offence: one star more. */
#define AUS_CRASH_OFFENCE 0.46
/* Above this another driver is dazed for twice the severity in seconds, 0.35 to 2.1. */
#define AUS_CRASH_DAZE 0.16
#define AUS_BODY_PASSERBY 0u
#define AUS_BODY_OFFICER 1u
#define AUS_BODY_ILIE 2u
#define AUS_BODY_BEAR 3u

/* A car touches somebody on foot. Level axes, m and radians. */
typedef struct AusKnockInput {
    uint32_t size;
    uint32_t version;
    /* AUS_BODY_*. */
    uint32_t body;
    /* Already falling. */
    uint32_t falling;
    /* Speed at which they meet along the contact, m/s. */
    double closing;
    double car_x;
    double car_y;
    double car_yaw;
    double car_velocity_x;
    double car_velocity_y;
    /* The contact, and which way the person looked. */
    double hit_x;
    double hit_y;
    double yaw;
    double reserved;
} AusKnockInput;
AUS_CHECK(sizeof(AusKnockInput) == 96, "AusKnockInput layout");

typedef struct AusKnock {
    uint32_t size;
    uint32_t version;
    /* 0 for a touch without effect. */
    uint32_t hurt;
    /* Off the feet. Else a stumble. */
    uint32_t falls;
    /* Health lost, of 100. For Ilie: aus_fight_hurt. */
    double damage;
    /* Seconds without control, and seconds on the ground. */
    double stunned;
    double down;
    /* The fall: speed up, level velocity to add, and turn. Gravity 19 m/s2 suits it. */
    double up;
    double push_x;
    double push_y;
    /* The body turns to this and spins on, rad/s, over this shoulder: 1 or -1. */
    double yaw;
    double spin;
    double side;
    double reserved;
} AusKnock;
AUS_CHECK(sizeof(AusKnock) == 96, "AusKnock layout");

/* ---- Errands in Bucharest ---- */

/* Papers from the two counters. */
#define AUS_PAPER_TICKET 0u
#define AUS_PAPER_INVOICE 1u
#define AUS_PAPER_CERTIFICATE 2u
#define AUS_PAPER_DUPLICATE 3u
/* The wrong counter first: a receipt for bananas. */
#define AUS_PAPER_BANANAS 4u
/* Steps in AUS_EV_MIDNIGHT. */
#define AUS_MIDNIGHT_START 0u
#define AUS_MIDNIGHT_GATE 1u
#define AUS_MIDNIGHT_FINISH 2u
/* A finish in the best time so far: save it. */
#define AUS_MIDNIGHT_BEST 3u
#define AUS_MIDNIGHT_LEFT 4u
/* The first gate is also the last. */
#define AUS_MIDNIGHT_GATES 7u

/* What the other ledgers do not hold. Save it. */
typedef struct AusCityState {
    uint32_t size;
    uint32_t version;
    /* Papers in order, 0 to 3. The certificate halves the time of repairs. */
    uint32_t file;
    /* The evening signal was found on the television at home: channel 7. */
    uint32_t tuned;
    /* Best concert on the tambal, percent. */
    uint32_t concert;
    /* Five-star pursuits from the Garage that he escaped. */
    uint32_t escapes;
    /* Best time on each course of the mountain rally, hundredths. 0 before the first. */
    uint32_t courses[4];
    /* Next gate of the midnight circuit, or -1. */
    int32_t gate;
    uint32_t reserved_flags;
    double seconds;
    /* Best circuit, s. 0 before the first. */
    double best;
    /* Repair by the road, 0 to 1. */
    double repair;
    double reserved[5];
} AusCityState;
AUS_CHECK(sizeof(AusCityState) == 112, "AusCityState layout");

typedef struct AusCityInput {
    uint32_t size;
    uint32_t version;
    uint32_t driving;
    /* T is held, beside or in a damaged car that stands below 1.25 m/s. */
    uint32_t repairing;
    uint32_t spanner;
    uint32_t reserved_flags;
    /* Ilie or his car, m. */
    double x;
    double y;
    double reserved[2];
} AusCityInput;
AUS_CHECK(sizeof(AusCityInput) == 56, "AusCityInput layout");

/* ---- Metro ---- */

/* Between two stations, m, and seconds from one departure to the next. */
#define AUS_TRAIN_SPAN 360.0
#define AUS_TRAIN_CYCLE 36.0

typedef struct AusTrainState {
    uint32_t size;
    uint32_t version;
    /* 1 towards Pipera, -1 towards the depot. */
    int32_t direction;
    /* The doors let people through. */
    uint32_t boarding;
    /* Seconds since it arrived. It leaves at 18. */
    double phase;
    /* 0 closed, 1 open. */
    double doors;
    /* From the station it left, m. */
    double metres;
    double speed;
    /* Seconds until people can board. */
    double wait;
    double reserved[2];
} AusTrainState;
AUS_CHECK(sizeof(AusTrainState) == 72, "AusTrainState layout");

/* ---- Achievements ---- */

/* Story. Read Mara's bill outside the Ministry. */
#define AUS_MERIT_SHIFT 0u
/* The stolen meter is through the cordon. */
#define AUS_MERIT_BACKUP 1u
/* The Party pool on state television. */
#define AUS_MERIT_BROADCAST 2u
/* The hot water is diverted. */
#define AUS_MERIT_HOUSE 3u
/* Combat. The finisher of a three-hit combo. AUS_FEAT_COMBO. */
#define AUS_MERIT_COMBO 4u
/* A strike deflected in time. AUS_FEAT_PARRY. */
#define AUS_MERIT_PARRY 5u
/* A hit with each of the three emitters. AUS_FEAT_PULSE and others. */
#define AUS_MERIT_SPECTRUM 6u
/* All three rounds at Luna Park. AUS_FEAT_CONTENDER. */
#define AUS_MERIT_CONTENDER 7u
/* Vehicles. The wheel taken from a civilian. AUS_FEAT_TAKEOVER. */
#define AUS_MERIT_TAKEOVER 8u
/* A patrol car or van taken. AUS_FEAT_PATROL. */
#define AUS_MERIT_PATROL 9u
/* 160 km/h. */
#define AUS_MERIT_REDLINE 10u
/* A five-star Garage pursuit escaped. */
#define AUS_MERIT_GETAWAY 11u
/* City life. The certificate of existence, 3 papers. */
#define AUS_MERIT_PAPER 12u
/* Six relays. */
#define AUS_MERIT_RELAYS 13u
/* Eight video tapes. */
#define AUS_MERIT_TAPES 14u
/* Five street jobs. */
#define AUS_MERIT_JOBS 15u
/* Routes. Four stops on the outer ring. */
#define AUS_MERIT_JOURNEY 16u
/* The midnight circuit. */
#define AUS_MERIT_MIDNIGHT 17u
/* The state rally record, 57 s, beaten. */
#define AUS_MERIT_RALLY 18u
/* The outer circuit. AUS_FEAT_CIRCUIT. */
#define AUS_MERIT_CIRCUIT 19u
/* Bucharest in 1989. A ration parcel after waiting in line. */
#define AUS_MERIT_PROVISIONS 20u
/* Eight parts right in one shift. */
#define AUS_MERIT_NORM 21u
/* Four newspapers dated. */
#define AUS_MERIT_CALENDAR 22u
/* Three neighbours served at the Ignat meal. */
#define AUS_MERIT_FEAST 23u
/* Free time. The evening signal on the television. */
#define AUS_MERIT_TUNING 24u
/* A plate for the neighbour at No. 17. */
#define AUS_MERIT_SUPPER 25u
/* 45 percent on the tambal. */
#define AUS_MERIT_FESTIVAL 26u
/* Eight landmark postcards. */
#define AUS_MERIT_ALBUM 27u
/* Memories. Four metro stations. */
#define AUS_MERIT_SUBWAY 28u
/* Four owners with their lost property. */
#define AUS_MERIT_PROPERTY 29u
/* Eight landmarks photographed. */
#define AUS_MERIT_PRINTS 30u
/* The red Dacia from the savings draw. */
#define AUS_MERIT_PRIZE 31u
/* Seaside. The hotel key returned. */
#define AUS_MERIT_FORUM_KEY 32u
/* The volleyball match. */
#define AUS_MERIT_DOUBLES 33u
/* Three chess problems. */
#define AUS_MERIT_CHECKMATE 34u
/* 65 percent at the Disco Ring. */
#define AUS_MERIT_RING_DANCE 35u
/* On the water. The swimming school. */
#define AUS_MERIT_SWIM_TIME 36u
/* The lake slalom. */
#define AUS_MERIT_LAKE_TIME 37u
/* The sea regatta. */
#define AUS_MERIT_SEA_TIME 38u
/* Three gold times on the water. */
#define AUS_MERIT_TRIPLE_GOLD 39u
/* Fagaras mountains. The cable car. */
#define AUS_MERIT_CABLE 40u
/* The relay desk at Vidraru. */
#define AUS_MERIT_CIRCUIT_BOARD 41u
/* The hikers rescued. */
#define AUS_MERIT_SAVED 42u
/* Five stamps in the road book. */
#define AUS_MERIT_MOUNTAIN_BOOK 43u
/* Transfagarasan. A delivery to the chalet. */
#define AUS_MERIT_CHEESE 44u
/* A timed mountain stage. */
#define AUS_MERIT_STAGE_DRIVER 45u
/* The full mountain rally. */
#define AUS_MERIT_PASS_DRIVER 46u
/* Gold on all four courses. */
#define AUS_MERIT_RACE_GOLD 47u
#define AUS_MERIT_COUNT 48u
/* Feats only the engine sees at the moment they happen, for aus_merit_feat. */
#define AUS_FEAT_COMBO 0u
#define AUS_FEAT_PARRY 1u
#define AUS_FEAT_CONTENDER 2u
#define AUS_FEAT_TAKEOVER 3u
#define AUS_FEAT_PATROL 4u
#define AUS_FEAT_CIRCUIT 5u
#define AUS_FEAT_PROVISIONS 6u
#define AUS_FEAT_NORM 7u
#define AUS_FEAT_PULSE 8u
#define AUS_FEAT_SCATTER 9u
#define AUS_FEAT_ARC 10u
#define AUS_FEAT_COUNT 11u

/* One ledger for all games on this machine. A new story never takes anything away. */
typedef struct AusMeritState {
    uint32_t size;
    uint32_t version;
    /* Earned so far, and 1 + the last one. */
    uint32_t count;
    uint32_t last;
    /* Progress. aus_merit_progress counts it. */
    uint32_t marks[48];
    double reserved[2];
} AusMeritState;
AUS_CHECK(sizeof(AusMeritState) == 224, "AusMeritState layout");

typedef struct AusMeritInput {
    uint32_t size;
    uint32_t version;
    /* 0 for a Garage run, which starts in the middle of the story. */
    uint32_t campaign;
    uint32_t driving;
    /* m/s, and his place, m. */
    double speed;
    double x;
    double y;
    double reserved;
} AusMeritInput;
AUS_CHECK(sizeof(AusMeritInput) == 48, "AusMeritInput layout");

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
/* Relax the arrest pressure by `amount`, as a parry, a dodge or a hit on an officer does. */
int32_t aus_pursuit_ease(AusPursuitState *state, double amount);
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

/* ---- Fighting on foot ---- */

/* Full health, hands empty, everything charged. */
int32_t aus_fight_init(AusFightState *state);
int32_t aus_fight_input_init(AusFightInput *input);
/* Hands, guard, dodge, charges and health for one step of 1 / AUS_RULES_HZ. Keep stepping
 * with enabled 0 while driving or in a panel: health returns and emitters recharge. */
int32_t aus_fight_step(AusFightState *state, const AusFightInput *input, AusEvents *events, double dt);
int32_t aus_fight_view(const AusFightState *state, const AusFightInput *input, AusFightView *view);
/* Answer to AUS_EV_CONTACT with someone or something in reach. Pass the blow to
 * aus_foe_hit. Do not call it when the blow meets air. In the ring use aus_bout_land. */
int32_t aus_fight_land(AusFightState *state, uint32_t target, AusBlow *blow);
/* Answer to AUS_EV_FIRE for each target hit. `part`: Scatter front 0 to 2, Arc jump 0 to 2,
 * 1 for an arrow from a full draw. `gap`: metres from the burst of a flare, else 0. */
int32_t aus_fight_shot(uint32_t slot, uint32_t part, uint32_t target, double gap, AusBlow *blow);
/* Someone's blow reaches Ilie. `angle` is between his facing and the attacker, radians.
 * Gives AUS_EV_BLOCK, _PARRY, _EVADED or _HURT. */
int32_t aus_fight_defend(AusFightState *state, double loss, double angle, AusEvents *events);
/* Harm a guard cannot stop. Only a shot can be dodged: pass 1. For a car, a fall or fire pass 0. */
int32_t aus_fight_hurt(AusFightState *state, double loss, uint32_t can_dodge, AusEvents *events);
/* Food, a doctor or a new day. */
int32_t aus_fight_heal(AusFightState *state, double amount);

/* ---- Everyone else in a fight ---- */

/* Someone or something of AUS_TARGET_* at full health. */
int32_t aus_foe_init(uint32_t kind, AusFoeState *state);
int32_t aus_foe_input_init(AusFoeInput *input);
int32_t aus_brawl_init(uint32_t seed, AusBrawlState *brawl);
/* Once per step, before the foes. */
int32_t aus_brawl_step(AusBrawlState *brawl, double dt);
int32_t aus_foe_step(AusFoeState *state, const AusFoeInput *input, AusBrawlState *brawl, AusEvents *events, double dt);
/* Take a blow. `secondary` 1 for the others in the arc of a sweep. */
int32_t aus_foe_hit(AusFoeState *state, const AusBlow *blow, uint32_t secondary, AusEvents *events);
/* Ilie turned the blow aside: 1.06 s open. Push the attacker away at 1.54 m/s. */
int32_t aus_foe_parried(AusFoeState *state);

/* ---- The night shift ring ---- */

/* Round one. Ilie boxes at full health and gets his own back when it ends. */
int32_t aus_bout_begin(AusBoutState *state, AusFightState *fight, AusEvents *events);
int32_t aus_bout_input_init(AusBoutInput *input);
/* Answer to AUS_EV_CONTACT with the rival in reach. The rival's health is in `state`: take
 * only the push from `blow`. All zero if the rival caught it. */
int32_t aus_bout_land(AusBoutState *state, AusFightState *fight, AusBlow *blow, AusEvents *events);
/* The rival thinks, strikes and covers. Blows at Ilie go through his guard and dodge here:
 * expect the events of aus_fight_defend, and do not call it yourself. */
int32_t aus_bout_step(AusBoutState *state, AusFightState *fight, const AusBoutInput *input, AusEvents *events, double dt);

/* ---- Money, the queue and the factory ---- */

/* 75 lei and an empty bag. */
int32_t aus_pocket_init(AusPocketState *state);
/* Do one AUS_POCKET_*. The whole deal happens or none of it: the answer is AUS_EV_RECEIPT
 * or AUS_EV_REFUSED. `arg` and `value` are described with each action. */
int32_t aus_pocket_act(AusPocketState *state, uint32_t action, int32_t arg, double value, AusEvents *events);
/* Lei an action would cost now, for a price tag. 0 if it is free, paid or impossible. */
int32_t aus_pocket_price(const AusPocketState *state, uint32_t action, int32_t arg);
/* Call on a loaded pocket. Damaged fields go back to their start, the others stay. */
int32_t aus_pocket_restore(AusPocketState *state);
/* One line, AUS_LINE_UP_*. Both can run at once. */
int32_t aus_queue_init(uint32_t line, AusQueueState *state);
/* AUS_QUEUE_JOIN to _SERVED. `stamped` is the coupon in the pocket, AusPocketState.ration or
 * fruit: a stamped coupon cannot join. */
int32_t aus_queue_act(AusQueueState *state, uint32_t action, uint32_t stamped, AusEvents *events);
/* `away` 1 gives up the place: wanted, driving, fallen, or more than 80 m from the shop. */
int32_t aus_queue_step(AusQueueState *state, uint32_t stamped, uint32_t away, AusEvents *events, double dt);
/* Clock in. `sequence` is AusPocketState.shifts. */
int32_t aus_shift_begin(uint32_t work, uint32_t sequence, AusShiftState *state);
/* Judge the part at the station: AUS_PART_PASS or _RETURN at inspection, _STAMP at the press.
 * Ignored while a part slides. */
int32_t aus_shift_decide(AusShiftState *state, uint32_t verdict, AusEvents *events);
/* Only while the panel is open and the game runs: a pause costs no part. */
int32_t aus_shift_step(AusShiftState *state, AusEvents *events, double dt);
int32_t aus_shift_view(const AusShiftState *state, AusShiftView *view);

/* ---- Planul cincinal ---- */

int32_t aus_press_init(AusPressState *state);
/* A letter key, as ASCII from 65 for A. Anything else is ignored. */
int32_t aus_press_type(AusPressState *state, uint32_t letter, AusEvents *events);
int32_t aus_press_step(AusPressState *state, AusEvents *events, double dt);
/* `replay` is 1 when the job is done already: a harder board. */
int32_t aus_board_init(uint32_t replay, AusBoardState *state);
/* Turn a tile a quarter clockwise. -1 turns the selected one. */
int32_t aus_board_turn(AusBoardState *state, int32_t tile, AusEvents *events);
/* Move the selection by columns and rows. It wraps. */
int32_t aus_board_move(AusBoardState *state, int32_t columns, int32_t rows);
/* The video, taxi or rally job. The clock waits for the first press of a pedal. */
int32_t aus_run_begin(uint32_t job, AusRunState *state);
int32_t aus_run_input_init(AusRunInput *input);
int32_t aus_run_step(AusRunState *state, const AusRunInput *input, AusEvents *events, double dt);
/* The car lost this much of its 100 points. */
int32_t aus_run_damage(AusRunState *state, double loss);
/* Seconds of the state's car at rally gate 0 to 4, or -1. */
double aus_job_split(uint32_t gate);
/* The state's car at this moment of the rally, until 58.8 s. It is a ghost: no collision. */
int32_t aus_job_pace(double time, AusPace *pace);
int32_t aus_jobs_init(AusJobsState *state);
/* Answer to AUS_EV_JOB: pay and record. */
int32_t aus_jobs_file(AusJobsState *state, uint32_t job, double score, AusEvents *events);
/* A lost tape, 0 to 7, or a secret, AUS_FOUND_*. */
int32_t aus_jobs_find(AusJobsState *state, uint32_t what, AusEvents *events);
/* Call on a loaded file. */
int32_t aus_jobs_restore(AusJobsState *state);

/* ---- Duminica pe sosea ---- */

/* Join the queue. `odd` is 1 for an odd last digit on the plate. The wrong Sunday gives
 * AUS_SUNDAY_WRONG_DAY and an idle state. */
int32_t aus_sunday_begin(uint32_t route, uint32_t odd, double car_health, AusSundayState *state, AusEvents *events);
int32_t aus_sunday_input_init(AusSundayInput *input);
/* E: next place in the line, start or stop the pump, hand over the parcel. */
int32_t aus_sunday_act(AusSundayState *state, const AusSundayInput *input, AusEvents *events);
int32_t aus_sunday_step(AusSundayState *state, const AusSundayInput *input, AusEvents *events, double dt);
int32_t aus_sunday_bill(const AusSundayState *state, uint32_t family, AusSundayBill *bill);
/* Where the cars in the line stand after `age` seconds, m past the end of the line. `place`:
 * 0 to 2 the cars ahead, which drive off after the pump at 18, and 3 for Ilie. */
double aus_sunday_lane(uint32_t place, double age);
/* Call on a loaded trip. An impossible one becomes idle, without a charge. */
int32_t aus_sunday_restore(AusSundayState *state);
/* Lei for a day with one of the old cars, by style: Dacia 1100, Estafette, Aro 10, Maluch and
 * the Papuc at PECO. -1 for a car that is not for hire. */
int32_t aus_hire_price(int32_t style, int32_t savings);

/* ---- Night events ---- */

/* AUS_EVENT_*. The ring has its own rules: aus_bout_begin. */
int32_t aus_night_begin(uint32_t event, AusNightState *state);
int32_t aus_night_input_init(AusNightInput *input);
int32_t aus_night_step(AusNightState *state, const AusNightInput *input, AusEvents *events, double dt);
/* Lei for winning, each time. */
int32_t aus_night_prize(uint32_t event);
/* Speaker `index` of bank `stage` at AusNightState.time. */
int32_t aus_night_lamp(uint32_t stage, uint32_t index, double time, AusLamp *lamp);

/* ---- The mountain rally ---- */

/* The car stands at `start`, 3.18 m right of the centreline, for the 3.25 s countdown. */
int32_t aus_pass_begin(uint32_t course, AusPassState *state);
/* `s` and `off`: the nearest point on the centreline, metres along it and away from it. Hold
 * the car while countdown is above 0. */
int32_t aus_pass_step(AusPassState *state, double s, double off, AusEvents *events, double dt);
/* Back on the road for five seconds: put the car at the new `s`, 3.18 m right of the centreline. */
int32_t aus_pass_reset(AusPassState *state);
/* 1 if a finished run beats `best`: keep its `tape`. */
int32_t aus_pass_better(const AusPassState *state);
int32_t aus_pass_note(const AusPassState *state, double speed, AusPaceNote *note);

/* ---- Hora tramvaielor ---- */

int32_t aus_concert_init(AusConcertState *state);
/* Note `index` of the tune, for the strip on screen. */
int32_t aus_concert_note(uint32_t index, AusNote *note);
/* A key goes down. Read `time` from the music that is playing at that moment, so a slow frame
 * cannot make a good note late. */
int32_t aus_concert_tap(AusConcertState *state, uint32_t lane, double time, AusEvents *events);
/* Every frame, with the time of the music. It never runs backwards. */
int32_t aus_concert_step(AusConcertState *state, double time, AusEvents *events);

/* ---- Beach volleyball ---- */

int32_t aus_volley_init(AusVolleyState *state);
/* He presses: serve, or play the ball that comes to him. `spike` counts on Dana's set. */
int32_t aus_volley_tap(AusVolleyState *state, uint32_t spike, AusEvents *events);
/* `across` and `forward`: his stick, -1 to 1. Without it he runs to the ball by himself. */
int32_t aus_volley_step(AusVolleyState *state, double across, double forward, AusEvents *events, double dt);

/* ---- Disco Ring ---- */

int32_t aus_dance_init(AusDanceState *state);
/* Step `index`, 0 to 33. Lanes: left, up, down, right. No pitch. */
int32_t aus_dance_note(uint32_t index, AusNote *note);
/* A key goes down. Call aus_dance_step with the time of the music first. */
int32_t aus_dance_tap(AusDanceState *state, uint32_t lane, AusEvents *events);
/* Every frame, with the time of the music. It never runs backwards. */
int32_t aus_dance_step(AusDanceState *state, double time, AusEvents *events);

/* ---- Swimming and rowing ---- */

/* `boat` is 1 to row. The school is swum and the other two trials are rowed. `speed`: his pace
 * when he walks into the water. */
int32_t aus_swim_begin(uint32_t trial, uint32_t boat, double speed, AusSwimState *state);
int32_t aus_swim_input_init(AusSwimInput *input);
/* Buoy `index` of a trial, in the level's metres. The index after the last is where he starts,
 * and `yaw` the way he faces there. */
int32_t aus_swim_buoy(uint32_t trial, uint32_t index, AusPace *place);
int32_t aus_swim_step(AusSwimState *state, const AusSwimInput *input, AusEvents *events, double dt);
/* J, in time with the stroke. */
int32_t aus_swim_stroke(AusSwimState *state, AusEvents *events);

/* ---- Giant chess ---- */

/* `study`: 0 mate in one with the rook, 1 with the knight's help, 2 mate in two. */
int32_t aus_chess_begin(uint32_t study, AusChessState *state);
/* Move the cursor by files and ranks. It wraps. */
int32_t aus_chess_walk(AusChessState *state, int32_t files, int32_t ranks);
/* Pick a white piece, or put the one in hand on this square. -1 is the cursor's square. */
int32_t aus_chess_select(AusChessState *state, int32_t square, AusEvents *events);
/* Show a move that wins. */
int32_t aus_chess_assist(AusChessState *state);
int32_t aus_chess_step(AusChessState *state, AusEvents *events, double dt);
/* Squares the piece in hand can go to. Bit 0 is a1. 0 without a piece. */
uint64_t aus_chess_moves(const AusChessState *state);

/* ---- The relay desk at Vidraru ---- */

/* `series`: AusTripState.desks. The same number gives the same pattern. */
int32_t aus_desk_begin(uint32_t series, AusDeskState *state);
/* One of the four lamps, 0 to 3. Ignored while the desk calls. */
int32_t aus_desk_press(AusDeskState *state, uint32_t lamp, AusEvents *events);
/* Show the pattern again. It costs nothing. */
int32_t aus_desk_replay(AusDeskState *state);
int32_t aus_desk_step(AusDeskState *state, double dt);

/* ---- Bears on the Transfagarasan ---- */

int32_t aus_pack_init(AusPackState *pack);
int32_t aus_pack_input_init(AusPackInput *input);
int32_t aus_bear_input_init(AusBearInput *input);
/* A bear wakes at its den. `slot`: its place in the pack. `den`: a number that stays with the den,
 * so that a returning bear behaves the same. */
int32_t aus_bear_wake(const AusPackState *pack, uint32_t slot, uint32_t den, double x, double y, AusBearState *bear);
/* Step the whole pack. `senses` and `bears` go in pairs, up to 36. All zeros is an empty
 * place. After a trap the bears may be half stepped. */
int32_t aus_pack_step(AusPackState *pack, const AusPackInput *input, const AusBearInput *senses, size_t senses_len, AusBearState *bears, size_t bears_len, double dt);
/* Light or a hard blow sends it back to its den: 11 s after a flare. */
int32_t aus_bear_scare(const AusPackState *pack, AusBearState *bear, double seconds);
/* Pain gives a bear away. It turns on whoever caused it. */
int32_t aus_bear_provoke(const AusPackState *pack, AusBearState *bear);
/* Salvamont got him out: every bear runs for nine seconds. */
int32_t aus_pack_rescue(const AusPackState *pack, AusBearState *bears, size_t bears_len);

/* ---- Summer and mountain book ---- */

int32_t aus_trip_init(AusTripState *trip);
/* AUS_TRIP_*. Changes the book and the pocket together, or neither: then AUS_EV_REFUSED says why.
 * The engine checks that Ilie stands at the right desk. */
int32_t aus_trip_act(AusTripState *trip, AusPocketState *pocket, uint32_t action, int32_t arg, double value, AusEvents *events);
/* Call on a loaded book. Damaged fields go back to their start, the others stay. */
int32_t aus_trip_restore(AusTripState *trip);

/* ---- Accidents ---- */

/* How badly a car is hit, 0 to 1.14. `closing`: m/s along the contact, nothing below 2.8. The masses
 * count for AUS_HIT_CAR and `resistance` for AUS_HIT_BREAKABLE. `heavy` is 1 for lorries. */
double aus_crash_severity(uint32_t hit, double closing, double own_mass, double other_mass, double resistance, uint32_t heavy);
int32_t aus_knock_input_init(AusKnockInput *input);
/* A car runs into somebody on foot. */
int32_t aus_knock_down(const AusKnockInput *input, AusKnock *knock);

/* ---- Errands in Bucharest ---- */

int32_t aus_city_init(AusCityState *state);
int32_t aus_city_input_init(AusCityInput *input);
/* At a counter: `window` is 0 for the office and 1 for the cashier. See AUS_EV_PAPER. */
int32_t aus_city_window(AusCityState *state, uint32_t window, AusEvents *events);
/* Gate of the midnight circuit, and the way to the next one. */
int32_t aus_midnight_gate(uint32_t index, AusPace *place);
/* E in a car within 10 m of the first gate. */
int32_t aus_city_race(AusCityState *state, const AusCityInput *input, AusEvents *events);
/* Repairs and the circuit. */
int32_t aus_city_step(AusCityState *state, const AusCityInput *input, AusEvents *events, double dt);
/* File a mountain rally time from aus_pass_step. 1 when it is his best, else 0. */
int32_t aus_city_course(AusCityState *state, uint32_t course_id, double seconds);
/* Call on a loaded state. A circuit is not resumed. */
int32_t aus_city_restore(AusCityState *state);

/* ---- Metro ---- */

/* `first`: the train that arrives in 3 s when he comes down the stairs. The other takes 11 s. */
int32_t aus_train_init(int32_t direction, uint32_t first, AusTrainState *train);
/* `dt` may be up to a whole cycle, to skip the wait: pass `wait` - 1.6. */
int32_t aus_train_step(AusTrainState *train, AusEvents *events, double dt);

/* ---- The sea ---- */

/* Height of the swell, m, at a place in the level's metres. `depth` of the water, `time` in s. */
double aus_sea_swell(double x, double y, double depth, double time);

/* ---- Achievements ---- */

int32_t aus_merit_init(AusMeritState *state);
int32_t aus_merit_input_init(AusMeritInput *input);
/* AUS_FEAT_*, at the moment it happens. */
int32_t aus_merit_feat(AusMeritState *state, uint32_t feat, AusEvents *events);
/* Everything the other ledgers can tell. A few times a second is enough. After loading an older
 * game call it once and ignore the events: nothing is announced twice. */
int32_t aus_merit_observe(AusMeritState *state, const AusStoryState *story, const AusPocketState *pocket, const AusJobsState *jobs, const AusTripState *trip, const AusCityState *city, const AusMeritInput *input, AusEvents *events);
/* How far along: 0 to aus_merit_target. 0 for an unknown one. */
uint32_t aus_merit_progress(const AusMeritState *state, uint32_t merit);
uint32_t aus_merit_target(uint32_t merit);
/* Call on a loaded ledger. Damaged entries start again, the others stay. */
int32_t aus_merit_restore(AusMeritState *state);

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
