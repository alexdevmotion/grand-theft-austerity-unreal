/* Fists, guard, dodge, belt and health, against the original and by rule. */
#include "check.h"

static AusFightState s;
static AusFightInput u;
static AusFightView v;
static AusFoeState foe;
static AusFoeInput near_foe;
static AusBrawlState brawl;
static AusBlow blow;
static AusEvents e;

static void begin(uint32_t kind) {
  OK(aus_fight_init(&s));
  OK(aus_fight_input_init(&u));
  OK(aus_foe_init(kind, &foe));
  OK(aus_foe_input_init(&near_foe));
  OK(aus_brawl_init(24, &brawl));
  u.enabled = 1;
  u.owned = 0xff;
  u.flares = 4;
}
/* One step. A contact lands on the foe when `reach`. */
static int hits;
static void step(double dt, int reach) {
  AusEvents other;
  OK(aus_fight_step(&s, &u, &e, dt));
  if (find(&e, AUS_EV_CONTACT) && reach) {
    OK(aus_fight_land(&s, foe.kind, &blow));
    OK(aus_foe_hit(&foe, &blow, 0, &other));
    hits++;
  }
  u.pressed = 0;
  u.select = -1;
  u.cycle = 0;
}
static void run(double seconds) {
  for (int i = 0; i < (int)lround(seconds * 60); i++) step(1.0 / 60, 1);
}
static void press(uint32_t button) { u.pressed |= button; }

/* The same buttons as in original/fight.mjs, one line per step. */
static void original(void) {
  FILE *f = fopen("Tests/sim/original/fight.txt", "r");
  CHECK(f != NULL);
  if (!f) return;
  char line[400];
  double dt = 0;
  int steps = 0, wrong = 0;
  begin(AUS_TARGET_OFFICER);
  s.immune = -5; /* the original counts from its start */
  while (fgets(line, sizeof line, f)) {
    if (line[0] == '#') {
      sscanf(line, "# dt %lf", &dt);
      continue;
    }
    int near, hit, slot, combo, riposte, pulse, scatter, arc, spray;
    double loss, punch, dodge, guard, aim, health, wait;
    int n = sscanf(line, "%u %u %d %d %u %d %u %d %lf %lf %lf %lf %lf %lf %d %d %d %d %d %d %d %lf", &u.pressed, &u.held,
                   &u.select, &u.cycle, &u.airborne, &near, &u.flares, &hit, &loss, &punch, &dodge, &guard, &aim, &health,
                   &slot, &combo, &riposte, &pulse, &scatter, &arc, &spray, &wait);
    CHECK(n == 22);
    if (hit == 1) OK(aus_fight_defend(&s, loss, 0, &e));
    if (hit == 2) OK(aus_fight_defend(&s, loss, 3.1, &e));
    if (hit == 3) OK(aus_fight_hurt(&s, loss, 1, &e));
    foe.health = 100;
    foe.out = 0;
    AusFightInput keep = u;
    step(dt, near);
    steps++;
    OK(aus_fight_view(&s, &keep, &v));
    uint32_t in_hand = s.slot >= AUS_SLOT_SIGNAL ? s.slot : s.emitter;
    double left = in_hand == AUS_SLOT_SIGNAL ? fmin(1.65, s.reload[5]) : s.reload[in_hand];
    int same = fabs(s.punch - punch) < 1e-6 && fabs(s.dodge - dodge) < 1e-6 && fabs(s.guard - guard) < 1e-6 &&
               fabs(s.aim - aim) < 1e-6 && fabs(s.health - health) < 1e-6 && (int)s.combo == combo &&
               (int)v.riposte == riposte && (int)s.ammo[1] == pulse && (int)s.ammo[2] == scatter &&
               (int)s.ammo[3] == arc && (int)s.ammo[7] == spray && fabs(left - wait) < 1e-6 &&
               (slot == 0 || slot == (int)v.slot);
    checks++;
    if (!same && !wrong++) {
      failures++;
      printf("  FAIL differs from the original at step %d:\n    %s", steps, line);
      printf("    punch %.9g dodge %.9g guard %.9g aim %.9g health %.9g slot %u combo %u riposte %u ammo %u %u %u %u wait %.9g\n",
             s.punch, s.dodge, s.guard, s.aim, s.health, v.slot, s.combo, v.riposte, s.ammo[1], s.ammo[2], s.ammo[3],
             s.ammo[7], left);
    }
    if (wrong) break;
  }
  fclose(f);
  printf("  %d steps with random buttons follow the original\n", steps - wrong);
}


/* Punch, wait for contact, and read what the officer has left. */
static double after(int blows, uint32_t slot, uint32_t button) {
  begin(AUS_TARGET_OFFICER);
  u.select = (int)slot;
  step(1.0 / 60, 1);
  for (int i = 0; i < blows; i++) {
    press(button);
    int was = hits;
    for (int n = 0; n < 60 && hits == was; n++) step(1.0 / 60, 1);
  }
  return foe.health;
}
static void blows(void) {
  NEAR(after(1, AUS_SLOT_FISTS, AUS_FIGHT_ATTACK), 55, 0);
  NEAR(after(2, AUS_SLOT_FISTS, AUS_FIGHT_ATTACK), 23, 0);
  NEAR(after(3, AUS_SLOT_FISTS, AUS_FIGHT_ATTACK), 0, 0);
  CHECK(foe.out == 1);
  NEAR(after(1, AUS_SLOT_FISTS, AUS_FIGHT_HEAVY), 27, 0);
  CHECK(blow.kind == AUS_BLOW_HEAVY && blow.more == 0 && blow.crime == (int)AUS_CRIME_ASSAULT_OFFICER);
  NEAR(after(1, AUS_SLOT_SPANNER, AUS_FIGHT_ATTACK), 43, 0);
  NEAR(after(1, AUS_SLOT_SPANNER, AUS_FIGHT_HEAVY), 7, 0);
  CHECK(blow.kind == AUS_BLOW_SWEEP && blow.more == 2);
  OK(aus_foe_init(AUS_TARGET_OFFICER, &foe));
  OK(aus_foe_hit(&foe, &blow, 1, &e));
  NEAR(foe.health, 47, 0);
  NEAR(blow.more_force, 6.28 * 1.2 * 0.67, 1e-9);

  /* Someone who matters to the story staggers and stays up. A bear shrugs most of it off. */
  OK(aus_foe_init(AUS_TARGET_FRIEND, &foe));
  for (int i = 0; i < 9; i++) OK(aus_foe_hit(&foe, &blow, 0, &e));
  CHECK(foe.health == 1 && foe.out == 0 && foe.stunned > 0);
  OK(aus_fight_shot(AUS_SLOT_BOW, 1, AUS_TARGET_BEAR, 0, &blow));
  OK(aus_foe_init(AUS_TARGET_BEAR, &foe));
  OK(aus_foe_hit(&foe, &blow, 0, &e));
  CHECK(foe.out == 1 && blow.crime == -1);
  OK(aus_fight_shot(AUS_SLOT_BOW, 0, AUS_TARGET_BEAR, 0, &blow));
  OK(aus_foe_init(AUS_TARGET_BEAR, &foe));
  OK(aus_foe_hit(&foe, &blow, 0, &e));
  NEAR(foe.health, 38.4, 1e-9);
}

static void emitters(void) {
  static const struct { uint32_t slot, part; double damage; } table[] = {
    {AUS_SLOT_PULSE, 0, 57}, {AUS_SLOT_SCATTER, 0, 86}, {AUS_SLOT_SCATTER, 1, 64}, {AUS_SLOT_SCATTER, 2, 49},
    {AUS_SLOT_ARC, 0, 48},   {AUS_SLOT_ARC, 1, 40},     {AUS_SLOT_ARC, 2, 34},
  };
  for (size_t i = 0; i < sizeof table / sizeof *table; i++) {
    OK(aus_fight_shot(table[i].slot, table[i].part, AUS_TARGET_OFFICER, 0, &blow));
    NEAR(blow.damage, table[i].damage, 0);
  }
  /* Holding the trigger empties a Pulse in 2.5 s and recharges it by itself. */
  begin(AUS_TARGET_OFFICER);
  u.select = AUS_SLOT_PULSE;
  step(1.0 / 60, 0);
  u.held = AUS_FIGHT_ATTACK;
  press(AUS_FIGHT_ATTACK);
  int fired = 0, first = -1, last = 0, loaded = -1;
  for (int i = 0; i < 240 && loaded < 0; i++) {
    step(1.0 / 60, 0);
    if (find(&e, AUS_EV_LOADED)) loaded = i;
    else if (find(&e, AUS_EV_FIRE)) fired++, last = i, first = first < 0 ? i : first;
  }
  CHECK(fired == 12 && first == 0);
  NEAR(last / 60.0, 11 * 0.225, 0.2);
  NEAR((loaded - last) / 60.0, 1.36, 0.02);
  /* The signal pistol fires once per squeeze, only with a flare. */
  begin(AUS_TARGET_OFFICER);
  u.select = AUS_SLOT_SIGNAL;
  step(1.0 / 60, 0);
  u.held = AUS_FIGHT_ATTACK;
  press(AUS_FIGHT_ATTACK);
  fired = 0;
  for (int i = 0; i < 300; i++) {
    step(1.0 / 60, 0);
    if (find(&e, AUS_EV_FIRE)) fired++;
  }
  CHECK(fired == 1);
  u.flares = 0;
  press(AUS_FIGHT_ATTACK);
  step(1.0 / 60, 0);
  CHECK(find(&e, AUS_EV_EMPTY) && !find(&e, AUS_EV_FIRE));
  OK(aus_fight_shot(AUS_SLOT_SIGNAL, 0, AUS_TARGET_OFFICER, 0, &blow));
  NEAR(blow.stun, 4.2, 1e-9);
  CHECK(blow.damage == 0 && blow.crime == -1);
  OK(aus_fight_shot(AUS_SLOT_SIGNAL, 0, AUS_TARGET_OFFICER, 11.6, &blow));
  CHECK(blow.stun == 0);
  OK(aus_fight_shot(AUS_SLOT_SIGNAL, 0, AUS_TARGET_PASSER_BY, 1, &blow));
  CHECK(blow.stun == 0);
}

static void defence(void) {
  /* The window is 0.23 s before contact, and needs its own press. */
  for (int lead = 0; lead <= 30; lead++) {
    begin(AUS_TARGET_OFFICER);
    u.held = AUS_FIGHT_GUARD;
    press(AUS_FIGHT_GUARD);
    for (int i = 0; i < lead; i++) step(1.0 / 60, 0);
    if (!lead) step(1.0 / 6000, 0);
    OK(aus_fight_defend(&s, 16, 0.4, &e));
    if (lead / 60.0 < 0.229) {
      CHECK(find(&e, AUS_EV_PARRY) && s.health == 100);
      NEAR(find(&e, AUS_EV_EASE)->value, 0.3, 0);
    } else {
      CHECK(find(&e, AUS_EV_BLOCK) && s.health == 97);
    }
  }
  begin(AUS_TARGET_OFFICER);
  u.held = AUS_FIGHT_GUARD;
  press(AUS_FIGHT_GUARD);
  step(1.0 / 60, 0);
  OK(aus_fight_defend(&s, 16, 2.4, &e)); /* from behind */
  CHECK(find(&e, AUS_EV_HURT) && s.health == 84);
  /* A parry opens a counter that all but finishes an officer. */
  begin(AUS_TARGET_OFFICER);
  press(AUS_FIGHT_GUARD);
  u.held = AUS_FIGHT_GUARD;
  step(1.0 / 60, 1);
  OK(aus_fight_defend(&s, 16, 0, &e));
  OK(aus_foe_parried(&foe));
  NEAR(foe.stunned, 1.06, 0);
  u.held = 0;
  press(AUS_FIGHT_ATTACK);
  run(0.3);
  CHECK(blow.kind == AUS_BLOW_COUNTER && foe.health == 1);
  /* Six blows of 16 leave 4. The seventh puts Ilie on the ground, and the neighbours come. */
  begin(AUS_TARGET_OFFICER);
  for (int i = 0; i < 6; i++) {
    OK(aus_fight_defend(&s, 16, 0, &e));
    OK(aus_fight_defend(&s, 16, 0, &e)); /* no second hit inside 0.9 s */
    run(0.95);
  }
  CHECK(s.health == 4);
  OK(aus_fight_defend(&s, 16, 0, &e));
  CHECK(find(&e, AUS_EV_DOWN) && s.health == 0);
  int frames = 0;
  while (!find(&e, AUS_EV_RESCUED) && frames < 600) step(1.0 / 60, 0), frames++;
  NEAR(frames / 60.0, AUS_DOWN_SECONDS, 0.04);
  CHECK(s.health == 100);
  /* Health returns 5.9 s after a blow, at 7.5 a second. */
  begin(AUS_TARGET_OFFICER);
  OK(aus_fight_hurt(&s, 40, 0, &e));
  run(5.8);
  CHECK(s.health == 60);
  run(2.1);
  NEAR(s.health, 75, 0.3);
}

/* An officer against someone who stands still, and against someone who parries every blow. */
static void officer(void) {
  for (int parries = 0; parries < 2; parries++) {
    begin(AUS_TARGET_OFFICER);
    near_foe.can_strike = 1;
    near_foe.stars = 2;
    near_foe.distance = 1.3;
    int thrown = 0, landed = 0, frame = 0, wind = -1;
    for (; frame < 60 * 60 && s.health > 0; frame++) {
      AusEvents other;
      if (wind > 0 && --wind == 0 && parries) press(AUS_FIGHT_GUARD), u.held = AUS_FIGHT_GUARD;
      step(1.0 / 60, 0);
      OK(aus_brawl_step(&brawl, 1.0 / 60));
      OK(aus_foe_step(&foe, &near_foe, &brawl, &e, 1.0 / 60));
      if (find(&e, AUS_EV_FOE_SWING)) {
        thrown++;
        NEAR(find(&e, AUS_EV_FOE_SWING)->value, 0.348, 0.001);
        wind = 12;
      }
      if (find(&e, AUS_EV_FOE_CONTACT)) {
        landed++;
        OK(aus_fight_defend(&s, find(&e, AUS_EV_FOE_CONTACT)->value, 0, &other));
        if (parries) CHECK(find(&other, AUS_EV_PARRY));
        if (find(&other, AUS_EV_PARRY)) OK(aus_foe_parried(&foe));
        u.held = 0;
      }
    }
    printf("  officer against %s: %d blows, %d landed, %.0f s\n", parries ? "parries" : "nobody home", thrown, landed,
           frame / 60.0);
    CHECK(parries ? s.health == 100 && thrown > 20 : landed == 7 && frame / 60.0 > 9 && frame / 60.0 < 16);
  }
  /* Four of them share one window: never two blows within 0.85 s at two stars. */
  AusFoeState four[4];
  OK(aus_brawl_init(3, &brawl));
  for (int i = 0; i < 4; i++) OK(aus_foe_init(AUS_TARGET_OFFICER, &four[i]));
  int last = -1000, thrown = 0;
  for (int f = 0; f < 60 * 30; f++) {
    OK(aus_brawl_step(&brawl, 1.0 / 60));
    for (int i = 0; i < 4; i++) {
      OK(aus_foe_step(&four[i], &near_foe, &brawl, &e, 1.0 / 60));
      if (!find(&e, AUS_EV_FOE_SWING)) continue;
      CHECK(f - last >= 51);
      last = f;
      thrown++;
    }
  }
  CHECK(thrown > 28 && thrown <= 36);
  /* Once down, an officer neither hits nor gets up. */
  OK(aus_fight_shot(AUS_SLOT_SCATTER, 0, AUS_TARGET_OFFICER, 0, &blow));
  OK(aus_foe_hit(&four[0], &blow, 0, &e));
  NEAR(find(&e, AUS_EV_EASE)->value, 0.12, 0);
  OK(aus_foe_hit(&four[0], &blow, 0, &e));
  CHECK(find(&e, AUS_EV_FOE_DOWN) && find(&e, AUS_EV_EASE)->value == 0.36);
  for (int f = 0; f < 600; f++) {
    OK(aus_brawl_step(&brawl, 1.0 / 60));
    OK(aus_foe_step(&four[0], &near_foe, &brawl, &e, 1.0 / 60));
    CHECK(e.count == 0);
  }
  CHECK(four[0].down == 1 && four[0].out == 1);
}

static void doors_closed(void) {
  /* In a panel nothing starts, but charges and health return. */
  begin(AUS_TARGET_OFFICER);
  OK(aus_fight_hurt(&s, 50, 0, &e));
  s.ammo[1] = 0;
  s.reload[1] = 1.36;
  u.enabled = 0;
  u.held = 0xff;
  for (int i = 0; i < 900; i++) {
    press(0xff);
    step(1.0 / 60, 1);
    CHECK(!find(&e, AUS_EV_SWING) && !find(&e, AUS_EV_FIRE) && !find(&e, AUS_EV_DODGE));
  }
  CHECK(s.health == 100 && s.ammo[1] == 12);
  /* What is not owned cannot be drawn. The wheel skips it. The ring takes everything away. */
  begin(AUS_TARGET_OFFICER);
  u.owned = 1u << AUS_SLOT_PULSE | 1u << AUS_SLOT_SCATTER | 1u << AUS_SLOT_ARC;
  u.select = AUS_SLOT_SPANNER;
  step(1.0 / 60, 0);
  CHECK(s.slot == AUS_SLOT_FISTS);
  u.cycle = -1;
  step(1.0 / 60, 0);
  CHECK(s.slot == AUS_SLOT_ARC);
  u.bout = 2;
  step(1.0 / 60, 0);
  CHECK(s.slot == AUS_SLOT_FISTS && find(&e, AUS_EV_SLOT));
  /* Wrong structs and numbers are refused and change nothing. */
  AusFightState copy = s;
  CHECK(aus_fight_step(&s, &u, &e, 0.2) == AUS_ERR_ARGUMENT);
  CHECK(aus_fight_defend(&s, NAN, 0, &e) == AUS_ERR_ARGUMENT);
  CHECK(aus_fight_land(&s, 99, &blow) == AUS_ERR_NOT_FOUND);
  CHECK(aus_fight_step(NULL, &u, &e, 0.01) == AUS_TRAPPED);
  CHECK(!memcmp(&copy, &s, sizeof s));
  s.version = 9;
  CHECK(aus_fight_step(&s, &u, &e, 0.01) == AUS_ERR_VERSION);
}

int main(void) {
  original();
  blows();
  emitters();
  defence();
  officer();
  doors_closed();
  return finish("fight");
}
