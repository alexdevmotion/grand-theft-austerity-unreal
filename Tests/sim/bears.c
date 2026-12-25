/* Bears on the Transfagarasan: against the original, and the desks of the summer and the
   mountains by rule. */
#include "check.h"

static double turn(double a) { return remainder(a, 2 * M_PI); }
static AusPackState pack;
static AusPackInput quarry;
static AusBearInput senses[AUS_BEAR_PACK];
static AusBearState bears[AUS_BEAR_PACK];
static AusEvents e;

/* The closest point on a car to a bear, as the engine finds it. */
static void bodywork(double yaw, double w, double d, AusBearInput *b) {
  double c = cos(yaw), s = sin(yaw), dx = b->x - quarry.x, dy = b->y - quarry.y;
  double along = fmax(-d / 2, fmin(d / 2, dx * c + dy * s)), across = fmax(-w / 2, fmin(w / 2, dy * c - dx * s));
  b->target_x = quarry.x + along * c - across * s;
  b->target_y = quarry.y + along * s + across * c;
}
static void original(const char *path) {
  FILE *f = fopen(path, "r");
  CHECK(f != NULL);
  char line[600];
  double dt = 0;
  uint32_t cues[AUS_BEAR_PACK] = {0}, want[AUS_BEAR_PACK] = {0};
  int row = 0, steps = 0, compared = 0, seen[4] = {0}, moods[4] = {0}, dead = 0;
  while (f && fgets(line, sizeof line, f)) {
    int before = failures;
    uint32_t slot, den;
    double v[16];
    row++;
    if (line[0] == '#') sscanf(line, "# dt %lf", &dt);
    else if (!strncmp(line, "new", 3)) {
      OK(aus_pack_init(&pack));
      memset(bears, 0, sizeof bears);
      for (int i = 0; i < 36; i++) OK(aus_bear_input_init(&senses[i]));
    } else if (sscanf(line, "wake %u %u %lf %lf", &slot, &den, v, v + 1) == 4) {
      AusPackState now = pack;
      now.time += dt; /* The original wakes them after its clock has moved. */
      OK(aus_bear_wake(&now, slot, den, v[0], v[1], &bears[slot]));
      senses[slot].x = v[0], senses[slot].y = v[1];
    } else if (sscanf(line, "rest %u", &slot) == 1) bears[slot].awake = 0;
    else if (sscanf(line, "scare %u %lf", &slot, v) == 2) OK(aus_bear_scare(&pack, &bears[slot], v[0]));
    else if (sscanf(line, "provoke %u", &slot) == 1) OK(aus_bear_provoke(&pack, &bears[slot]));
    else if (!strncmp(line, "rescue", 6)) OK(aus_pack_rescue(&pack, bears, AUS_BEAR_PACK));
    else if (sscanf(line, "see %u %lf %lf %lf", &slot, v, v + 1, v + 2) == 4) {
      senses[slot].helpless = (uint32_t)v[0], senses[slot].blocked = (uint32_t)v[1], senses[slot].health = v[2];
    } else if (!strncmp(line, "step", 4)) {
      CHECK(!memcmp(cues, want, sizeof cues));
      memset(want, 0, sizeof want);
      OK(aus_pack_input_init(&quarry));
      sscanf(line, "step %u %u %lf %lf %lf %lf %lf %lf %lf", &quarry.quarry, &quarry.driving, &quarry.car_speed, &quarry.x, &quarry.y,
             &quarry.lift, v, v + 1, v + 2);
      for (int i = 0; i < 36; i++) {
        senses[i].target_x = quarry.x, senses[i].target_y = quarry.y;
        if (quarry.driving) bodywork(v[0], v[1], v[2], &senses[i]);
      }
      OK(aus_pack_step(&pack, &quarry, senses, AUS_BEAR_PACK, bears, AUS_BEAR_PACK, dt));
      CHECK(pack.hunters == strtoul(strchr(line, '|') + 1, NULL, 10));
      for (int i = 0; i < 36; i++) {
        AusBearState *b = &bears[i];
        cues[i] = b->awake ? b->cue : 0;
        for (int k = 0; k < 4; k++) seen[k] += cues[i] >> k & 1;
        if (!b->awake || b->dead) continue;
        senses[i].x += b->velocity_x * dt, senses[i].y += b->velocity_y * dt;
      }
      steps++;
    } else if (sscanf(line, "cue %u %u", &slot, &den) == 2) want[slot] = den;
    else if (!strncmp(line, "bear", 4)) {
      char *p = line + 4;
      for (int i = 0; i < 14; i++) v[i] = strtod(p, &p);
      const AusBearState *b = &bears[(int)v[0]];
      const AusBearInput *s = &senses[(int)v[0]];
      CHECK(b->awake && b->mood == v[1] && b->dead == v[3]);
      moods[b->mood]++, dead += b->dead;
      NEAR(b->since, v[8], 1e-6);
      NEAR(b->until, v[9], 1e-6);
      if (!b->dead) {
        double lag = b->velocity_x * dt, side = b->velocity_y * dt;
        double got[] = {b->swipe, turn(b->yaw - v[4]), b->velocity_x, b->velocity_y, b->accel, b->goal_x, b->goal_y, s->x - lag, s->y - side};
        double should[] = {v[2], 0, v[5], v[6], v[7], v[10], v[11], v[12], v[13]};
        for (int i = 0; i < 9; i++) NEAR(got[i], should[i], 1e-5);
      }
      compared++;
    }
    if (failures != before) {
      printf("    line %d, step %d: %s", row, steps, line);
      if (failures > 30) break;
    }
  }
  if (f) fclose(f);
  CHECK(steps > 1000 && moods[0] && moods[1] && moods[2] && moods[3] && dead && seen[0] && seen[2] && seen[3]);
  printf("  %d steps, %d states equal to the original; %d roars, %d snarls, %d swipes, %d landed, %d dead\n", steps, compared, seen[0],
         seen[1], seen[2], seen[3], dead);
}

static AusTripState trip;
static AusPocketState purse;
static int32_t last(uint32_t kind, int field) {
  const AusEvent *x = find(&e, kind);
  return !x ? -999 : field ? x->b : x->a;
}
static void act(uint32_t action, int32_t arg, double value) { OK(aus_trip_act(&trip, &purse, action, arg, value, &e)); }
#define PAID(lei) CHECK(last(AUS_EV_TRIP, 0) == (lei))
#define REFUSED(no) CHECK(last(AUS_EV_REFUSED, 0) == (int)(no))

static void desks(void) {
  OK(aus_trip_init(&trip));
  OK(aus_pocket_init(&purse));
  purse.lei = 20;
  const int32_t start = purse.lei;
  /* A pass he cannot pay changes nothing. */
  AusTripState kept = trip;
  act(AUS_TRIP_PASS, 0, 0);
  REFUSED(AUS_NO_MONEY);
  CHECK(!memcmp(&kept, &trip, sizeof trip) && purse.lei == start);
  act(AUS_TRIP_ROOM, 0, 0);
  PAID(-12);
  CHECK(find(&e, AUS_EV_HEAL) && find(&e, AUS_EV_SPRINT) && trip.stamps == 1);
  act(AUS_TRIP_ROOM, 0, 0);
  REFUSED(AUS_NO_MONEY);
  CHECK(!find(&e, AUS_EV_HEAL));
  act(AUS_TRIP_KEY_BACK, 0, 0);
  REFUSED(AUS_NO_YET);
  act(AUS_TRIP_KEY, 0, 0);
  PAID(0);
  act(AUS_TRIP_KEY_BACK, 0, 0);
  PAID(24);
  act(AUS_TRIP_KEY_BACK, 0, 0);
  REFUSED(AUS_NO_AGAIN);
  /* 28 lei after a shift, and then the beach is free. */
  purse.shifts = 1;
  act(AUS_TRIP_PASS, 0, 0);
  PAID(-28);
  act(AUS_TRIP_BOAT, 0, 0);
  PAID(0);
  act(AUS_TRIP_DISCO, 0, 0);
  PAID(0);
  act(AUS_TRIP_DANCE, 64, 0);
  PAID(0);
  CHECK(trip.stamps == 2);
  act(AUS_TRIP_DANCE, 65, 0);
  PAID(32);
  act(AUS_TRIP_DANCE, 90, 0);
  PAID(0);
  CHECK(trip.dance == 90);
  act(AUS_TRIP_VOLLEY, 0, 0);
  PAID(45);
  act(AUS_TRIP_VOLLEY, 0, 0);
  PAID(0);
  act(AUS_TRIP_SUMMER, 0, 0);
  REFUSED(AUS_NO_YET);
  for (int i = 0; i < 3; i++) {
    act(AUS_TRIP_CHESS, i, 0);
    PAID(12);
    act(AUS_TRIP_CHESS, i, 0);
    PAID(0);
  }
  CHECK(trip.stamps == 5);
  act(AUS_TRIP_SUMMER, 0, 0);
  PAID(55);
  act(AUS_TRIP_SUMMER, 0, 0);
  REFUSED(AUS_NO_AGAIN);
  /* First time 22 lei, first gold 15 more, a slower time nothing. */
  act(AUS_TRIP_TRIAL, AUS_SWIM_SCHOOL, 41.234);
  PAID(22);
  CHECK(trip.trials[1] == 4123);
  act(AUS_TRIP_TRIAL, AUS_SWIM_SCHOOL, 45);
  PAID(0);
  CHECK(trip.trials[1] == 4123);
  act(AUS_TRIP_TRIAL, AUS_SWIM_SCHOOL, 35);
  PAID(15);
  act(AUS_TRIP_TRIAL, AUS_SWIM_SCHOOL, 33);
  PAID(0);
  act(AUS_TRIP_TRIAL, AUS_SWIM_LAGOON, 47);
  PAID(35 + 15);
  act(AUS_TRIP_TRIAL, AUS_SWIM_REGATTA, 104.004);
  PAID(72 + 15);
  /* The mountains. */
  act(AUS_TRIP_BREAD, 0, 0);
  REFUSED(AUS_NO_YET);
  for (int i = 0; i < 5; i++) {
    act(AUS_TRIP_STAMP, i, 0);
    PAID(i == 4 ? 55 : 0);
  }
  act(AUS_TRIP_STAMP, 2, 0);
  REFUSED(AUS_NO_AGAIN);
  act(AUS_TRIP_CABLE, 1, 0);
  PAID(-AUS_CABLE_FARE);
  act(AUS_TRIP_RESCUE, 2, 0);
  REFUSED(AUS_NO_YET);
  act(AUS_TRIP_RESCUE, 1, 0);
  act(AUS_TRIP_CABLE, 1, 0);
  PAID(0);
  act(AUS_TRIP_RESCUE, 2, 0);
  act(AUS_TRIP_RESCUE, 3, 0);
  PAID(72);
  act(AUS_TRIP_CABLE, 0, 0);
  PAID(0);
  act(AUS_TRIP_CABLE, 0, 0);
  PAID(-AUS_CABLE_FARE);
  act(AUS_TRIP_CHEESE, 1, 0);
  REFUSED(AUS_NO_GOODS);
  act(AUS_TRIP_CHEESE, 0, 0);
  act(AUS_TRIP_CHEESE, 1, 0);
  PAID(58);
  act(AUS_TRIP_CHALET, 0, 0);
  PAID(-7);
  CHECK(find(&e, AUS_EV_HEAL)->value == 42);
  act(AUS_TRIP_DESK, 48, 0);
  PAID(48);
  act(AUS_TRIP_DESK, 480, 0);
  CHECK(find(&e, AUS_EV_REFUSED));
  act(AUS_TRIP_ANSWER, 0, 0);
  REFUSED(AUS_NO_YET);
  act(AUS_TRIP_POSTCARD, 3, 0);
  PAID(-2);
  act(AUS_TRIP_ANSWER, 0, 0);
  PAID(0);
  act(AUS_TRIP_BREAD, 0, 0);
  PAID(-4);
  act(AUS_TRIP_BREAD, 0, 0);
  REFUSED(AUS_NO_AGAIN);
  act(AUS_TRIP_RALLY, 100, 0);
  PAID(100);
  /* A good book survives a load. A damaged one keeps what is sound. */
  kept = trip;
  OK(aus_trip_restore(&trip));
  CHECK(!memcmp(&kept, &trip, sizeof trip));
  trip.dance = 4000, trip.mates = 9, trip.letter = 77, trip.trials[2] = 4000000000u, trip.key = 3;
  OK(aus_trip_restore(&trip));
  CHECK(trip.dance == 0 && trip.mates == 0 && trip.letter == 0 && trip.answered == 0 && trip.trials[2] == 0 && trip.key == 0);
  CHECK(trip.forum == 1 && trip.road_book == 31 && trip.stamps == 2 && trip.pass == 1);
  CHECK(aus_trip_act(&trip, &purse, AUS_TRIP_COUNT, 0, 0, &e) == AUS_ERR_NOT_FOUND);
  CHECK(aus_trip_act(&trip, &purse, AUS_TRIP_TRIAL, 1, NAN, &e) == AUS_ERR_ARGUMENT);
}

int main(int argc, char **argv) {
  original(argc > 1 ? argv[1] : "Tests/sim/original/bears.txt");
  desks();
  return finish("bears");
}
