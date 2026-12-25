/* Accidents, papers, the midnight circuit, the metro, the swell and the achievements. */
#include "check.h"

static AusEvents e;
static int numbers(const char *p, double *v, int max) {
  int n = 0;
  while (n < max) {
    while (*p == ' ' || *p == '|') p++;
    char *end;
    v[n] = strtod(p, &end);
    if (end == p) break;
    n++;
    p = end;
  }
  return n;
}

static AusTrainState train;
static AusMeritState merits;
static uint32_t earned;
static void ledger(const double *v) {
  AusStoryState story;
  AusPocketState pocket;
  AusJobsState jobs;
  AusTripState trip;
  AusCityState city;
  AusMeritInput in;
  AusEvents feat = {0};
  OK(aus_story_init(&story));
  OK(aus_pocket_init(&pocket));
  OK(aus_jobs_init(&jobs));
  OK(aus_trip_init(&trip));
  OK(aus_city_init(&city));
  OK(aus_merit_input_init(&in));
  const double *p = v;
  if (*p >= 0) OK(aus_merit_feat(&merits, (uint32_t)*p, &feat));
  p++;
#define TAKE(field) field = (__typeof__(field))*p++
  TAKE(in.campaign), TAKE(story.stage), TAKE(story.relays), TAKE(city.file), TAKE(city.best), TAKE(story.upstairs), TAKE(in.driving);
  TAKE(in.speed), TAKE(in.x), TAKE(in.y);
  TAKE(pocket.papers), TAKE(pocket.portions), TAKE(pocket.visits), TAKE(pocket.metro), TAKE(pocket.returned), TAKE(pocket.prints);
  TAKE(trip.mates), TAKE(trip.road_book), TAKE(pocket.perfect_shifts), TAKE(pocket.ration), TAKE(pocket.baskets), TAKE(city.tuned);
  TAKE(pocket.dinners), TAKE(city.concert), TAKE(pocket.passbook), TAKE(trip.key), TAKE(trip.volley_wins), TAKE(trip.dance);
  TAKE(trip.crossings), TAKE(trip.desks), TAKE(trip.rescue), TAKE(trip.deliveries);
  for (int i = 1; i < 4; i++) TAKE(trip.trials[i]);
  TAKE(jobs.done), TAKE(jobs.found), TAKE(jobs.best[AUS_JOB_RALLY]);
  for (int i = 0; i < 4; i++) TAKE(city.courses[i]);
  TAKE(city.escapes);
  OK(aus_merit_observe(&merits, &story, &pocket, &jobs, &trip, &city, &in, &e));
  CHECK(!e.dropped);
  earned += e.count + feat.count;
  if (e.count) CHECK(e.items[e.count - 1].b == (int)merits.count && e.items[e.count - 1].a + 1 == (int)merits.last);
  CHECK(merits.count == *p++);
  CHECK((int)merits.last - 1 == *p++);
  for (uint32_t i = 0; i < AUS_MERIT_COUNT; i++) CHECK(aus_merit_progress(&merits, i) == *p++);
  /* Saved and loaded, nothing changes. */
  AusMeritState copy = merits;
  OK(aus_merit_restore(&copy));
  CHECK(!memcmp(&copy, &merits, sizeof copy));
}

static void original(const char *path) {
  FILE *f = fopen(path, "r");
  CHECK(f != NULL);
  char line[800];
  int count[7] = {0}, row = 0, gates = 0;
  double v[100];
  while (f && fgets(line, sizeof line, f)) {
    int before = failures, n = 0;
    row++;
    const char *rest = strchr(line, ' ');
    if (line[0] == '#') continue;
    if (!strncmp(line, "crash ", 6)) {
      n = numbers(rest, v, 100);
      CHECK(n == 7);
      NEAR(aus_crash_severity((uint32_t)v[0], v[1], v[2], v[3], v[4], (uint32_t)v[5]), v[6], 1e-8);
      count[0]++;
    } else if (!strncmp(line, "knock ", 6)) {
      AusKnockInput u;
      AusKnock k;
      OK(aus_knock_input_init(&u));
      n = numbers(rest, v, 100);
      CHECK(n == 17);
      u.body = (uint32_t)v[0], u.closing = v[1], u.hit_x = v[2], u.hit_y = v[3], u.car_yaw = v[4];
      u.car_velocity_x = v[5], u.car_velocity_y = v[6], u.yaw = v[7];
      OK(aus_knock_down(&u, &k));
      if (hypot(v[5], v[6]) <= 2.25) continue;
      double got[] = {k.damage, k.stunned, k.down, k.up, k.push_x, k.push_y, remainder(k.yaw - v[14], 2 * M_PI) + v[14], k.spin, k.side};
      CHECK(k.hurt && k.falls);
      for (int i = 0; i < 9; i++) NEAR(got[i], v[8 + i], 1e-6);
      count[1]++;
    } else if (!strncmp(line, "paper ", 6)) {
      AusCityState city;
      OK(aus_city_init(&city));
      numbers(rest, v, 100);
      city.file = (uint32_t)v[0];
      OK(aus_city_window(&city, (uint32_t)v[1], &e));
      CHECK(e.items[0].kind == AUS_EV_PAPER && e.items[0].a == v[2] && e.items[0].b == v[3] && city.file == v[3]);
      CHECK(e.items[0].value == (v[3] != v[0]));
      count[2]++;
    } else if (!strncmp(line, "gate ", 5)) {
      AusPace at;
      numbers(rest, v, 100);
      OK(aus_midnight_gate((uint32_t)gates++, &at));
      CHECK(at.x == v[0] && at.y == v[1]);
    } else if (!strncmp(line, "train new", 9)) {
      numbers(line + 9, v, 100);
      OK(aus_train_init((int32_t)v[0], (uint32_t)v[1], &train));
    } else if (!strncmp(line, "train ", 6)) {
      n = numbers(rest, v, 100);
      CHECK(n == 8);
      OK(aus_train_step(&train, &e, v[0]));
      CHECK(e.count == v[1] && train.boarding == v[4]);
      double got[] = {train.phase, train.doors, train.metres, train.speed, train.wait};
      double want[] = {v[2], v[3], v[5], v[6], v[7]};
      for (int i = 0; i < 5; i++) NEAR(got[i], want[i], 1e-6);
      count[3]++;
    } else if (!strncmp(line, "swell ", 6)) {
      numbers(rest, v, 100);
      NEAR(aus_sea_swell(v[0], v[1], v[2], v[3]), v[4], 1e-7);
      count[4]++;
    } else if (!strncmp(line, "merit new", 9)) {
      OK(aus_merit_init(&merits));
      count[6]++;
    } else if (!strncmp(line, "merit ", 6)) {
      n = numbers(rest, v, 100);
      CHECK(n == 44 + 2 + 48);
      if (n == 94) ledger(v);
      count[5]++;
    }
    if (failures != before) {
      printf("    line %d: %.200s\n", row, line);
      if (failures > 30) break;
    }
  }
  if (f) fclose(f);
  CHECK(gates == (int)AUS_MIDNIGHT_GATES && count[0] && count[1] && count[2] == 8 && count[3] && count[4] && count[5] && earned > 500);
  printf("  equal to the original: %d crashes, %d falls, %d papers, %d train steps, %d swells, %d looks at %d ledgers, %u earned\n", count[0],
         count[1], count[2], count[3], count[4], count[5], count[6], earned);
}

/* Drives the midnight circuit at 20 m/s and repairs a car, at a caller's frame rate. */
static void circuit(int hz) {
  AusCityState city;
  AusCityInput in;
  AusPace gate;
  OK(aus_city_init(&city));
  OK(aus_city_input_init(&in));
  OK(aus_midnight_gate(0, &gate));
  in.x = gate.x + 11, in.y = gate.y;
  in.driving = 1;
  OK(aus_city_race(&city, &in, &e));
  CHECK(!e.count && city.gate == -1);
  in.x = gate.x;
  OK(aus_city_race(&city, &in, &e));
  CHECK(e.count == 1 && e.items[0].a == AUS_MIDNIGHT_START);
  double end = 0;
  int passed = 0;
  for (int i = 0; i < 100 * hz && city.gate >= 0; i++) {
    OK(aus_midnight_gate((uint32_t)city.gate, &gate));
    double d = hypot(gate.x - in.x, gate.y - in.y);
    in.x += (gate.x - in.x) / d * 20 / hz, in.y += (gate.y - in.y) / d * 20 / hz;
    OK(aus_city_step(&city, &in, &e, 1.0 / hz));
    const AusEvent *x = find(&e, AUS_EV_MIDNIGHT);
    if (x && x->a == AUS_MIDNIGHT_GATE) CHECK(x->b == ++passed);
    if (x && x->a == AUS_MIDNIGHT_BEST) end = x->value;
  }
  /* 1600 m of straights, less what each gate's 12 m cut off. */
  CHECK(passed == 5 && end > 70 && end < 80 && city.best == end);
  OK(aus_midnight_gate(0, &gate));
  in.x = gate.x, in.y = gate.y;
  OK(aus_city_race(&city, &in, &e));
  in.driving = 0;
  OK(aus_city_step(&city, &in, &e, 1.0 / hz));
  CHECK(e.items[0].a == AUS_MIDNIGHT_LEFT && city.gate == -1 && city.best == end);

  double took[4];
  for (int k = 0; k < 4; k++) {
    city.file = k & 1 ? 3 : 0;
    in.spanner = k >> 1;
    in.repairing = 0;
    OK(aus_city_step(&city, &in, &e, 1.0 / hz));
    in.repairing = 1;
    int i = 0;
    do {
      OK(aus_city_step(&city, &in, &e, 1.0 / hz));
      i++;
    } while (!find(&e, AUS_EV_REPAIRED) && i < 10 * hz);
    took[k] = (double)i / hz;
  }
  NEAR(took[0], 2.5, 1.01 / hz);
  NEAR(took[1], 1.25, 1.01 / hz);
  NEAR(took[2], 2.5 * 0.55, 1.01 / hz);
  NEAR(took[3], 1.25 * 0.55, 1.01 / hz);
  printf("  %3d fps: circuit %.2f s, repair %.2f, %.2f, %.2f and %.2f s\n", hz, end, took[0], took[1], took[2], took[3]);

  CHECK(aus_city_course(&city, 3, 412.345) == 1 && city.courses[3] == 41235);
  CHECK(aus_city_course(&city, 3, 413) == 0 && aus_city_course(&city, 3, 400) == 1 && city.courses[3] == 40000);
  CHECK(aus_city_course(&city, 9, 1) == AUS_ERR_NOT_FOUND);
  city.file = 8, city.best = NAN, city.gate = 4;
  OK(aus_city_restore(&city));
  CHECK(city.file == 0 && city.best == 0 && city.gate == -1 && city.courses[3] == 40000);
}

static void edges(void) {
  CHECK(aus_crash_severity(AUS_HIT_WALL, 2.79, 1000, 0, 0, 0) == 0 && aus_crash_severity(AUS_HIT_WALL, NAN, 1000, 0, 0, 0) == 0);
  AusKnockInput u;
  AusKnock k;
  OK(aus_knock_input_init(&u));
  u.car_velocity_x = 12, u.closing = 4;
  OK(aus_knock_down(&u, &k));
  CHECK(k.hurt && !k.falls && k.damage == 0);
  u.body = AUS_BODY_ILIE;
  OK(aus_knock_down(&u, &k));
  NEAR(k.damage, 5 + 4 * 3.05, 1e-9);
  u.closing = 3;
  OK(aus_knock_down(&u, &k));
  CHECK(!k.hurt);
  OK(aus_merit_init(&merits));
  CHECK(aus_merit_feat(&merits, AUS_FEAT_COUNT, &e) == AUS_ERR_NOT_FOUND && aus_merit_target(AUS_MERIT_COUNT) == 0);
  merits.marks[AUS_MERIT_TAPES] = 5, merits.marks[AUS_MERIT_JOBS] = 500, merits.last = 99;
  OK(aus_merit_restore(&merits));
  CHECK(merits.marks[AUS_MERIT_TAPES] == 5 && merits.marks[AUS_MERIT_JOBS] == 0 && merits.last == 0);
}

int main(int argc, char **argv) {
  original(argc > 1 ? argv[1] : "Tests/sim/original/city.txt");
  circuit(30);
  circuit(60);
  circuit(120);
  edges();
  return finish("city");
}
