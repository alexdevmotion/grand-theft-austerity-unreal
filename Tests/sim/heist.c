/* Meter theft, escape, checkpoint, reload: story, chase, pocket and car together, as the game runs them.
 *
 * One recorded run is played at 30, 60 and 120 frames a second. The rules and the car keep their
 * own fixed steps, so the three runs must match bit for bit, and the numbers must match
 * Tests/sim/traces/meter-theft.trace. The run also stops at every checkpoint, throws the game away
 * and loads the checkpoint into a new one. */
#include "car.h"

typedef struct {
  AusStoryState story;
  AusPursuitState chase;
  AusPocketState pocket;
  Car car;
  /* One militia car that follows the player's track. */
  double patrol_x, patrol_y, patrol_speed;
  uint32_t driving, transfer, steps;
  double seat;
  double saved_at;
  int stage_events, saves, spotted, lost, escaped, arrests;
} Game;

/* What a save file holds: the campaign, the pocket, the stars and where the car stands. */
typedef struct {
  AusStoryState story;
  AusPocketState pocket;
  int32_t stars;
  uint32_t driving;
  double x, y, yaw;
} Checkpoint;

typedef struct { double at; int act; int arg; } Press;
static const Press presses[] = {{0.5, AUS_ACT_USE, 0}, {1.5, AUS_ACT_TAKE_BILL, 0}, {4, AUS_ACT_USE, 0}};
typedef struct { double at; double throttle, brake, steer; } Keys;
static const Keys keys[] = {{0, 0, 0, 0}, {8, 1, 0, 0}, {15, 1, 0, 1}, {16.1, 1, 0, 0}, {24, 1, 0, -1}, {25, 1, 0, 0},
                            {31, 0, 1, 0}};
#define SECONDS 36
/* Ilie starts with 75 lei. */
#define PURSE 75

static void save(const Game *g, Checkpoint *c) {
  memset(c, 0, sizeof *c);
  c->story = g->story;
  c->pocket = g->pocket;
  c->stars = g->chase.stars;
  c->driving = g->driving;
  c->x = g->car.r.x, c->y = g->car.r.y, c->yaw = g->car.r.yaw;
}

static void load(Game *g, const Checkpoint *c) {
  AusEvents e;
  memset(g, 0, sizeof *g);
  g->car = car(0);
  g->car.u.flags |= AUS_IN_DIGITAL | AUS_IN_BRAKE_REVERSES;
  g->patrol_x = -40;
  if (!c) {
    OK(aus_story_init(&g->story));
    OK(aus_pursuit_init(&g->chase));
    OK(aus_pocket_init(&g->pocket));
    return;
  }
  g->story = c->story;
  g->pocket = c->pocket;
  OK(aus_story_restore(&g->story));
  OK(aus_pocket_restore(&g->pocket));
  OK(aus_pursuit_init(&g->chase));
  OK(aus_pursuit_set_stars(&g->chase, c->stars, &e));
  OK(aus_pursuit_calm(&g->chase, 6));
  g->driving = c->driving;
  g->car.r.x = c->x, g->car.r.y = c->y, g->car.r.yaw = c->yaw;
  g->patrol_x = c->x - 40, g->patrol_y = c->y;
}

static void events(Game *g, const AusEvents *list) {
  AusEvents out;
  for (uint32_t i = 0; i < list->count; i++) {
    const AusEvent *v = &list->items[i];
    switch (v->kind) {
    case AUS_EV_STAGE: g->stage_events++, g->saves++, g->saved_at = g->steps / 60.0; break;
    case AUS_EV_SAVE: g->saves++; break;
    case AUS_EV_PAY: OK(aus_pocket_act(&g->pocket, AUS_POCKET_PAY, v->a, 0, &out)); break;
    case AUS_EV_STARS: OK(aus_pursuit_set_stars(&g->chase, v->a, &out)); break;
    case AUS_EV_CALM: OK(aus_pursuit_calm(&g->chase, v->value)); break;
    case AUS_EV_SPOTTED: g->spotted++; break;
    case AUS_EV_SEARCHING: g->lost++; break;
    case AUS_EV_ESCAPED: g->escaped++; break;
    case AUS_EV_ARREST: g->arrests++; break;
    default: break;
    }
  }
}

static AusStoryWorld world(const Game *g) {
  AusStoryWorld w;
  OK(aus_story_world_init(&w));
  w.driving = g->driving;
  w.in_transfer = g->transfer;
  w.at_marker = !g->driving && g->story.stage <= AUS_STAGE_METER;
  w.stars = g->chase.stars;
  w.ministry_distance = hypot(g->car.r.x, g->car.r.y);
  w.tower_distance = 900;
  w.health = 100;
  return w;
}

/* One rules step and the two car steps that fit in it. */
static void tick(Game *g, double t) {
  AusEvents e;
  AusStoryWorld w = world(g);
  /* The door: open once the pipe is aboard, in the seat 1.7 s later. */
  if (g->story.stage == AUS_STAGE_LOAD && !g->driving) {
    g->transfer = 1;
    g->seat += STEP * 2;
    if (g->seat >= 1.7) g->transfer = 0, g->driving = 1;
  }
  const Keys *k = keys;
  for (size_t i = 0; i < sizeof keys / sizeof *keys; i++)
    if (keys[i].at <= t + 1e-9) k = &keys[i];
  g->car.u.throttle = g->driving ? k->throttle : 0;
  g->car.u.brake = g->driving ? k->brake : 0;
  g->car.u.steer = g->driving ? k->steer : 0;
  if (!g->driving) g->car.u.flags &= ~AUS_IN_IGNITION;
  else g->car.u.flags |= AUS_IN_IGNITION;
  step(&g->car);
  step(&g->car);

  OK(aus_story_step(&g->story, &w, &e, STEP * 2));
  events(g, &e);

  /* The patrol car goes straight for the player with the speed of the plan. */
  AusPatrolPlan plan;
  OK(aus_pursuit_plan(g->chase.stars, g->driving, &plan));
  double dx = g->car.r.x - g->patrol_x, dy = g->car.r.y - g->patrol_y, d = hypot(dx, dy);
  int active = plan.cruisers > 0;
  double want = active ? fmin(plan.cruiser_speed, fmax(0, d - 5) * 1.6) : 0;
  g->patrol_speed += fmax(-9 * STEP * 2, fmin(6 * STEP * 2, want - g->patrol_speed));
  if (d > 0.1) g->patrol_x += dx / d * g->patrol_speed * STEP * 2, g->patrol_y += dy / d * g->patrol_speed * STEP * 2;

  AusPursuitInput in;
  OK(aus_pursuit_input_init(&in));
  double c = cos(g->car.r.yaw), s = sin(g->car.r.yaw);
  in.driving = g->driving;
  in.in_transfer = g->transfer;
  in.stage = g->story.stage;
  in.pursuers = active;
  in.nearest_car = active ? d : 1e4;
  in.x = g->car.r.x, in.y = g->car.r.y;
  in.velocity_x = g->car.r.velocity_x * c - g->car.r.velocity_y * s;
  in.velocity_y = g->car.r.velocity_x * s + g->car.r.velocity_y * c;
  double speed = hypot(in.velocity_x, in.velocity_y);
  in.seen = active && aus_pursuit_can_see(AUS_UNIT_CRUISER, g->chase.stars, g->driving, d, 1) == 1;
  in.pressure = active ? aus_pursuit_pressure(AUS_UNIT_CRUISER, g->chase.stars, g->driving, d, speed, 4) : 0;
  OK(aus_pursuit_step(&g->chase, &in, &e, STEP * 2));
  events(g, &e);
  g->steps++;
}

#define COLUMNS 11
static const double tolerance[COLUMNS] = {0.001, 0, 0, 0, 0, 0.3, 0, 1, 1, 0.005, 0.03};
static void sample(const Game *g, double *row) {
  double now[COLUMNS] = {g->steps / 60.0, g->story.stage, g->chase.stars, g->chase.searching, g->pocket.lei, kmh(&g->car),
                         g->car.o.gear, hypot(g->car.r.x, g->car.r.y),
                         hypot(g->car.r.x - g->patrol_x, g->car.r.y - g->patrol_y), g->chase.pressure, g->chase.escape};
  memcpy(row, now, sizeof now);
}

/* Plays the tape. The frame loop only decides how many fixed steps are due. With `reload`, every
 * checkpoint replaces the running story, pocket and stars with their loaded copy. */
static Game play(int fps, FILE *trace, int update, int reload) {
  Game g;
  load(&g, NULL);
  size_t next = 0;
  int total = SECONDS * 60, off = 0;
  char line[256];
  for (int frame = 1; (int)g.steps < total; frame++) {
    while (next < sizeof presses / sizeof *presses && presses[next].at <= (frame - 1) / (double)fps + 1e-9) {
      AusEvents e;
      AusStoryWorld w = world(&g);
      OK(aus_story_act(&g.story, &w, (uint32_t)presses[next].act, presses[next].arg, 0, &e));
      events(&g, &e);
      next++;
    }
    for (int due = (int)((int64_t)frame * 60 / fps); (int)g.steps < due && (int)g.steps < total;) {
      int before = g.saves;
      tick(&g, g.steps / 60.0);
      if (reload && g.saves != before) {
        AusStoryState story = g.story;
        AusPocketState pocket = g.pocket;
        OK(aus_story_restore(&story));
        OK(aus_pocket_restore(&pocket));
        /* Nothing in a sound checkpoint needs repair. */
        CHECK(!memcmp(&pocket, &g.pocket, sizeof pocket));
        g.story = story;
        g.pocket = pocket;
      }
      if (!trace || g.steps % 30) continue;
      double now[COLUMNS], was[COLUMNS] = {0};
      sample(&g, now);
      if (update) {
        fprintf(trace, "%.1f %.0f %.0f %.0f %.0f %.2f %.0f %.2f %.2f %.4f %.3f\n", now[0], now[1], now[2], now[3], now[4],
                now[5], now[6], now[7], now[8], now[9], now[10]);
        continue;
      }
      char *at = fgets(line, sizeof line, trace) ? line : NULL;
      for (int i = 0; at && i < COLUMNS; i++) was[i] = strtod(at, &at);
      for (int i = 0; i < COLUMNS && !off; i++) {
        checks++;
        if (fabs(now[i] - was[i]) <= tolerance[i]) continue;
        failures++;
        off = 1;
        printf("  FAIL meter-theft at %.1f s, %d fps: column %d is %.4f, the trace has %.4f\n", now[0], fps, i + 1, now[i], was[i]);
      }
    }
  }
  return g;
}

static FILE *trace(const char *mode) {
  FILE *f = fopen("Tests/sim/traces/meter-theft.trace", mode);
  char line[256];
  if (!f) { CHECK(!"trace"); return NULL; }
  if (mode[0] == 'w') fputs("# seconds stage stars searching lei km/h gear from-ministry patrol-gap pressure escape\n", f);
  else CHECK(fgets(line, sizeof line, f) != NULL);
  return f;
}

int main(int argc, char **argv) {
  load_fleet();
  if (argc > 1 && !strcmp(argv[1], "--update")) {
    FILE *f = trace("w");
    if (f) play(60, f, 1, 0), fclose(f);
  }
  Game runs[3];
  for (int i = 0; i < 3; i++) {
    FILE *f = trace("r");
    runs[i] = play(30 << i, f, 0, 0);
    if (f) fclose(f);
    CHECK(!memcmp(&runs[i].story, &runs[0].story, sizeof runs[0].story));
    CHECK(!memcmp(&runs[i].chase, &runs[0].chase, sizeof runs[0].chase));
    CHECK(!memcmp(&runs[i].pocket, &runs[0].pocket, sizeof runs[0].pocket));
    CHECK(!memcmp(&runs[i].car.r, &runs[0].car.r, sizeof runs[0].car.r));
    CHECK(!memcmp(&runs[i].car.s, &runs[0].car.s, sizeof runs[0].car.s));
  }
  const Game *g = &runs[0];
  printf("  bill to registry in %.1f s, %d lei, %d saves, contact lost %d times, %d stars left\n", g->saved_at, g->pocket.lei,
         g->saves, g->lost, g->chase.stars);
  CHECK(g->story.stage == AUS_STAGE_ALEX);
  CHECK(g->pocket.lei == PURSE + 45); /* Mara's petrol money, once. */
  CHECK(g->arrests == 0 && g->escaped == 1 && g->chase.stars == 0);
  CHECK(g->story.fines == 0 && g->stage_events == 4);

  Game again = play(60, NULL, 0, 1);
  CHECK(again.story.stage == g->story.stage && again.pocket.lei == g->pocket.lei && again.saves == g->saves);
  NEAR(again.story.clock, g->story.clock, 1e-9);

  /* Quit in the middle of the escape, start the game again and finish from the checkpoint. */
  Game first;
  load(&first, NULL);
  for (size_t i = 0; i < sizeof presses / sizeof *presses; i++) {
    AusEvents e;
    AusStoryWorld w = world(&first);
    OK(aus_story_act(&first.story, &w, (uint32_t)presses[i].act, presses[i].arg, 0, &e));
    events(&first, &e);
  }
  for (int i = 0; i < 12 * 60; i++) tick(&first, i / 60.0);
  CHECK(first.story.stage == AUS_STAGE_ESCAPE && first.chase.stars == 1 && first.driving);
  Checkpoint file;
  save(&first, &file);
  Game second;
  load(&second, &file);
  CHECK(second.story.stage == AUS_STAGE_ESCAPE && second.chase.stars == 1 && second.pocket.lei == PURSE);
  CHECK(second.story.clock == first.story.clock);
  for (int i = 0; i < 60 * 60 && second.story.stage == AUS_STAGE_ESCAPE; i++) tick(&second, 8 + i / 60.0);
  CHECK(second.story.stage == AUS_STAGE_ALEX && second.pocket.lei == PURSE + 45 && second.arrests == 0);
  /* The later checkpoint does not pay twice. */
  save(&second, &file);
  Game third;
  load(&third, &file);
  for (int i = 0; i < 600; i++) tick(&third, 60 + i / 60.0);
  CHECK(third.story.stage == AUS_STAGE_ALEX && third.pocket.lei == PURSE + 45);

  /* Stop on the road instead: the patrol closes in and seven seconds later Ilie is caught. */
  save(&first, &file);
  Game caught;
  load(&caught, &file);
  AusEvents e;
  int at = 0;
  for (; at < 60 * 60 && !caught.arrests; at++) tick(&caught, 0);
  printf("  parked car: caught after %.1f s\n", at / 60.0);
  CHECK(caught.arrests == 1 && at > 60 * (6 + 7) && at < 60 * 25);
  AusStoryWorld w = world(&caught);
  OK(aus_story_act(&caught.story, &w, AUS_ACT_DETAINED, 0, 0, &e));
  OK(aus_pursuit_detained(&caught.chase, caught.story.stage, &e));
  CHECK(caught.story.fines == 1 && caught.chase.stars == 0 && caught.pocket.lei == PURSE);
  CHECK(caught.story.stage == AUS_STAGE_ESCAPE);
  return finish("heist");
}
