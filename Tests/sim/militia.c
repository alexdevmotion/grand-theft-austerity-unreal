/* Patrols, searches, arrests, roadblocks and officers' pistols, against the original and by rule. */
#include "check.h"

static AusEvents e;
static const double STEP = 1.0 / 60;

static void original(void) {
  const double dt = 0.0317;
  FILE *f = fopen("Tests/sim/original/militia.txt", "r");
  CHECK(f != NULL);
  if (!f) return;
  static const uint32_t stages[] = {AUS_STAGE_ESCAPE, AUS_STAGE_EVADE, AUS_STAGE_HOLD, AUS_STAGE_GATE, AUS_STAGE_FREE};
  char line[600];
  AusPursuitState s;
  AusPursuitInput in;
  AusFireState fire;
  AusFireInput aim;
  OK(aus_pursuit_init(&s));
  OK(aus_pursuit_input_init(&in));
  OK(aus_fire_init(&fire));
  OK(aus_fire_input_init(&aim));
  int steps = 0, arrests = 0, shots = 0, stopped = 0;
  while (fgets(line, sizeof line, f) && !failures) {
    if (!strncmp(line, "plan", 4)) {
      int stars;
      unsigned driving, officers, cruisers, vans;
      sscanf(line, "plan %d %u %u %u %u", &stars, &driving, &officers, &cruisers, &vans);
      AusPatrolPlan plan;
      OK(aus_pursuit_plan(stars, driving, &plan));
      CHECK(plan.officers == officers && plan.cruisers == cruisers && plan.vans == vans);
    }
    if (line[0] == 'c' && line[1] == ' ') {
      int crime, stage, stars, searching, arrest, spotted;
      double calm, speed, pressure, escape;
      sscanf(line, "c %d %lf %d %u %u %u %lf %lf %lf %d %lf %lf %d %d %d", &crime, &calm, &stage, &in.driving, &in.seen,
             &in.pursuers, &in.pressure, &in.nearest_car, &speed, &stars, &pressure, &escape, &searching, &arrest, &spotted);
      in.stage = stages[stage];
      in.velocity_x = speed * 0.6;
      in.velocity_y = speed * 0.8;
      if (calm >= 0) OK(aus_pursuit_calm(&s, calm));
      if (crime >= 0) OK(aus_pursuit_offence(&s, (uint32_t)crime, in.stage, &e));
      OK(aus_pursuit_step(&s, &in, &e, dt));
      CHECK(arrest == !!find(&e, AUS_EV_ARREST));
      CHECK(spotted == !!find(&e, AUS_EV_SPOTTED));
      if (arrest) OK(aus_pursuit_detained(&s, in.stage, &e));
      CHECK(s.stars == stars);
      if (stars) CHECK((int)s.searching == searching);
      NEAR(s.pressure, pressure, 1e-6);
      NEAR(s.escape, escape, 1e-6);
      steps++;
      arrests += arrest;
    }
    if (line[0] == 'f') {
      int used, officer, fixed;
      double elapsed, duration, shot;
      sscanf(line, "f %d %u %u %lf %u%n", &aim.stars, &aim.driving, &aim.blocked, &aim.speed, &aim.count, &used);
      const char *text = line + used;
      for (uint32_t i = 0; i < aim.count; i++) {
        AusOfficer *o = &aim.officers[i];
        sscanf(text, "%u %u %lf %lf%n", &o->can_fire, &o->clear, &o->distance, &o->angle, &used);
        text += used;
      }
      sscanf(text, "%d %d %lf %lf %lf", &officer, &fixed, &elapsed, &duration, &shot);
      OK(aus_fire_step(&fire, &aim, &e, dt));
      CHECK(fire.officer == officer);
      if (officer >= 0) {
        CHECK((int)fire.fixed == fixed);
        NEAR(fire.elapsed, elapsed, 1e-6);
        NEAR(fire.duration, duration, 1e-6);
      }
      const AusEvent *fired = find(&e, AUS_EV_SHOT);
      CHECK(fired || shot < 0);
      if (fired && shot >= 0) {
        NEAR(aim.driving ? 53 * aus_fire_car_severity(aim.stars) : fired->value, shot, 1e-6);
        shots++;
      }
      /* The original stops a round that a bystander would catch. The engine traces that. */
      if (fired && shot < 0) {
        CHECK(!aim.officers[fired->a].clear);
        stopped++;
      }
      steps++;
    }
  }
  fclose(f);
  CHECK(steps > 9000 && arrests && shots > 20);
  printf("  %d steps equal to the original, %d arrests, %d hits, %d rounds stopped\n", steps, arrests, shots, stopped);
}

static void chase(AusPursuitState *s, AusPursuitInput *in, int stars) {
  OK(aus_pursuit_init(s));
  OK(aus_pursuit_input_init(in));
  OK(aus_pursuit_set_stars(s, stars, &e));
  in->driving = in->seen = in->pursuers = 1;
  in->stage = AUS_STAGE_FREE;
  in->nearest_car = 12;
}

/* Seconds until the event, or -1. Every rate must give the same answer within a step. */
static double wait_for(AusPursuitState *s, const AusPursuitInput *in, uint32_t kind, double limit, double dt) {
  for (double t = dt; t < limit; t += dt) {
    OK(aus_pursuit_step(s, in, &e, dt));
    if (find(&e, kind)) return t;
  }
  return -1;
}

static void roadblock(void) {
  AusPursuitState s;
  AusPursuitInput in;
  chase(&s, &in, 4);
  in.velocity_x = 20;
  in.road_clear = 1;
  double at = wait_for(&s, &in, AUS_EV_ROADBLOCK, 10, STEP);
  NEAR(at, 2.85, 0.03);
  NEAR(find(&e, AUS_EV_ROADBLOCK)->value, 168, 1e-9);
  CHECK(s.roadblock == 1);
  in.nearest_car = 200;
  for (int i = 0; i < 120; i++) OK(aus_pursuit_step(&s, &in, &e, STEP));
  CHECK(s.escape == 0); /* No outrunning while the block stands. */
  in.roadblock_passed = 1;
  OK(aus_pursuit_step(&s, &in, &e, STEP));
  CHECK(find(&e, AUS_EV_SLIPPED) && s.stars == 3 && s.roadblock == 2);
  in.roadblock_passed = 0;
  OK(aus_pursuit_set_stars(&s, 5, &e));
  in.nearest_car = 12;
  CHECK(wait_for(&s, &in, AUS_EV_ROADBLOCK, 20, STEP) < 0); /* Once per pursuit. */

  chase(&s, &in, 4);
  in.velocity_x = 20;
  in.road_clear = 1;
  CHECK(wait_for(&s, &in, AUS_EV_ROADBLOCK, 10, STEP) > 0);
  in.roadblock_passed = 2;
  OK(aus_pursuit_step(&s, &in, &e, STEP));
  CHECK(!find(&e, AUS_EV_SLIPPED) && s.stars == 4 && s.roadblock == 2);

  chase(&s, &in, 3);
  in.velocity_x = 20;
  in.road_clear = 1;
  CHECK(wait_for(&s, &in, AUS_EV_ROADBLOCK, 20, STEP) < 0);
  chase(&s, &in, 5);
  in.velocity_x = 12;
  in.road_clear = 1;
  CHECK(wait_for(&s, &in, AUS_EV_ROADBLOCK, 20, STEP) < 0);
}

static void pace(void) {
  static const double rates[] = {30, 60, 120};
  for (int i = 0; i < 3; i++) {
    double dt = 1 / rates[i];
    AusPursuitState s;
    AusPursuitInput in;
    chase(&s, &in, 2);
    in.pressure = 1;
    NEAR(wait_for(&s, &in, AUS_EV_ARREST, 20, dt), 7, 1.5 * dt);
    chase(&s, &in, 1);
    in.seen = 0;
    /* 1.35 s to lose sight, then 5 s of clear road at 1.72. */
    NEAR(wait_for(&s, &in, AUS_EV_ESCAPED, 20, dt), 1.35 + 5 / 1.72, 2.5 * dt);
    chase(&s, &in, 1);
    in.velocity_x = 25;
    in.nearest_car = 40;
    NEAR(wait_for(&s, &in, AUS_EV_ESCAPED, 20, dt), 5 / 1.25, 1.5 * dt);
  }
}

static void press(void) {
  /* On foot an officer at arm's length arrests, a car never does. */
  NEAR(aus_pursuit_pressure(AUS_UNIT_OFFICER, 2, 0, 0.9, 0, 0), 1, 1e-9);
  NEAR(aus_pursuit_pressure(AUS_UNIT_OFFICER, 2, 0, 2.15, 2.5, 0), 0.25, 1e-9);
  NEAR(aus_pursuit_pressure(AUS_UNIT_CRUISER, 2, 0, 1, 0, 4), 0, 0);
  /* A stopped car is held from one length away below four stars. */
  NEAR(aus_pursuit_pressure(AUS_UNIT_CRUISER, 3, 1, 4.22, 0, 4), 1, 1e-9);
  NEAR(aus_pursuit_pressure(AUS_UNIT_CRUISER, 4, 1, 5.65, 4.5, 4), 0.25, 1e-9);
  CHECK(aus_pursuit_can_see(AUS_UNIT_OFFICER, 1, 0, 35, 1) == 1);
  CHECK(aus_pursuit_can_see(AUS_UNIT_OFFICER, 1, 0, 37, 1) == 0);
  CHECK(aus_pursuit_can_see(AUS_UNIT_OFFICER, 1, 0, 20, -0.5) == 0);
  CHECK(aus_pursuit_can_see(AUS_UNIT_OFFICER, 1, 0, 10, -1) == 1);
  CHECK(aus_pursuit_can_see(AUS_UNIT_CRUISER, 3, 1, 60, 1) == 0);
  CHECK(aus_pursuit_can_see(AUS_UNIT_CRUISER, 4, 1, 60, 1) == 1);
  CHECK(aus_pursuit_can_see(AUS_UNIT_CRUISER, 4, 1, 60, 0.05) == 0);
}

int main(void) {
  original();
  roadblock();
  pace();
  press();
  return finish("militia");
}
