/* The five-year plan, the petrol run, the night events, the mountain rally and the concert,
 * against the original and by rule. */
#include "check.h"

static AusEvents e;

/* One line of the recording: its name, then numbers. `v` starts at the answers, after the |. */
static double in[32], v[32];
static int inputs, answers;
static int numbers(char *text, double *into) {
  int n = 0;
  for (char *t = strtok(text, " \n"); t && n < 32; t = strtok(NULL, " \n")) into[n++] = strtod(t, NULL);
  return n;
}

static AusPressState press;
static AusBoardState board;
static AusJobsState jobs;
static AusRunState run;
static AusSundayState sunday;
static AusNightState night;
static AusPassState pass;
static AusConcertState concert;
static uint32_t family;
static int seen[4][8];

static void press_row(void) {
  uint32_t row = press.row;
  if (in[0] > 0) OK(aus_press_type(&press, (uint32_t)in[0], &e));
  else OK(aus_press_step(&press, &e, 0.0163));
  CHECK(press.row == in[1] && press.letters == in[2] && press.strikes == in[3]);
  NEAR(press.left, in[4], 1e-6); NEAR(press.elapsed, in[5], 1e-6);
  const AusEvent *done = find(&e, AUS_EV_JOB);
  CHECK((done != NULL) == (in[6] > 0));
  if (done) CHECK(done->a == AUS_JOB_PRESS && row == 2);
}

static void board_row(void) {
  OK(aus_board_turn(&board, (int32_t)in[0], &e));
  CHECK(board.selected == in[1] && board.turns == in[2] && board.live == in[3] && board.sockets == in[4]);
  CHECK((find(&e, AUS_EV_JOB) != NULL) == (in[5] > 0) && board.done == in[5]);
}

static void file_row(void) {
  OK(aus_jobs_file(&jobs, (uint32_t)in[0], in[1], &e));
  CHECK(jobs.done == in[2]);
  for (int i = 0; i < 5; i++) NEAR(jobs.best[i], in[3 + i], 1e-9);
  double paid = 0;
  for (uint32_t i = 0; i < e.count; i++)
    if (e.items[i].kind == AUS_EV_JOB_FILED) paid += e.items[i].a;
  NEAR(paid, in[8], 0);
}

static void run_row(void) {
  AusRunInput u;
  OK(aus_run_input_init(&u));
  u.ready = (uint32_t)in[0], u.moving = (uint32_t)in[1], u.served = (uint32_t)in[2], u.stars = (int32_t)in[3], u.goal = in[4];
  OK(aus_run_damage(&run, in[5]));
  OK(aus_run_step(&run, &u, &e, 0.049));
  if (!answers) {
    CHECK(run.result == 0);
    return;
  }
  CHECK(run.index == v[0] && run.result == v[1]);
  const AusEvent *stars = find(&e, AUS_EV_STARS);
  CHECK((stars ? stars->a : 0) == v[2]);
  if (run.result != 2) NEAR(run.time, v[3], 1e-6);
  if (run.job == AUS_JOB_TAXI && !run.result) NEAR(run.tips, v[4], 0);
  NEAR(run.tape, v[5], 1e-6);
  if (run.result) seen[0][run.result]++;
  if (run.result == 1) {
    const AusEvent *done = find(&e, AUS_EV_JOB);
    CHECK(done && done->a == (int32_t)run.job);
    if (done) NEAR(done->value, v[6], 1e-6);
  }
}

static void sunday_row(void) {
  AusSundayInput u;
  OK(aus_sunday_input_init(&u));
  u.family = family;
  u.driving = (uint32_t)in[1], u.stars = (int32_t)in[2], u.moved = in[3], u.speed = in[4], u.slip = in[5], u.load = in[6];
  u.car_health = in[7], u.goal = in[8];
  double dt = sunday.phase == AUS_SUNDAY_DRIVE ? 0.049 : 0.0489, net = -1;
  if (in[0] > 0) {
    OK(aus_sunday_act(&sunday, &u, &e));
    for (uint32_t i = 0; i < e.count; i++)
      if (e.items[i].kind == AUS_EV_SUNDAY && e.items[i].a == AUS_SUNDAY_DELIVERED) net = e.items[i].value;
  }
  if (sunday.phase) OK(aus_sunday_step(&sunday, &u, &e, dt));
  if (net >= 0) seen[1][1]++;
  else if (!sunday.phase) seen[1][2]++;
  if (!answers) {
    CHECK(sunday.phase != 0);
    return;
  }
  CHECK(sunday.phase == v[0]);
  NEAR(net, v[5], 0);
  if (!sunday.phase) return;
  AusSundayBill bill;
  OK(aus_sunday_bill(&sunday, 0, &bill));
  CHECK(sunday.ahead == v[1] && sunday.flowing == v[2] && sunday.clean == v[3] && bill.fuel == v[4]);
  NEAR(sunday.age, v[6], 1e-6); NEAR(sunday.litres, v[7], 1e-6); NEAR(sunday.remaining, v[8], 1e-6); NEAR(sunday.metres, v[9], 1e-6);
}

static void night_row(void) {
  AusNightInput u;
  OK(aus_night_input_init(&u));
  u.driving = (uint32_t)in[0], u.in_van = (uint32_t)in[1], u.van_runs = (uint32_t)in[2], u.busy = (uint32_t)in[3];
  u.stars = (int32_t)in[4], u.hits = (uint32_t)in[5], u.speed = in[6], u.goal = in[7], u.away = in[8];
  OK(aus_night_step(&night, &u, &e, 0.0163));
  if (!answers) {
    CHECK(night.result == 0);
    return;
  }
  CHECK(night.result == v[0]);
  if (night.result) {
    seen[2][night.result]++;
    return;
  }
  if (night.event != AUS_EVENT_SOUND_CHECK) CHECK(night.started == v[1]);
  CHECK(night.stage == v[2] && night.count == v[3]);
}

static void pass_row(void) {
  if (in[0] > 0) OK(aus_pass_reset(&pass));
  OK(aus_pass_step(&pass, in[1], in[2], &e, 0.049));
  if (!answers) return;
  CHECK(pass.done == v[0] && pass.valid == v[1] && pass.wrong == v[2] && pass.medal == v[4]);
  NEAR(pass.penalty, v[3], 1e-9); NEAR(pass.high, v[9], 1e-6); NEAR(pass.seconds, v[10], 1e-6); NEAR(pass.countdown, v[11], 1e-6);
  if (!pass.medal) NEAR(pass.next, v[12], 1e-6);
  else {
    seen[3][pass.medal]++;
    CHECK(pass.tape[pass.sectors - 1] == v[5]);
  }
  AusPaceNote note;
  OK(aus_pass_note(&pass, in[3], &note));
  CHECK((note.present ? (int)note.voice : -1) == v[6]);
  if (!note.present) return;
  CHECK(note.turn == v[7] && note.bend == v[8]);
  NEAR(note.at, v[13], 1e-6); NEAR(note.distance, v[14], 1e-6);
}

static void concert_row(void) {
  if (in[0] < 0) OK(aus_concert_step(&concert, in[1], &e));
  else OK(aus_concert_tap(&concert, (uint32_t)in[0], in[1], &e));
  CHECK(concert.index == in[2] && concert.hits == in[3] && concert.perfect == in[4] && concert.slips == in[5]);
  CHECK(concert.streak == in[6] && concert.best_streak == in[7] && concert.percent == in[8] && concert.prize == in[9]);
}

static void start(const char *kind) {
  if (!strcmp(kind, "press")) OK(aus_press_init(&press));
  if (!strcmp(kind, "file")) OK(aus_jobs_init(&jobs));
  if (!strcmp(kind, "run")) OK(aus_run_begin((uint32_t)in[0], &run));
  if (!strcmp(kind, "night")) OK(aus_night_begin((uint32_t)in[0], &night));
  if (!strcmp(kind, "concert")) OK(aus_concert_init(&concert));
  if (!strcmp(kind, "sunday")) family = (uint32_t)in[1];
  if (!strcmp(kind, "sunday")) OK(aus_sunday_begin((uint32_t)in[0], (uint32_t)in[0], in[2], &sunday, &e));
  if (!strcmp(kind, "board")) {
    OK(aus_board_init((uint32_t)in[0], &board));
    CHECK(board.selected == in[1] && board.turns == in[2] && board.live == in[3] && board.sockets == in[4]);
    for (int i = 0; i < 12; i++) CHECK(board.tiles[i] == in[5 + i]);
  }
  if (!strcmp(kind, "pass")) {
    OK(aus_pass_begin((uint32_t)in[0], &pass));
    for (int i = 0; i < (int)in[1]; i++) pass.best[i] = (uint32_t)lround(in[2 + i]);
  }
}

static void row(const char *kind) {
  if (!strcmp(kind, "press")) press_row();
  else if (!strcmp(kind, "board")) board_row();
  else if (!strcmp(kind, "file")) file_row();
  else if (!strcmp(kind, "run")) run_row();
  else if (!strcmp(kind, "sunday")) sunday_row();
  else if (!strcmp(kind, "night")) night_row();
  else if (!strcmp(kind, "pass")) pass_row();
  else if (!strcmp(kind, "concert")) concert_row();
  else if (!strcmp(kind, "hire")) CHECK(aus_hire_price((int32_t)in[0], (int32_t)in[1]) == in[2]);
  else if (!strcmp(kind, "lane")) NEAR(aus_sunday_lane((uint32_t)in[0], in[1]), in[2] + 18, 1e-6);
  else if (!strcmp(kind, "pace")) {
    AusPace pace;
    OK(aus_job_pace(in[0], &pace));
    NEAR(pace.x, in[1], 1e-6); NEAR(pace.y, in[2], 1e-6); NEAR(remainder(pace.yaw - in[3], 6.283185307179586), 0, 1e-6);
  } else if (!strcmp(kind, "note")) {
    AusNote note;
    OK(aus_concert_note((uint32_t)in[0], &note));
    CHECK(note.lane == in[1] && note.pitch == in[2] && note.bass == in[3]);
    NEAR(note.time, in[4], 1e-9);
  } else CHECK(!"a known line");
}

static void original(const char *path) {
  FILE *f = fopen(path, "r");
  CHECK(f != NULL);
  if (!f) return;
  char line[600], copy[600];
  int rows = 0;
  while (fgets(line, sizeof line, f) && failures < 6) {
    if (line[0] == '#') continue;
    rows++;
    strcpy(copy, line);
    int before = failures;
    char *rest = strchr(line, ' '), *bar = strchr(line, '|');
    *rest++ = 0;
    int fresh = !strncmp(rest, "new", 3);
    if (bar) *bar++ = 0;
    answers = bar ? numbers(bar, v) : 0;
    inputs = numbers(fresh ? rest + 3 : rest, in);
    if (fresh) start(line);
    else row(line);
    if (failures > before) printf("  row %d: %s", rows, copy);
  }
  fclose(f);
  printf("%d rows of the original; runs done %d, out of time %d, tape %d; petrol %d paid, %d lost; night %d won, %d lost, %d left; "
         "rally %d bronze, %d silver, %d gold\n",
         rows, seen[0][1], seen[0][3], seen[0][4], seen[1][1], seen[1][2], seen[2][3], seen[2][4], seen[2][5], seen[3][1], seen[3][2],
         seen[3][3]);
}

static AusRunInput ride;
static double drive(double seconds, double dt) {
  double t = 0;
  while (t < seconds && !run.result) {
    OK(aus_run_step(&run, &ride, &e, dt));
    t += dt;
  }
  return t;
}
static void street_jobs(void) {
  OK(aus_run_input_init(&ride));
  ride.ready = 1, ride.goal = 100;
  /* The clock waits for the pedal, then a taxi that serves nobody runs out of time. */
  OK(aus_run_begin(AUS_JOB_TAXI, &run));
  drive(30, 1 / 60.0);
  CHECK(!run.started && run.time == 0);
  ride.moving = 1;
  NEAR(drive(300, 1 / 60.0), 125, 0.05);
  CHECK(run.result == 1 + AUS_LOST_TIME && find(&e, AUS_EV_RUN_LOST));
  /* A finished run stays finished. */
  AusRunState before = run;
  OK(aus_run_step(&run, &ride, &e, 1 / 60.0));
  CHECK(e.count == 0 && !memcmp(&before, &run, sizeof run));
  /* The tape snaps after 88 points of damage. */
  OK(aus_run_begin(AUS_JOB_VIDEO, &run));
  drive(0.1, 1 / 60.0);
  OK(aus_run_damage(&run, 87));
  drive(0.1, 1 / 60.0);
  CHECK(!run.result && run.tape > 0 && run.tape < 1);
  OK(aus_run_damage(&run, 1));
  drive(0.1, 1 / 60.0);
  CHECK(run.result == 1 + AUS_LOST_TAPE);
  /* Leaving the car cancels. */
  OK(aus_run_begin(AUS_JOB_RALLY, &run));
  drive(1, 1 / 60.0);
  ride.ready = 0;
  drive(1, 1 / 60.0);
  CHECK(run.result == 1 + AUS_LOST_CANCELLED);
  /* The state's car takes 57 s for the rally and passes each gate at its split. */
  NEAR(aus_job_split(4), 57, 0);
  CHECK(aus_job_split(5) == -1);
  CHECK(aus_run_begin(AUS_JOB_PRESS, &run) != AUS_OK);
}

static void plan_file(void) {
  OK(aus_jobs_init(&jobs));
  for (uint32_t i = 0; i < 5; i++) {
    OK(aus_jobs_file(&jobs, i, 60, &e));
    CHECK(find(&e, AUS_EV_JOB_FILED)->b == (i == 4 ? 2 : 1));
  }
  /* Radio 89,9 opens with the eighth tape, once. */
  for (uint32_t i = 0; i < AUS_TAPE_COUNT; i++) {
    OK(aus_jobs_find(&jobs, i, &e));
    const AusEvent *found = find(&e, AUS_EV_FOUND);
    CHECK(found && found->b == (int32_t)i + 1 && found->value == (i == 7));
    OK(aus_jobs_find(&jobs, i, &e));
    CHECK(e.count == 0);
  }
  OK(aus_jobs_find(&jobs, AUS_FOUND_ANNEX, &e));
  CHECK(find(&e, AUS_EV_FOUND)->b == 8);
  CHECK(aus_jobs_find(&jobs, 12, &e) == AUS_ERR_NOT_FOUND);
  /* A damaged file keeps what can be true. */
  AusJobsState file = jobs;
  file.done = 0xffffffff, file.found = 0xffffffff, file.best[0] = NAN, file.best[1] = -4, file.best[2] = 1e9;
  OK(aus_jobs_restore(&file));
  CHECK(file.done == 31 && file.found == 4095 && file.best[0] == 0 && file.best[1] == 0 && file.best[2] == 0 && file.best[3] == 60);
}

static AusSundayInput road;
static void petrol(double seconds, double dt) {
  for (double t = 0; t < seconds && sunday.phase; t += dt) OK(aus_sunday_step(&sunday, &road, &e, dt));
}
static void sundays(void) {
  OK(aus_sunday_input_init(&road));
  road.driving = 1, road.car_health = 100, road.goal = 1000;
  OK(aus_sunday_begin(AUS_ROUTE_VILLAGE, 1, 100, &sunday, &e));
  CHECK(sunday.phase == AUS_SUNDAY_NONE && find(&e, AUS_EV_SUNDAY)->a == AUS_SUNDAY_WRONG_DAY);
  /* Three cars of five seconds, then ten litres at 1.52 a second, at any frame rate. */
  for (int hz = 30; hz <= 120; hz *= 2) {
    OK(aus_sunday_begin(AUS_ROUTE_VILLAGE, 0, 100, &sunday, &e));
    petrol(14.9, 1.0 / hz);
    CHECK(sunday.phase == AUS_SUNDAY_QUEUE);
    petrol(0.2, 1.0 / hz);
    CHECK(sunday.phase == AUS_SUNDAY_PUMP && sunday.ahead == 0);
    /* The pump waits for the driver. */
    petrol(20, 1.0 / hz);
    CHECK(sunday.phase == AUS_SUNDAY_PUMP && sunday.litres == 0);
    OK(aus_sunday_act(&sunday, &road, &e));
    petrol(2, 1.0 / hz);
    OK(aus_sunday_act(&sunday, &road, &e));
    CHECK(sunday.phase == AUS_SUNDAY_PUMP && find(&e, AUS_EV_SUNDAY)->a == AUS_SUNDAY_MINIMUM);
    petrol(5, 1.0 / hz);
    CHECK(sunday.phase == AUS_SUNDAY_DRIVE && sunday.remaining == 10);
  }
  /* A checkpoint on the road comes back as it was. */
  AusSundayState saved = sunday;
  OK(aus_sunday_restore(&saved));
  CHECK(!memcmp(&saved, &sunday, sizeof saved));
  /* More fuel than was bought, or a time that is no number, ends the trip. */
  saved.remaining = 11;
  OK(aus_sunday_restore(&saved));
  CHECK(saved.phase == AUS_SUNDAY_NONE);
  saved = sunday, saved.phase = AUS_SUNDAY_PUMP, saved.age = NAN;
  OK(aus_sunday_restore(&saved));
  CHECK(saved.phase == AUS_SUNDAY_NONE);
  /* The Militia stops it, and a teleport too. */
  saved = sunday, road.stars = 2;
  petrol(0.1, 1 / 60.0);
  CHECK(sunday.phase == AUS_SUNDAY_NONE && find(&e, AUS_EV_SUNDAY)->a == AUS_SUNDAY_INTERRUPTED);
  sunday = saved, road.stars = 0, road.moved = 11;
  petrol(0.1, 1 / 60.0);
  CHECK(sunday.phase == AUS_SUNDAY_NONE);
}

static void nights(void) {
  AusNightInput u;
  AusLamp lamp;
  OK(aus_night_input_init(&u));
  CHECK(aus_night_prize(AUS_EVENT_MOTORCADE) == 180 && aus_night_prize(AUS_EVENT_SOUND_CHECK) == 72 && aus_night_prize(AUS_EVENT_CIRCUIT) == 210);
  /* The van is only the prize once nobody follows and it is far enough. */
  OK(aus_night_begin(AUS_EVENT_MOTORCADE, &night));
  u.van_runs = u.in_van = u.driving = 1;
  OK(aus_night_step(&night, &u, &e, 1 / 60.0));
  CHECK(find(&e, AUS_EV_STARS) && find(&e, AUS_EV_STARS)->a == 4);
  u.stars = 4, u.away = 2000;
  for (int i = 0; i < 600; i++) OK(aus_night_step(&night, &u, &e, 1 / 60.0));
  CHECK(night.result == 0);
  u.stars = 0, u.away = AUS_MOTORCADE_CLEAR - 1;
  OK(aus_night_step(&night, &u, &e, 1 / 60.0));
  CHECK(night.result == 0);
  u.away++;
  OK(aus_night_step(&night, &u, &e, 1 / 60.0));
  CHECK(night.result == AUS_NIGHT_WON);
  /* Fifteen speakers, all in front of the stand and in reach. */
  int count = 0;
  for (uint32_t bank = 0; bank < 3; bank++)
    for (uint32_t i = 0; i < 3 + 2 * bank; i++, count++) {
      OK(aus_night_lamp(bank, i, 12.5, &lamp));
      CHECK(fabs(lamp.right) < 8 && lamp.up > 1 && lamp.up < 4.1 && lamp.ahead > 11);
    }
  CHECK(count == 15);
  CHECK(aus_night_lamp(0, 3, 0, &lamp) == AUS_ERR_NOT_FOUND);
}

/* The same drive at 30, 60 and 120 frames gives the same time to a hundredth. */
static void mountain(void) {
  uint32_t total[3];
  for (int k = 0; k < 3; k++) {
    double dt = 1.0 / (30 << k), s;
    OK(aus_pass_begin(AUS_COURSE_HAIRPINS, &pass));
    s = pass.start;
    while (!pass.medal && pass.seconds < 1000) {
      if (pass.countdown <= 0) s += 20 * dt;
      OK(aus_pass_step(&pass, s, 1, &e, dt));
    }
    CHECK(pass.medal && aus_pass_better(&pass) == 1);
    total[k] = pass.tape[pass.sectors - 1];
    NEAR(total[k], (pass.end - pass.start) / 20 * 100, 2.1);
  }
  CHECK(abs((int)total[0] - (int)total[2]) <= 2 && abs((int)total[1] - (int)total[2]) <= 2);
  /* The best run is not beaten by the same time. */
  memcpy(pass.best, pass.tape, sizeof pass.best);
  CHECK(aus_pass_better(&pass) == 0);
  /* Skipping a leg of the hairpins does not count. */
  OK(aus_pass_begin(AUS_COURSE_HAIRPINS, &pass));
  while (pass.countdown > 0) OK(aus_pass_step(&pass, pass.start, 1, &e, 1 / 60.0));
  double high = pass.high;
  OK(aus_pass_step(&pass, pass.start + 300, 1, &e, 1 / 60.0));
  CHECK(!pass.valid && pass.wrong && pass.high == high && find(&e, AUS_EV_PASS)->a == AUS_PASS_WRONG);
}

static void tambal(void) {
  AusNote note;
  /* Played right on the beat it pays in full. */
  OK(aus_concert_init(&concert));
  for (uint32_t i = 0; i < concert.total; i++) {
    OK(aus_concert_note(i, &note));
    OK(aus_concert_tap(&concert, note.lane, note.time, &e));
  }
  CHECK(concert.hits == 60 && concert.perfect == 60 && concert.best_streak == 60);
  OK(aus_concert_step(&concert, AUS_CONCERT_SECONDS + 0.1, &e));
  CHECK(concert.finished && concert.prize == 135 && find(&e, AUS_EV_CONCERT)->a == 135);
  /* Nobody at the hammers earns nothing, even in one long frame. */
  OK(aus_concert_init(&concert));
  OK(aus_concert_step(&concert, AUS_CONCERT_SECONDS + 0.1, &e));
  CHECK(concert.finished && concert.prize == 0 && concert.percent == 0);
  CHECK(aus_concert_note(60, &note) == AUS_ERR_NOT_FOUND);
}

int main(int argc, char **argv) {
  original(argc > 1 ? argv[1] : "Tests/sim/original/jobs.txt");
  street_jobs();
  plan_file();
  sundays();
  nights();
  mountain();
  tambal();
  return finish("jobs");
}
