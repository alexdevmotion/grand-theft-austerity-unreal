#pragma once
/* A car on the reference chassis, for the vehicle tests and the tape player. */
#include "check.h"

#define HZ ((int)AUS_VEHICLE_HZ)
#define STEP (1.0 / HZ)

typedef struct {
  AusVehicleParams p;
  AusVehicleDerived d;
  AusVehicleState s;
  AusRig r;
  AusVehicleOutput o;
  AusDriverInput u;
  double t;
} Car;

static char *fleet;
static size_t fleet_size;

static void load_fleet(void) {
  FILE *f = fopen("Data/vehicles/fleet.json", "rb");
  if (!f) { puts("run from the repository root"); exit(2); }
  fseek(f, 0, SEEK_END);
  fleet_size = (size_t)ftell(f);
  rewind(f);
  fleet = malloc(fleet_size);
  if (fread(fleet, 1, fleet_size, f) != fleet_size) exit(2);
  fclose(f);
}

static Car car(int style) {
  Car c;
  memset(&c, 0, sizeof c);
  OK(aus_vehicle_params_init(&c.p));
  OK(aus_fleet_load((const uint8_t *)fleet, fleet_size, style, &c.p));
  OK(aus_vehicle_derive(&c.p, &c.d));
  OK(aus_vehicle_state_init(&c.p, &c.s));
  OK(aus_rig_init(&c.p, &c.r));
  OK(aus_vehicle_output_init(&c.o));
  OK(aus_driver_input_init(&c.u));
  c.u.flags = AUS_IN_IGNITION;
  return c;
}

static void step(Car *c) {
  int32_t result = aus_rig_step(&c->p, &c->u, &c->s, &c->r, &c->o, STEP);
  if (result != AUS_OK) { ok(result, "aus_rig_step", __LINE__); exit(1); }
  c->t += STEP;
}

__attribute__((unused)) static void drive(Car *c, double seconds) {
  for (int i = (int)lround(seconds * HZ); i > 0; i--) step(c);
}

/* Already rolling, in gear, with the clutch home. */
__attribute__((unused)) static void rolling(Car *c, double kmh, int gear) {
  if (gear > (int)c->p.gear_count) gear = (int)c->p.gear_count;
  c->r.velocity_x = kmh / 3.6;
  for (uint32_t i = 0; i < c->p.wheel_count; i++) c->s.wheel_speed[i] = c->r.velocity_x / c->p.wheel_radius[i / 2];
  c->s.engine_on = 1;
  c->s.gear = c->s.gear_target = gear;
  c->s.clutch = 1;
  c->s.rpm = c->s.wheel_speed[0] * c->p.gear_ratio[gear - 1] * c->p.final_drive * 60 / (2 * M_PI);
  if (c->s.rpm < c->p.idle_rpm) c->s.rpm = c->p.idle_rpm;
}

__attribute__((unused)) static double kmh(const Car *c) { return c->r.velocity_x * 3.6; }
