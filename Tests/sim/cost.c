/* What a call costs, and that nothing is left behind by many short lives. */
#include "car.h"
#include "check.h"
#include <malloc/malloc.h>
#include <pthread.h>
#include <time.h>

static double now(void) {
  struct timespec t;
  clock_gettime(CLOCK_MONOTONIC, &t);
  return t.tv_sec * 1e6 + t.tv_nsec * 1e-3;
}
static size_t heap(void) {
  malloc_statistics_t all;
  malloc_zone_statistics(NULL, &all);
  return all.size_in_use;
}
/* Mean and slowest thousand, in microseconds a call. The limit is loose: it only catches disasters. */
#define COST(name, limit, call) \
  do { \
    double worst_ = 0, start_ = now(); \
    for (int k_ = 0; k_ < 100; k_++) { \
      double from_ = now(); \
      for (int i = 0; i < 1000; i++) OK(call); \
      double took_ = (now() - from_) / 1000; \
      if (took_ > worst_) worst_ = took_; \
    } \
    double mean_ = (now() - start_) / 100000; \
    printf("  %-34s %7.3f us, slowest thousand %7.3f\n", name, mean_, worst_); \
    CHECK(mean_ < (limit)); \
  } while (0)

static void costs(void) {
  AusEvents e;
  AusStoryState story;
  AusStoryWorld world;
  AusPursuitState chase;
  AusPursuitInput seen;
  AusFireState fire;
  AusFireInput officers;
  AusFightState fight;
  AusFightInput keys;
  AusBoutState bout;
  AusBoutInput ring;
  AusPocketState pocket;
  AusPassState pass;
  AusPaceNote note;
  AusSundayState sunday;
  AusSundayInput road;
  AusFoeState foe;
  AusFoeInput near;
  AusBrawlState brawl;
  AusPackState pack;
  AusPackInput quarry;
  AusBearInput senses[AUS_BEAR_PACK];
  AusBearState bears[AUS_BEAR_PACK] = {0};
  AusChessState chess;
  AusJobsState jobs;
  AusTripState trip;
  AusCityState city;
  AusMeritState merits;
  AusMeritInput look;
  OK(aus_story_init(&story));
  OK(aus_story_world_init(&world));
  OK(aus_pursuit_init(&chase));
  OK(aus_pursuit_input_init(&seen));
  OK(aus_pursuit_set_stars(&chase, 5, &e));
  seen.seen = 1, seen.pursuers = 5;
  OK(aus_fire_init(&fire));
  OK(aus_fire_input_init(&officers));
  OK(aus_fight_init(&fight));
  OK(aus_fight_input_init(&keys));
  keys.enabled = 1, keys.held = AUS_FIGHT_ATTACK;
  OK(aus_pocket_init(&pocket));
  OK(aus_pass_begin(AUS_COURSE_FULL, &pass));
  OK(aus_sunday_begin(0, 0, 100, &sunday, &e));
  OK(aus_sunday_input_init(&road));
  road.driving = 1;
  OK(aus_foe_init(AUS_TARGET_OFFICER, &foe));
  OK(aus_foe_input_init(&near));
  OK(aus_brawl_init(7, &brawl));
  double dt = 1.0 / AUS_RULES_HZ;
  COST("story step", 20, aus_story_step(&story, &world, &e, dt));
  COST("pursuit step", 20, aus_pursuit_step(&chase, &seen, &e, dt));
  COST("officers' pistols step", 20, aus_fire_step(&fire, &officers, &e, dt));
  COST("player fight step", 20, aus_fight_step(&fight, &keys, &e, dt));
  COST("one opponent step", 20, aus_foe_step(&foe, &near, &brawl, &e, dt));
  OK(aus_bout_input_init(&ring));
  OK(aus_bout_begin(&bout, &fight, &e));
  COST("ring step", 20, aus_bout_step(&bout, &fight, &ring, &e, dt));
  COST("petrol run step", 20, aus_sunday_step(&sunday, &road, &e, dt));
  COST("mountain rally step", 20, aus_pass_step(&pass, pass.start, 0, &e, dt));
  COST("pace note", 20, aus_pass_note(&pass, 20, &note));
  OK(aus_jobs_init(&jobs));
  OK(aus_trip_init(&trip));
  OK(aus_city_init(&city));
  OK(aus_merit_init(&merits));
  OK(aus_merit_input_init(&look));
  COST("a look at all achievements", 20, aus_merit_observe(&merits, &story, &pocket, &jobs, &trip, &city, &look, &e));
  OK(aus_pack_init(&pack));
  OK(aus_pack_input_init(&quarry));
  for (uint32_t i = 0; i < AUS_BEAR_PACK; i++) {
    OK(aus_bear_input_init(&senses[i]));
    OK(aus_bear_wake(&pack, i, i, i * 40, 0, &bears[i]));
  }
  COST("whole pack of bears step", 50, aus_pack_step(&pack, &quarry, senses, AUS_BEAR_PACK, bears, AUS_BEAR_PACK, dt));
  /* The search for mate in two runs once at the press of a button. */
  double asked = now();
  OK(aus_chess_begin(2, &chess));
  OK(aus_chess_assist(&chess));
  asked = now() - asked;
  printf("  %-34s %7.0f us once\n", "chess hint, mate in two", asked);
  CHECK(asked < 50000);
  COST("refused call (trap)", 50, aus_story_step(NULL, &world, &e, dt) == AUS_TRAPPED ? AUS_OK : AUS_ERR_ARGUMENT);
}

/* A drive from the file to the scrapyard. */
static AusVehicleState life(int32_t style) {
  Car c = car(style);
  c.u.throttle = 1;
  for (int i = 0; i < 60; i++) step(&c);
  return c.s;
}
static AusVehicleState first[31];
static int wrong;
static void *driver(void *arg) {
  int style = (int)(intptr_t)arg % 31;
  AusVehicleState s = life(style);
  if (memcmp(&s, &first[style], sizeof s)) __atomic_fetch_add(&wrong, 1, __ATOMIC_RELAXED);
  return NULL;
}

int main(void) {
  costs();
  load_fleet();
  for (int i = 0; i < 31; i++) first[i] = life(i);
  size_t before = heap();
  double start = now();
  for (int i = 0; i < 3100; i++) {
    AusVehicleState s = life(i % 31);
    CHECK(!memcmp(&s, &first[i % 31], sizeof s));
  }
  double took = now() - start;
  long grown = (long)heap() - (long)before;
  printf("  3100 cars loaded, driven and dropped: %.0f us each, heap grew %ld bytes\n", took / 3100, grown);
  CHECK(grown < 65536);
  /* The same on threads that end, as in a restart of the game. */
  pthread_t t[8];
  before = heap();
  for (int round = 0; round < 125; round++) {
    for (int i = 0; i < 8; i++) pthread_create(&t[i], NULL, driver, (void *)(intptr_t)(round * 8 + i));
    for (int i = 0; i < 8; i++) pthread_join(t[i], NULL);
  }
  grown = (long)heap() - (long)before;
  printf("  1000 threads with a car each: heap grew %ld bytes\n", grown);
  CHECK(wrong == 0 && grown < 65536);
  return finish("cost");
}
