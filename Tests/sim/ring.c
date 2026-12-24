/* The three-round bout, against the original and by rule. */
#include "check.h"

static AusBoutState b;
static AusBoutInput in;
static AusFightState s;
static AusFightInput u;
static AusEvents e;
static AusBlow blow;

/* One step as the engine makes it. */
static void step(double dt) {
  AusEvents landed;
  u.bout = 1 + b.live;
  OK(aus_fight_step(&s, &u, &e, dt));
  const AusEvent *contact = find(&e, AUS_EV_CONTACT);
  if (contact && in.clear && in.distance <= contact->value) OK(aus_bout_land(&b, &s, &blow, &landed));
  OK(aus_bout_step(&b, &s, &in, &e, dt));
  u.pressed = 0;
}
static void begin(void) {
  OK(aus_fight_init(&s));
  OK(aus_fight_input_init(&u));
  OK(aus_bout_input_init(&in));
  u.enabled = in.clear = 1;
  OK(aus_bout_begin(&b, &s, &e));
}

static void original(void) {
  FILE *f = fopen("Tests/sim/original/ring.txt", "r");
  CHECK(f != NULL);
  if (!f) return;
  char line[400];
  double dt = 0;
  int steps = 0, ends[4] = {0};
  while (fgets(line, sizeof line, f) && !failures) {
    if (line[0] == '#') {
      sscanf(line, "# dt %lf", &dt);
      continue;
    }
    if (!strncmp(line, "new", 3)) {
      begin();
      b.time = dt; /* The original's clock moves before the first step. */
      b.ready_at = 1.28, b.next_attack = b.ready_at + 0.56;
      continue;
    }
    int heal, combo, heavy;
    unsigned round, result, live;
    double punch, hp, stunned, guard, warning, walk, turn, health, dazed;
    int n = sscanf(line, "%u %u %lf %lf %d %u %u %u %d %d %lf %lf %lf %lf %lf %lf %lf %lf %lf", &u.pressed, &u.held, &in.distance,
                   &in.from_centre, &heal, &round, &result, &live, &combo, &heavy, &punch, &hp, &stunned, &guard, &warning, &walk,
                   &turn, &health, &dazed);
    CHECK(n == 19);
    if (heal) s.health = 100;
    step(dt);
    steps++;
    int before = failures;
    CHECK(b.result == result);
    if (result) {
      ends[result]++;
      CHECK(find(&e, AUS_EV_BOUT_END) && s.health == 100);
      continue;
    }
    CHECK(b.round == round && (int)b.combo == combo && (int)b.heavy == heavy);
    NEAR(b.punch, punch, 1e-6);
    NEAR(b.health, hp, 1e-6);
    NEAR(b.stunned, stunned, 1e-6);
    NEAR(b.guard, guard, 1e-6);
    NEAR(b.warning, warning, 1e-6);
    NEAR(b.walk_speed, walk, 1e-6);
    if (walk > 0) NEAR(b.walk_turn, turn, 1e-6);
    NEAR(s.health, health, 1e-6);
    NEAR(s.stunned, dazed, 1e-6);
    if (failures != before) printf("    at step %d: %s", steps, line);
  }
  fclose(f);
  CHECK(ends[1] && ends[2]);
  printf("  %d steps equal to the original: %d won, %d lost, %d left\n", steps, ends[1], ends[2], ends[3]);
}

/* Plays the bout with a simple habit. `reflex` seconds before contact he guards, below 0 never. */
static double bout(double reflex, int patient, int hz) {
  begin();
  in.distance = 1.3;
  double t = 0;
  for (; t < 400 && !b.result; t += 1.0 / hz) {
    double left = b.punch > 0 && b.punch < (b.heavy ? 0.52 : 0.43) ? ((b.heavy ? 0.52 : 0.43) - b.punch) * b.swing_time : 9;
    if (b.return_at > 0) left = 0;
    u.held = 0;
    if (reflex > 0 && left < reflex) {
      if (!s.guarding) u.pressed = AUS_FIGHT_GUARD;
      u.held = AUS_FIGHT_GUARD;
    } else if (!patient || b.hint == AUS_HINT_COUNTER) {
      u.pressed = u.held = AUS_FIGHT_ATTACK;
    }
    step(1.0 / hz);
  }
  return t;
}

int main(void) {
  original();

  /* Health from the street comes back, whatever happened in the ring. */
  begin();
  CHECK(find(&e, AUS_EV_ROUND) && find(&e, AUS_EV_ROUND)->a == AUS_RIVAL_DORU && b.hint == AUS_HINT_ROUND);
  OK(aus_fight_init(&s));
  s.health = 40;
  OK(aus_bout_begin(&b, &s, &e));
  CHECK(s.health == 100);
  in.distance = 3;
  in.from_centre = 9;
  int steps = 0;
  for (; !b.result; steps++) step(1.0 / 60);
  CHECK(b.result == AUS_BOUT_LEFT && steps >= 78 && steps <= 80 && s.health == 40);

  /* Standing still loses to Doru. Parries and counters alone beat all three. */
  for (int hz = 30; hz <= 120; hz *= 2) {
    begin();
    in.distance = 1.3;
    double t = 0;
    for (; !b.result && t < 100; t += 1.0 / hz) step(1.0 / hz);
    CHECK(b.result == AUS_BOUT_LOST && b.round == AUS_RIVAL_DORU && t > 15 && t < 25);
    double won = bout(0.15, 1, hz);
    CHECK(b.result == AUS_BOUT_WON && s.health == 100);
    if (hz == 60) printf("  idle lost in %.1f s, parry and counter won in %.1f s\n", t, won);
  }
  return finish("ring");
}
