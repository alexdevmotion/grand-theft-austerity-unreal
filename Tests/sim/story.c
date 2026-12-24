/* The campaign from the bill to the water, with the numbers of the original's campaign test. */
#include "check.h"

static AusStoryState s;
static AusStoryWorld w;
static AusPursuitState chase;
static AusPursuitInput see;
static AusEvents e;
static int lei, stages, saves;

/* What Source/AusterityStory and AusterityStreets do with the events. */
static void apply(void) {
  AusEvents list = e, other;
  for (uint32_t i = 0; i < list.count; i++) {
    AusEvent v = list.items[i];
    if (v.kind == AUS_EV_PAY) lei += v.a;
    if (v.kind == AUS_EV_STARS) OK(aus_pursuit_set_stars(&chase, v.a, &other));
    if (v.kind == AUS_EV_CALM) OK(aus_pursuit_calm(&chase, v.value));
    if (v.kind == AUS_EV_STAGE) stages++, saves++;
    if (v.kind == AUS_EV_SAVE) saves++;
  }
  w.stars = chase.stars;
}
static void act(uint32_t action, int arg, double value) {
  OK(aus_story_act(&s, &w, action, arg, value, &e));
  apply();
}
static void run(double seconds) {
  for (int i = 0; i < (int)lround(seconds * 60); i++) {
    OK(aus_story_step(&s, &w, &e, 1.0 / 60));
    apply();
    see.stage = s.stage;
    see.driving = w.driving;
    OK(aus_pursuit_step(&chase, &see, &e, 1.0 / 60));
    if (find(&e, AUS_EV_ARREST)) {
      act(AUS_ACT_DETAINED, 0, 0);
      OK(aus_pursuit_detained(&chase, s.stage, &e));
    }
    w.stars = chase.stars;
  }
}
static void begin(void) {
  OK(aus_story_init(&s));
  OK(aus_story_world_init(&w));
  OK(aus_pursuit_init(&chase));
  OK(aus_pursuit_input_init(&see));
  OK(aus_events_init(&e));
  lei = stages = saves = 0;
}

static void campaign(int supply) {
  begin();
  act(AUS_ACT_USE, 0, 0);
  CHECK(s.stage == AUS_STAGE_BRIEF && s.panel == -1);
  w.at_marker = 1;
  act(AUS_ACT_USE, 0, 0);
  CHECK(s.panel == AUS_PANEL_BILL);
  act(AUS_ACT_TAKE_BILL, 0, 0);
  CHECK(s.stage == AUS_STAGE_METER && s.panel == -1);
  act(AUS_ACT_USE, 0, 0);
  CHECK(s.stage == AUS_STAGE_LOAD && chase.stars == 1);
  w.at_marker = 0, w.in_transfer = 1, w.driving = 1;
  run(1);
  CHECK(s.stage == AUS_STAGE_LOAD);
  w.in_transfer = 0;
  run(0.1);
  CHECK(s.stage == AUS_STAGE_ESCAPE);
  w.ministry_distance = 179.9;
  run(1);
  CHECK(s.stage == AUS_STAGE_ESCAPE);

  /* Checkpoint, reload, carry on. */
  AusStoryState saved = s;
  OK(aus_story_restore(&saved));
  CHECK(saved.stage == s.stage && saved.relays == s.relays && saved.clock == s.clock && saved.supply == 0);
  s = saved;
  w.ministry_distance = 180;
  run(1.0 / 60);
  CHECK(s.stage == AUS_STAGE_ALEX && lei == 45);

  w.driving = 0, w.at_marker = 1;
  act(AUS_ACT_USE, 0, 0);
  CHECK(s.panel == AUS_PANEL_REGISTER);
  act(AUS_ACT_REGISTER, 0, 0);
  CHECK(find(&e, AUS_EV_WRONG_SERIAL) && s.stage == AUS_STAGE_ALEX);
  act(AUS_ACT_REGISTER, 2, 0);
  CHECK(find(&e, AUS_EV_WRONG_SERIAL)->a == 2 && s.panel == AUS_PANEL_REGISTER);
  act(AUS_ACT_REGISTER, 1, 0);
  CHECK(s.stage == AUS_STAGE_NICU && chase.stars == 2);
  act(AUS_ACT_USE, 0, 0);
  CHECK(s.stage == AUS_STAGE_EVADE && chase.stars == 3);

  /* Three stars, nobody in sight: five seconds of blue stars each, then the building. */
  w.at_marker = 0;
  run(20);
  CHECK(s.stage == AUS_STAGE_PETITION && chase.stars == 0);

  w.at_marker = 1;
  act(AUS_ACT_USE, 0, 0);
  CHECK(s.panel == AUS_PANEL_PIPES);
  AusStoryView v;
  OK(aus_story_view(&s, &w, &v));
  CHECK(v.act == 2 && v.next_pipe == 0 && v.knocks == 2);
  act(AUS_ACT_PIPE, 1, 0); /* A wrong knock restarts this floor only. */
  CHECK(find(&e, AUS_EV_PIPE)->b == 0 && s.note == 0);
  const char *score = "122211121";
  for (const char *n = score; *n; n++) {
    if (n == score + 6) {
      act(AUS_ACT_PIPE, 1, 0);
      CHECK(s.floor == 2 && s.note == 0);
      act(AUS_ACT_LEAVE_PANEL, 0, 0);
      act(AUS_ACT_USE, 0, 0);
      CHECK(s.floor == 2);
      act(AUS_ACT_PIPE, 0, 0);
    }
    act(AUS_ACT_PIPE, *n - '1', 0);
  }
  CHECK(s.stage == AUS_STAGE_TOWER && lei == 135);

  act(AUS_ACT_USE, 0, 0);
  CHECK(s.panel == AUS_PANEL_TUNER);
  act(AUS_ACT_TUNE, 0, 0);
  CHECK(find(&e, AUS_EV_OFF_BAND) && s.feed == 0);
  for (int n = 0; n < 3; n++) {
    int limit = 600;
    do {
      run(1.0 / 60);
      OK(aus_story_view(&s, &w, &v));
    } while (!v.in_band && --limit);
    CHECK(limit > 0);
    act(AUS_ACT_TUNE, 0, 0);
  }
  CHECK(s.stage == AUS_STAGE_HOLD && chase.stars == 4);

  /* 25 s within 55 m. Leaving costs signal, an arrest costs ten seconds and no money. */
  w.tower_distance = 40;
  run(15);
  NEAR(s.signal, 15, 0.02);
  CHECK(s.cuts == 2);
  w.tower_distance = 56;
  run(2);
  NEAR(s.signal, 13.6, 0.02);
  w.tower_distance = 55;
  run(1.4);
  see.pressure = 1, see.seen = 1, see.pursuers = 3;
  double before = s.signal;
  run(6.9);
  CHECK(s.fines == 0);
  run(0.2);
  see.pressure = 0, see.seen = 0, see.pursuers = 0;
  CHECK(s.fines == 1 && s.stage == AUS_STAGE_HOLD && chase.stars == 4 && lei == 135);
  NEAR(s.signal, before + 7.1 - 10, 0.1);
  CHECK(chase.grace > 8 && chase.pressure == 0);
  run(25);
  CHECK(s.stage == AUS_STAGE_GATE && chase.stars == 5 && s.cuts == 3);

  if (supply == AUS_SUPPLY_CITY) {
    w.driving = 1;
    act(AUS_ACT_RAM_GATE, 0, 24.9 / 3.6);
    CHECK(s.stage == AUS_STAGE_GATE);
    act(AUS_ACT_RAM_GATE, 0, 25.0 / 3.6);
    w.driving = 0;
  } else {
    act(AUS_ACT_USE, 0, 0);
  }
  CHECK(s.stage == AUS_STAGE_LIFT && chase.stars == 0 && !s.upstairs);
  act(AUS_ACT_USE, 0, 0);
  CHECK(s.stage == AUS_STAGE_DESK && s.upstairs == 1);
  act(AUS_ACT_USE, 0, 0);
  CHECK(s.panel == AUS_PANEL_VALVES);
  act(AUS_ACT_VALVES, supply, 0);
  CHECK(s.stage == AUS_STAGE_FREE && (int)s.supply == supply && lei == 375);

  int mama = 0, notice = 0;
  double at = 0, minutes = 0, degrees = 0;
  for (int i = 0; i < 20 * 60; i++) {
    OK(aus_story_step(&s, &w, &e, 1.0 / 60));
    if (find(&e, AUS_EV_LINE)) mama++, at = i / 60.0;
    if (find(&e, AUS_EV_ACCOUNTS)) {
      notice++, minutes = find(&e, AUS_EV_ACCOUNTS)->a, degrees = find(&e, AUS_EV_ACCOUNTS)->value;
      CHECK(find(&e, AUS_EV_ACCOUNTS)->b == 1);
    }
  }
  CHECK(mama == 1 && notice == 1);
  NEAR(at, 6.45, 0.05);
  NEAR(minutes, fmax(1, round(s.clock / 60)), 0);
  NEAR(degrees, supply == AUS_SUPPLY_BLOCK ? 60 : 38, 0);
}

static void afterwards(void) {
  /* Continues the block ending. */
  act(AUS_ACT_WARM, 0, 0);
  NEAR(s.sprint, 120, 0);
  s.sprint = 0;
  act(AUS_ACT_WARM, 2, 0);
  NEAR(s.sprint, 0, 0); /* The fountains are cold. */
  s.upstairs = 0;
  act(AUS_ACT_SHARE, 0, 0);
  CHECK(s.supply == AUS_SUPPLY_BLOCK);
  OK(aus_pursuit_set_stars(&chase, 3, &e));
  w.stars = 3;
  act(AUS_ACT_RELAY, 0, 0);
  CHECK(chase.stars == 1);
  act(AUS_ACT_RELAY, 0, 0);
  CHECK(e.count == 0);
  act(AUS_ACT_RELAY, 4, 0);
  act(AUS_ACT_SHARE, 0, 0);
  CHECK(s.supply == AUS_SUPPLY_BLOCK);
  act(AUS_ACT_RELAY, 2, 0);
  act(AUS_ACT_SHARE, 0, 0);
  CHECK(s.supply == AUS_SUPPLY_CITY && find(&e, AUS_EV_SHARED));
  act(AUS_ACT_WARM, 2, 0);
  NEAR(s.sprint, 60, 0);
  AusStoryState saved = s;
  OK(aus_story_restore(&saved));
  CHECK(saved.supply == AUS_SUPPLY_CITY && saved.relays == 0x15 && saved.stage == AUS_STAGE_FREE);
}

static void damaged(void) {
  AusStoryState d;
  OK(aus_story_init(&d));
  d.stage = AUS_STAGE_DESK; /* The desk is upstairs, so the chapter resumes at the lift. */
  OK(aus_story_restore(&d));
  CHECK(d.stage == AUS_STAGE_LIFT && !d.upstairs);
  OK(aus_story_init(&d));
  d.stage = 99;
  OK(aus_story_restore(&d));
  CHECK(d.stage == AUS_STAGE_BRIEF);
  OK(aus_story_init(&d));
  d.stage = AUS_STAGE_HOLD, d.signal = 1e9, d.relays = 5;
  OK(aus_story_restore(&d));
  CHECK(d.stage == AUS_STAGE_HOLD && d.signal == 0 && d.relays == 5);
  OK(aus_story_init(&d));
  d.stage = AUS_STAGE_HOLD, d.signal = 15;
  OK(aus_story_restore(&d));
  CHECK(d.signal == 15 && d.cuts == 2);
  OK(aus_story_init(&d));
  d.stage = AUS_STAGE_FREE, d.supply = 9, d.clock = NAN;
  OK(aus_story_restore(&d));
  CHECK(d.supply == AUS_SUPPLY_CITY && d.clock == -1);
}

int main(void) {
  campaign(AUS_SUPPLY_CITY);
  campaign(AUS_SUPPLY_BLOCK);
  afterwards();
  damaged();
  return finish("story");
}
