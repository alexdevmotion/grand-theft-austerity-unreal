/* The driving model, on the reference chassis. */
#include "car.h"
#include <time.h>

#define SCARA_B 0
static const int unknown = 99;

/* Metres to stop from a speed with the pedal on the floor. */
static double braking(int style, double from, uint32_t surface, double water, double abs) {
  Car c = car(style);
  c.r.surface = surface;
  c.r.water = water;
  drive(&c, 1);
  rolling(&c, from, 6);
  double start = c.r.distance;
  c.u.brake = 1;
  c.u.aid_brake = abs;
  while (c.r.velocity_x > 0.1 && c.t < 90) step(&c);
  CHECK(c.t < 90);
  return c.r.distance - start;
}

static double seconds_to(int style, double target) {
  Car c = car(style);
  drive(&c, 1);
  c.u.throttle = 1;
  double start = c.t;
  while (kmh(&c) < target && c.t < 90) step(&c);
  return c.t - start;
}

static void data(void) {
  AusVehicleParams p;
  aus_vehicle_params_init(&p);
  CHECK(aus_fleet_load((const uint8_t *)fleet, fleet_size, unknown, &p) == AUS_ERR_NOT_FOUND);
  CHECK(aus_fleet_load((const uint8_t *)fleet, fleet_size / 2, unknown, &p) == AUS_ERR_PARSE);
  CHECK(aus_fleet_load((const uint8_t *)"{}", 2, 0, &p) == AUS_ERR_PARSE);
  CHECK(p.mass == 0);

  int found = 0;
  for (int style = 0; style < 32; style++) {
    aus_vehicle_params_init(&p);
    int32_t result = aus_fleet_load((const uint8_t *)fleet, fleet_size, style, &p);
    if (result == AUS_ERR_NOT_FOUND) continue;
    found++;
    Car c = car(style);
    CHECK(c.p.style == style);
    double weight = 0;
    for (uint32_t i = 0; i < c.p.wheel_count; i++) weight += c.d.static_load[i / 2];
    NEAR(weight, c.p.mass * 9.81, 0.5);
    for (uint32_t a = 0; a < c.p.wheel_count / 2; a++) {
      CHECK(c.d.static_compression[a] > 0.04 && c.d.static_compression[a] < 0.8 * c.p.travel[a]);
    }
    /* Parked, it sits still at its design height. */
    drive(&c, 5);
    CHECK(fabs(c.r.distance) < 0.02 && fabs(c.r.pitch) < 0.01 && fabs(c.r.z - c.p.com_z) < 0.005);
    CHECK(c.o.engine_on == 1);
    NEAR(c.o.rpm, c.p.idle_rpm, 0.06 * c.p.idle_rpm);
    /* Straight on, hands off, it runs straight. */
    c.u.throttle = 1;
    drive(&c, 20);
    CHECK(fabs(c.r.y) < 0.05 && fabs(c.r.yaw) < 0.001);
    CHECK(kmh(&c) > 40);
    /* Its top speed is near the real one, whatever `pull` did to the torque. */
    c.u.throttle = 1;
    drive(&c, 70);
    if (c.p.claimed_top_speed > 0) NEAR(c.r.velocity_x / c.p.claimed_top_speed, 1, 0.17);
    NEAR(c.r.velocity_x / c.d.top_speed, 1, 0.04);
    /* It stops, and stays stopped. */
    c.u.throttle = 0;
    c.u.brake = 1;
    drive(&c, 25);
    double x = c.r.distance;
    drive(&c, 5);
    CHECK(fabs(c.r.distance - x) < 0.01 && fabs(c.r.velocity_x) < 0.01);
  }
  CHECK(found == 32);
}

static void scara_b(void) {
  Car c = car(SCARA_B);
  CHECK(c.p.cargo_mass > 0);
  double fifty = seconds_to(SCARA_B, 50), hundred = seconds_to(SCARA_B, 100);
  double dry = braking(SCARA_B, 100, AUS_SURFACE_ASPHALT, 0, 0);
  c.u.throttle = 1;
  drive(&c, 80);
  printf("  Scara B 1300: 0-50 %.1f s, 0-100 %.1f s, %.0f km/h, 100-0 in %.0f m\n", fifty, hundred, kmh(&c), dry);
  CHECK(fifty > 4 && fifty < 7);
  CHECK(hundred > 13 && hundred < 20);
  CHECK(kmh(&c) > 130 && kmh(&c) < 152);
  CHECK(dry > 42 && dry < 56);

  /* The roof load follows late. Half a second into braking it pushes the nose further down,
     and it is still swinging after the car has stopped. */
  Car loaded = car(SCARA_B), empty = car(SCARA_B);
  empty.p.cargo_mass = 0;
  rolling(&loaded, 60, 3);
  rolling(&empty, 60, 3);
  loaded.u.brake = empty.u.brake = 0.7;
  drive(&loaded, 0.5);
  drive(&empty, 0.5);
  CHECK(loaded.r.pitch < empty.r.pitch - 0.0015);
  drive(&loaded, 2.5);
  CHECK(kmh(&loaded) < 0.1 && fabs(loaded.o.cargo_pitch) > 100);
}

static void hills(void) {
  /* 12%. Fourth loses speed, second keeps it, and changing down on time saves the climb. */
  double after[5] = {0};
  for (int gear = 2; gear <= 4; gear++) {
    Car c = car(SCARA_B);
    rolling(&c, 55, gear);
    c.r.grade = 0.12;
    c.u.flags |= AUS_IN_MANUAL;
    c.u.throttle = 1;
    drive(&c, 8);
    after[gear] = kmh(&c);
    CHECK((int)c.o.gear == gear);
  }
  printf("  12%% hill, 8 s from 55 km/h: 2nd %.0f, 3rd %.0f, 4th %.0f km/h\n", after[2], after[3], after[4]);
  CHECK(after[4] < 50 && after[3] < after[2] && after[3] > after[4] + 8 && after[2] > 62);

  /* A restart in third only slips the clutch. In first it pulls away. Neither rolls back far. */
  double reached[2];
  for (int right = 0; right < 2; right++) {
    Car c = car(SCARA_B);
    c.r.grade = 0.12;
    c.u.brake = 1;
    drive(&c, 2);
    double x = c.r.distance;
    c.u.brake = 0;
    c.u.throttle = 1;
    if (!right) {
      c.u.flags |= AUS_IN_MANUAL;
      c.s.gear = c.s.gear_target = 3;
    }
    double back = 0;
    for (int i = 0; i < 6 * HZ; i++) {
      step(&c);
      back = fmin(back, c.r.distance - x);
    }
    reached[right] = kmh(&c);
    CHECK(back > -0.5);
  }
  printf("  12%% restart, 6 s: in third %.0f km/h, in first %.0f km/h\n", reached[0], reached[1]);
  CHECK(reached[0] < 12 && reached[1] > 30);

  /* Handbrake alone holds it on 12%. Nothing at all lets it roll. */
  for (int held = 0; held < 2; held++) {
    Car c = car(SCARA_B);
    c.r.grade = 0.12;
    c.u.flags = held ? AUS_IN_HANDBRAKE : 0;
    drive(&c, 5);
    if (held) CHECK(fabs(c.r.distance) < 0.05);
    else CHECK(c.r.distance < -5);
  }
}

static void surfaces(void) {
  double dry = braking(SCARA_B, 60, AUS_SURFACE_ASPHALT, 0, 1);
  double wet = braking(SCARA_B, 60, AUS_SURFACE_ASPHALT, 0.0008, 1);
  double cobble = braking(SCARA_B, 60, AUS_SURFACE_COBBLE, 0, 1);
  double slick = braking(SCARA_B, 60, AUS_SURFACE_COBBLE, 0.0008, 1);
  double gravel = braking(SCARA_B, 60, AUS_SURFACE_GRAVEL, 0, 1);
  double snow = braking(SCARA_B, 60, AUS_SURFACE_SNOW, 0, 1);
  double ice = braking(SCARA_B, 60, AUS_SURFACE_ICE, 0, 1);
  double rail = braking(SCARA_B, 60, AUS_SURFACE_RAIL, 0.0008, 1);
  printf("  60-0: dry %.0f, cobbles %.0f, wet %.0f, wet cobbles %.0f, gravel %.0f, wet rail %.0f, snow %.0f, ice %.0f m\n",
         dry, cobble, wet, slick, gravel, rail, snow, ice);
  CHECK(dry < cobble && cobble < wet && wet < slick && slick < rail && rail < ice && snow < ice && gravel < snow);

  /* Locked wheels stop later on tarmac, and steer nowhere. */
  CHECK(braking(SCARA_B, 100, 0, 0, 0) > braking(SCARA_B, 100, 0, 0, 1) + 1);

  /* Half the car on a wet rail: with the brake aid it stops without coming round. */
  Car c = car(SCARA_B);
  rolling(&c, 60, 4);
  c.r.split = 1;
  c.r.surface_right = AUS_SURFACE_RAIL;
  c.r.water = 0.0005;
  c.u.aid_steer = 0.6;
  c.u.aid_brake = c.u.brake = 1;
  drive(&c, 7);
  CHECK(fabs(c.r.velocity_x) < 0.05 && fabs(c.r.yaw) < 0.6);

  /* 5 mm of water: the front tyres float at 110 km/h and grip at 50. */
  double turned[2];
  for (int fast = 0; fast < 2; fast++) {
    c = car(SCARA_B);
    rolling(&c, fast ? 110 : 50, 4);
    c.r.water = 0.005;
    c.u.steer = 0.15;
    drive(&c, 0.6);
    turned[fast] = c.r.accel_y;
    if (fast) CHECK(c.o.wheels[0].aquaplane > 0.6);
    else CHECK(c.o.wheels[0].aquaplane == 0);
  }
  CHECK(turned[1] < 0.5 * turned[0]);
}

static void grip(void) {
  /* One tyre has one budget: braking hard in a bend costs cornering. */
  double side[2];
  for (int brake = 0; brake < 2; brake++) {
    Car c = car(SCARA_B);
    rolling(&c, 60, 3);
    c.u.steer = 0.2;
    drive(&c, 1);
    c.u.brake = brake;
    drive(&c, 0.3);
    side[brake] = c.r.accel_y;
  }
  CHECK(side[0] > 4 && side[1] < 0.6 * side[0]);

  /* Cornering loads the outside wheels, braking the front ones. */
  Car c = car(SCARA_B);
  rolling(&c, 60, 3);
  c.u.steer = 0.2;
  drive(&c, 1);
  CHECK(c.o.wheels[0].load > 1.5 * c.o.wheels[1].load);
  CHECK(c.r.roll < -0.03 && c.r.yaw > 0);
  c = car(SCARA_B);
  rolling(&c, 60, 3);
  c.u.brake = 0.6;
  drive(&c, 0.6);
  CHECK(c.o.wheels[0].load > 1.15 * c.d.static_load[0] && c.o.wheels[2].load < 0.85 * c.d.static_load[1]);
  CHECK(c.r.pitch < -0.01);

  /* The tail comes round on the handbrake. */
  c = car(SCARA_B);
  rolling(&c, 55, 3);
  c.u.flags |= AUS_IN_DIGITAL | AUS_IN_HANDBRAKE;
  c.u.steer = 1;
  drive(&c, 0.9);
  CHECK(c.r.yaw > 0.6 && atan2(c.r.velocity_y, c.r.velocity_x) < -0.3);

  /* Full lock on the keys at any speed: no spin, and the car keeps turning. */
  for (double v = 50; v <= 130; v += 20) {
    c = car(SCARA_B);
    rolling(&c, v, 4);
    c.u.flags |= AUS_IN_DIGITAL;
    c.u.aid_steer = 0.6;
    c.u.steer = 1;
    double most = 0;
    for (int i = 0; i < 4 * HZ; i++) {
      c.u.throttle = kmh(&c) < v;
      step(&c);
      most = fmax(most, fabs(atan2(c.r.velocity_y, c.r.velocity_x)));
    }
    CHECK(most < 0.35 && c.r.yaw > 0.5);
  }

  /* A held key keeps the car in one steady bend. It used to swing in and out of it. */
  for (double v = 45; v <= 115; v += 35) {
    c = car(SCARA_B);
    rolling(&c, v, v > 80 ? 4 : 3);
    c.u.flags |= AUS_IN_DIGITAL;
    c.u.aid_steer = 0.5;
    c.u.steer = 1;
    double most = 0, least = 10, steady = 0;
    for (int i = 0; i < 4 * HZ; i++) {
      c.u.throttle = fmin(1, fmax(0, (v - kmh(&c)) * 0.25 + 0.15));
      step(&c);
      most = fmax(most, c.r.yaw_rate);
      if (i > HZ / 2) least = fmin(least, c.r.yaw_rate);
      if (i >= 3 * HZ) steady += c.r.yaw_rate * STEP;
    }
    CHECK(most < 1.5 * steady && least > 0.75 * steady);
  }

  /* A slalom flick at 80 settles by itself when the keys are let go. */
  c = car(SCARA_B);
  rolling(&c, 80, 4);
  c.u.flags |= AUS_IN_DIGITAL;
  c.u.aid_steer = 0.6;
  c.u.throttle = 0.4;
  c.u.steer = 1;
  drive(&c, 0.5);
  c.u.steer = -1;
  drive(&c, 0.5);
  c.u.steer = 0;
  drive(&c, 4);
  CHECK(fabs(c.r.yaw_rate) < 0.02 && fabs(c.r.velocity_y) < 0.2);
}

/* With every aid on, no car spins under full lock and full throttle, and each one brakes straight. */
static void whole_fleet(void) {
  for (int style = 0; style < 32; style++) {
    for (int fast = 0; fast < 2; fast++) {
      Car c = car(style);
      double v = !fast ? 50 : c.p.flags & AUS_CAR_HEAVY ? 70 : 90;
      rolling(&c, v, fast ? 4 : 3);
      c.u.flags |= AUS_IN_DIGITAL;
      c.u.aid_steer = c.u.aid_traction = c.u.aid_brake = 1;
      c.u.steer = 1;
      double most = 0;
      for (int i = 0; i < 4 * HZ; i++) {
        c.u.throttle = kmh(&c) < v;
        step(&c);
        most = fmax(most, fabs(atan2(c.r.velocity_y, c.r.velocity_x)));
      }
      CHECK(most < 0.4 && c.r.yaw > 0.5);
      CHECK(fabs(c.r.roll) < 0.16);
      if (most >= 0.4 || c.r.yaw <= 0.5 || fabs(c.r.roll) >= 0.16)
        printf("    style %d at %.0f km/h: %.2f rad sideways, turned %.2f, roll %.2f\n", style, v, most, c.r.yaw, c.r.roll);
    }
    Car c = car(style);
    rolling(&c, 80, 6);
    c.u.steer = 0.02;
    drive(&c, 0.4);
    c.u.steer = 0;
    c.u.brake = 1;
    drive(&c, 8);
    CHECK(fabs(c.r.velocity_x) < 0.05 && fabs(c.r.yaw) < 0.5);
  }
}

static void controls(void) {
  /* A key ramps the rack. A stick goes straight through. */
  Car key = car(SCARA_B), stick = car(SCARA_B);
  rolling(&key, 40, 2);
  rolling(&stick, 40, 2);
  key.u.flags |= AUS_IN_DIGITAL;
  key.u.steer = 1;
  stick.u.steer = 0.1;
  drive(&key, 1.0 / 60);
  CHECK(key.o.steer > 0 && key.o.steer < 0.06);
  drive(&stick, 0.1);
  NEAR(stick.o.steer, 0.1, 1e-9);

  /* With a real clutch, letting it up at idle in third stalls, and the engine restarts in neutral. */
  Car c = car(SCARA_B);
  c.u.flags |= AUS_IN_MANUAL | AUS_IN_CLUTCH;
  c.u.clutch = 1;
  drive(&c, 1);
  for (int i = 0; i < 3; i++) {
    c.u.shift = 1;
    step(&c);
    c.u.shift = 0;
    drive(&c, 0.6);
  }
  CHECK(c.o.gear == 3 && c.o.engine_on == 1);
  c.u.clutch = 0;
  int stalled = 0;
  for (int i = 0; i < 240 && !stalled; i++) {
    step(&c);
    stalled = c.o.stalled != 0;
  }
  CHECK(stalled && c.o.engine_on == 0);
  c.u.clutch = 1;
  drive(&c, 1.5);
  CHECK(c.o.engine_on == 1);

  /* First will not go in at 120 km/h, nor reverse while rolling forward. */
  c = car(SCARA_B);
  rolling(&c, 120, 2);
  c.s.gear = c.s.gear_target = 4;
  c.u.flags |= AUS_IN_MANUAL;
  for (int i = 0; i < 5; i++) {
    c.u.shift = -1;
    step(&c);
    c.u.shift = 0;
    drive(&c, 0.5);
  }
  CHECK(c.o.gear >= 2);

  /* Brake to a stop, keep holding, and the car backs up. */
  c = car(SCARA_B);
  c.u.flags |= AUS_IN_BRAKE_REVERSES | AUS_IN_DIGITAL;
  drive(&c, 1);
  c.u.brake = 1;
  drive(&c, 3);
  CHECK(c.o.gear == -1 && c.r.velocity_x < -1.5);
  c.u.brake = 0;
  c.u.throttle = 1;
  drive(&c, 4);
  CHECK(c.o.gear >= 1 && c.r.velocity_x > 3);

  /* Out of petrol. */
  c = car(SCARA_B);
  rolling(&c, 60, 3);
  c.u.throttle = 1;
  c.s.fuel = 0;
  drive(&c, 2);
  CHECK(c.o.engine_on == 0 && kmh(&c) < 60);
}

static void damage(void) {
  /* A flat front left pulls left. Bent steering pulls too. A crushed front end is slower. */
  Car c = car(SCARA_B);
  rolling(&c, 60, 3);
  c.s.tyre_damage[0] = 1;
  c.u.throttle = 0.3;
  drive(&c, 3);
  CHECK(c.r.yaw < -0.02);
  c = car(SCARA_B);
  rolling(&c, 60, 3);
  c.s.damage_right = 1;
  c.u.throttle = 0.3;
  drive(&c, 2);
  CHECK(fabs(c.r.yaw) > 0.05);
  Car sound = car(SCARA_B), crushed = car(SCARA_B);
  crushed.s.damage_front = 1;
  sound.u.throttle = crushed.u.throttle = 1;
  drive(&sound, 12);
  drive(&crushed, 12);
  CHECK(kmh(&crushed) < 0.85 * kmh(&sound));
}

/* A game at any frame rate runs the same fixed steps, so it gets the same car. */
static void frame_rates(void) {
  Car first = {0};
  int rates[] = {30, 60, 120, 144, 240};
  for (int k = 0; k < 5; k++) {
    Car c = car(SCARA_B);
    int64_t done = 0;
    for (int frame = 1; frame <= 20 * rates[k]; frame++) {
      int64_t due = (int64_t)frame * HZ / rates[k];
      for (; done < due; done++) {
        double t = (double)done / HZ;
        c.u.flags = AUS_IN_IGNITION | AUS_IN_DIGITAL | (t > 11 && t < 11.7 ? AUS_IN_HANDBRAKE : 0);
        c.u.throttle = t > 1 && t < 9;
        c.u.steer = t > 6 && t < 7 ? 1 : t > 11 && t < 12 ? -1 : 0;
        c.u.brake = t > 15;
        step(&c);
      }
    }
    if (k == 0) first = c;
    else CHECK(!memcmp(&first.s, &c.s, sizeof c.s) && !memcmp(&first.r, &c.r, sizeof c.r));
  }
}

static void refusals(void) {
  Car c = car(SCARA_B);
  rolling(&c, 60, 3);
  drive(&c, 1);
  AusVehicleState before = c.s;
  AusRig body = c.r;
  c.u.steer = NAN;
  CHECK(aus_rig_step(&c.p, &c.u, &c.s, &c.r, &c.o, STEP) == AUS_ERR_ARGUMENT);
  c.u.steer = 0;
  CHECK(aus_rig_step(&c.p, &c.u, &c.s, &c.r, &c.o, 0.2) == AUS_ERR_ARGUMENT);
  c.u.size = 0;
  CHECK(aus_rig_step(&c.p, &c.u, &c.s, &c.r, &c.o, STEP) == AUS_ERR_VERSION);
  CHECK(!memcmp(&before, &c.s, sizeof before) && !memcmp(&body, &c.r, sizeof body));
  AusVehicleParams bad = c.p;
  bad.gear_ratio[1] = 9;
  AusVehicleDerived d;
  CHECK(aus_vehicle_derive(&bad, &d) == AUS_ERR_ARGUMENT);
}

/* Contacts no road could produce. The answer must stay finite and must not trap. */
static double any(double low, double high) { return low + (high - low) * rand() / RAND_MAX; }
static void nonsense(void) {
  srand(1989);
  Car c = car(SCARA_B);
  AusVehicleContact k;
  OK(aus_vehicle_contact_init(&k));
  for (int n = 0; n < 60000; n++) {
    if (n % 200 == 0) OK(aus_vehicle_state_init(&c.p, &c.s));
    k.velocity_x = any(-80, 80);
    k.velocity_y = any(-40, 40);
    k.yaw_rate = any(-9, 9);
    k.grade = any(-2, 2);
    k.camber = any(-2, 2);
    for (uint32_t i = 0; i < AUS_MAX_WHEELS; i++) {
      AusWheelContact *w = &k.wheels[i];
      w->grounded = rand() % 4 > 0;
      w->surface = (uint32_t)rand() % 14;
      w->compression = any(-1, 2);
      w->compression_speed = any(-40, 40);
      w->velocity_x = any(-80, 80);
      w->velocity_y = any(-40, 40);
      w->water = any(-0.01, 0.1);
      w->loose = any(-1, 2);
      w->load_override = rand() % 9 ? 0 : any(0, 200000);
      c.s.tyre_damage[i] = any(-1, 2);
    }
    c.u.flags = (uint32_t)rand() % 64;
    c.u.shift = rand() % 3 - 1;
    c.u.steer = any(-3, 3);
    c.u.throttle = any(-1, 2);
    c.u.brake = any(-1, 2);
    c.u.clutch = any(-1, 2);
    c.u.aid_steer = any(-1, 2);
    c.u.aid_brake = any(-1, 2);
    c.u.aid_traction = any(-1, 2);
    int32_t result = aus_vehicle_step(&c.p, &c.u, &k, &c.s, &c.o, STEP);
    if (result != AUS_OK) { ok(result, "aus_vehicle_step", __LINE__); return; }
    double sum = c.o.rpm + c.o.engine_torque + c.o.drag_x + c.o.cargo_pitch + c.o.steer_feedback;
    for (int i = 0; i < 6; i++) sum += c.o.wheels[i].force_x + c.o.wheels[i].force_y + c.o.wheels[i].force_z + c.s.slip_x[i];
    if (!isfinite(sum)) { CHECK(!"finite"); return; }
  }
  checks++;
}

/* Not a check: the machine may be busy. The numbers go in docs/blood-evaluation.md. */
static void cost(void) {
  Car c = car(SCARA_B);
  rolling(&c, 60, 3);
  AusVehicleContact k;
  OK(aus_vehicle_contact_init(&k));
  k.velocity_x = c.r.velocity_x;
  for (int i = 0; i < 4; i++) {
    k.wheels[i].grounded = 1;
    k.wheels[i].compression = c.d.static_compression[i / 2];
    k.wheels[i].velocity_x = k.velocity_x;
  }
  c.u.throttle = 0.5;
  c.u.steer = 0.05;
  enum { STEPS = 200000 };
  clock_t start = clock();
  for (int i = 0; i < STEPS; i++) aus_vehicle_step(&c.p, &c.u, &k, &c.s, &c.o, STEP);
  double each = 1e6 * (double)(clock() - start) / CLOCKS_PER_SEC / STEPS;
  printf("  one car, one 120 Hz step: %.2f us\n", each);
}

int main(void) {
  load_fleet();
  data();
  scara_b();
  hills();
  surfaces();
  grip();
  whole_fleet();
  controls();
  damage();
  frame_rates();
  refusals();
  nonsense();
  cost();
  return finish("vehicles");
}
