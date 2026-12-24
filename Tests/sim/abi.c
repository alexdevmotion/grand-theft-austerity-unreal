/* The boundary itself: versions, errors, traps, threads. */
#include "check.h"
#include <pthread.h>

static void *worker(void *arg) {
  AusStoryState *s = arg;
  AusStoryWorld w;
  AusEvents e;
  OK(aus_story_world_init(&w));
  OK(aus_events_init(&e));
  for (int i = 0; i < 60 * 60; i++) OK(aus_story_step(s, &w, &e, 1.0 / AUS_RULES_HZ));
  return NULL;
}

int main(void) {
  CHECK(aus_abi_version() == AUS_ABI_VERSION);
  CHECK(aus_abi_minor() == AUS_ABI_MINOR);

  AusStoryState s;
  AusStoryWorld w;
  AusEvents e;
  OK(aus_story_init(&s));
  OK(aus_story_world_init(&w));
  OK(aus_events_init(&e));
  CHECK(s.size == sizeof s && s.version == AUS_ABI_VERSION && s.panel == -1);

  /* Refusals leave the caller's memory alone. */
  AusStoryState before = s;
  CHECK(aus_story_step(&s, &w, &e, 0.0) == AUS_ERR_ARGUMENT);
  CHECK(aus_story_step(&s, &w, &e, 1.0) == AUS_ERR_ARGUMENT);
  CHECK(aus_story_step(&s, &w, &e, NAN) == AUS_ERR_ARGUMENT);
  CHECK(aus_story_act(&s, &w, 9999, 0, 0, &e) == AUS_ERR_ARGUMENT);
  AusStoryState stale = s;
  stale.version = 7;
  CHECK(aus_story_step(&stale, &w, &e, 1.0 / 60) == AUS_ERR_VERSION);
  CHECK(!memcmp(&s, &before, sizeof s));

  /* Traps: NULL, overlapping pointers, an overflowing counter. The library stays usable. */
  CHECK(aus_story_step(NULL, &w, &e, 1.0 / 60) == AUS_TRAPPED);
  CHECK(aus_rt_last_trap_code() != 0);
  CHECK(aus_story_step(&s, (const AusStoryWorld *)&s, &e, 1.0 / 60) == AUS_TRAPPED);
  AusStoryState full = s;
  full.fines = UINT32_MAX;
  AusStoryState untouched = full;
  CHECK(aus_story_act(&full, &w, AUS_ACT_DETAINED, 0, 0, &e) == AUS_TRAPPED);
  CHECK(aus_rt_last_trap_code() != 0);
  CHECK(!memcmp(&full, &untouched, sizeof full));
  OK(aus_story_step(&s, &w, &e, 1.0 / 60));
  CHECK(aus_rt_last_trap_code() == 0);
  for (int i = 0; i < 100000; i++) CHECK(aus_story_step(NULL, &w, &e, 1.0 / 60) == AUS_TRAPPED);
  OK(aus_story_step(&s, &w, &e, 1.0 / 60));

  /* The same steps on another thread give the same bytes. */
  AusStoryState here, there;
  OK(aus_story_init(&here));
  OK(aus_story_init(&there));
  pthread_t t;
  pthread_create(&t, NULL, worker, &there);
  pthread_join(t, NULL);
  worker(&here);
  CHECK(!memcmp(&here, &there, sizeof here));
  return finish("abi");
}
