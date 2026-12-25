/* Volleyball, the Disco Ring, giant chess, the relay desk, swimming and rowing, against the
   original. */
#include "check.h"

static AusEvents e;
static double dt;
static char line[4000];
static int row_no;

/* Reads the numbers after `p` into v. Stops at a bar. */
static char *numbers(char *p, double *v, int max, int *count) {
  *count = 0;
  while (*count < max) {
    while (*p == ' ') p++;
    if (*p == '|' || *p == '\n' || !*p) break;
    char *end;
    v[*count] = strtod(p, &end);
    if (end == p) break;
    ++*count;
    p = end;
  }
  while (*p == ' ') p++;
  return *p == '|' ? p + 1 : NULL;
}
static int seen[6], compared[6];

static AusVolleyState volley;
static int volley_ends[2];
static void play_volley(const char *path, char *p) {
  (void)path;
  if (!strncmp(p, "new", 3)) {
    OK(aus_volley_init(&volley));
    return;
  }
  double in[3], v[64];
  int n;
  char *answers = numbers(p, in, 3, &n);
  CHECK(n == 3);
  AusEvents tapped;
  if (in[0] > 0) OK(aus_volley_tap(&volley, in[0] == 2, &tapped));
  OK(aus_volley_step(&volley, in[1], in[2], &e, dt));
  if (find(&e, AUS_EV_VOLLEY))
    for (uint32_t i = 0; i < e.count; i++)
      if (e.items[i].kind == AUS_EV_VOLLEY && e.items[i].a == AUS_VOLLEY_MATCH) {
        volley_ends[e.items[i].b]++;
        CHECK((uint32_t)e.items[i].b == (volley.ours > volley.theirs));
      }
  if (!answers) return;
  numbers(answers, v, 64, &n);
  CHECK(n == 46);
  const AusVolleyState *s = &volley;
  double got[] = {s->ours, s->theirs, s->server, s->waiting, s->done, s->rallies, s->combo, s->streak, s->digs, s->spikes, s->flying,
                  s->flying ? s->to : 0, s->flying ? s->stroke : 0, s->flying ? s->viable : 0, s->armed, s->green, s->ball[0],
                  s->ball[1], s->ball[2], s->left, s->quality, s->pause};
  for (int i = 0; i < 22; i++) NEAR(got[i], v[i], 1e-7);
  for (int i = 0; i < 4; i++) {
    double *a = v + 22 + i * 6;
    NEAR(s->player_x[i], a[0], 1e-7);
    NEAR(s->player_y[i], a[1], 1e-7);
    NEAR(s->player_speed[i], a[2], 1e-6);
    NEAR(s->player_phase[i], a[3], 1e-7);
    NEAR(s->player_jump[i], a[4], 1e-7);
    CHECK(s->player_stroke[i] == a[5]);
  }
  compared[0]++;
}

static AusDanceState dance;
static uint32_t notes;
static void play_dance(char *p) {
  if (!strncmp(p, "new", 3)) {
    OK(aus_dance_init(&dance));
    return;
  }
  double in[2], v[64];
  int n;
  char *answers = numbers(p, in, 2, &n);
  OK(aus_dance_step(&dance, in[1], &e));
  if (dance.finished) CHECK(find(&e, AUS_EV_DANCE) && find(&e, AUS_EV_DANCE)->a == (int)dance.percent);
  if (in[0] >= 0) OK(aus_dance_tap(&dance, (uint32_t)in[0], &e));
  if (!answers) return;
  numbers(answers, v, 64, &n);
  CHECK(n == 7 + AUS_DANCE_STEPS);
  const AusDanceState *s = &dance;
  double got[] = {s->good, s->perfect, s->errors, s->streak, s->best_streak, s->percent, s->finished};
  for (int i = 0; i < 7; i++) CHECK(got[i] == v[i]);
  for (int i = 0; i < (int)AUS_DANCE_STEPS; i++) {
    uint32_t want = v[7 + i] == 0 ? 0 : 1 + (v[7 + i] == 2 ? AUS_NOTE_PERFECT : v[7 + i] == 1 ? AUS_NOTE_GOOD : AUS_NOTE_MISS);
    CHECK(s->grades[i] == want);
  }
  compared[1]++;
}

static AusChessState chess;
static int chess_won, chess_why[4];
static void play_chess(char *p) {
  double in[3], v[16];
  int n;
  if (!strncmp(p, "new", 3)) {
    OK(aus_chess_begin((uint32_t)atoi(p + 3), &chess));
    return;
  }
  char *answers = numbers(p, in, 3, &n);
  CHECK(n == 3);
  e.count = 0;
  if (in[0] == 0) OK(aus_chess_step(&chess, &e, dt));
  if (in[0] == 1) OK(aus_chess_walk(&chess, (int)in[1], (int)in[2]));
  if (in[0] == 2) OK(aus_chess_select(&chess, (int)in[1], &e));
  if (in[0] == 3) OK(aus_chess_assist(&chess));
  int why = -1;
  for (uint32_t i = 0; i < e.count; i++) {
    if (e.items[i].kind != AUS_EV_CHESS) continue;
    if (e.items[i].a == AUS_CHESS_FAILED) chess_why[why = e.items[i].b]++;
    if (e.items[i].a == AUS_CHESS_WON) chess_won++;
  }
  if (!answers) return;
  numbers(answers, v, 9, &n);
  CHECK(n == 9);
  const AusChessState *s = &chess;
#define MOVE(f, t) ((f) < 0 ? -1 : (f) + 64 * (t))
  double got[] = {s->cursor, s->selected, s->left, s->won, MOVE(s->slide_from, s->slide_to), MOVE(s->reply_from, s->reply_to),
                  s->retry, MOVE(s->hint_from, s->hint_to)};
  for (int i = 0; i < 8; i++) CHECK(got[i] == v[i]);
  if (why >= 0) CHECK(why == v[8]);
  char *mask = strstr(answers, "0x");
  CHECK(mask && strtoull(mask, &mask, 16) == aus_chess_moves(&chess));
  int men = 0, listed = 0;
  for (int i = 0; i < 8; i++) men += s->man[i] != 0;
  for (char *q = mask; q && *q && *q != '\n';) {
    int code = (int)strtol(q + 1, &q, 10), found = 0;
    for (int i = 0; i < 8; i++) found |= s->man[i] && (int)(s->man[i] + 8 * s->white[i] + 16 * (uint32_t)s->at[i]) == code;
    CHECK(found);
    listed++;
  }
  CHECK(men == listed);
  compared[2]++;
}

static AusDeskState desk;
static int desk_pay[7];
static void play_desk(char *p) {
  double in[6], v[16];
  int n;
  if (!strncmp(p, "new", 3)) {
    numbers(p + 3, in, 6, &n);
    OK(aus_desk_begin((uint32_t)in[0], &desk));
    for (int i = 0; i < 5; i++) CHECK(desk.pattern[i] == in[1 + i]);
    return;
  }
  char *answers = numbers(p, in, 1, &n);
  int result = -1;
  e.count = 0;
  if (in[0] >= 0) OK(aus_desk_press(&desk, (uint32_t)in[0], &e));
  else if (in[0] == -2) OK(aus_desk_replay(&desk));
  else OK(aus_desk_step(&desk, dt));
  if (e.count) result = e.items[0].a;
  if (!answers) return;
  numbers(answers, v, 11, &n);
  CHECK(n == 11);
  double got[] = {desk.round, desk.length, desk.pointer, desk.hits, desk.strikes, desk.calling, desk.done, desk.lamp, desk.pay, result};
  for (int i = 0; i < 10; i++) CHECK(got[i] == v[i]);
  NEAR(desk.time, v[10], 1e-7);
  if (result == AUS_DESK_DONE) desk_pay[(e.items[0].b - 30) / 6]++;
  compared[3]++;
}

static AusSwimState swim;
static AusSwimInput water;
static int swum[7];
static void play_swim(char *p) {
  double in[11], v[16];
  int n;
  if (!strncmp(p, "new", 3)) {
    numbers(p + 3, in, 6, &n);
    OK(aus_swim_begin((uint32_t)in[0], (uint32_t)in[1], in[2], &swim));
    OK(aus_swim_input_init(&water));
    CHECK(swim.boat == in[1]);
    water.x = in[3], water.y = in[4], water.yaw = in[5], water.speed = in[2];
    if (in[0] > 0) {
      AusPace start;
      uint32_t marks[] = {0, 6, 12, 14};
      OK(aus_swim_buoy((uint32_t)in[0], marks[(int)in[0]], &start));
      NEAR(start.x, water.x, 1e-9);
      NEAR(start.y, water.y, 1e-9);
      NEAR(start.yaw, water.yaw, 1e-8);
      CHECK(aus_swim_buoy((uint32_t)in[0], marks[(int)in[0]] + 1, &start) == AUS_ERR_NOT_FOUND);
    }
    return;
  }
  char *answers = numbers(p, in, 11, &n);
  CHECK(n == 11);
  water.right = in[0], water.forward = in[1], water.fast = (uint32_t)in[2], water.brake = (uint32_t)in[3], water.guided = (uint32_t)in[4];
  water.view_yaw = water.guided && !swim.boat ? water.yaw : in[6];
  water.depth = in[7], water.room = in[8], water.away_x = in[9], water.away_y = in[10];
  int over = 0;
  if (in[5]) {
    OK(aus_swim_stroke(&swim, &e));
    if (e.count) swum[e.items[0].a]++;
  }
  OK(aus_swim_step(&swim, &water, &e, dt));
  for (uint32_t i = 0; i < e.count; i++) {
    swum[e.items[i].a]++;
    if (e.items[i].a == AUS_SWIM_FINISH) over = 1;
    if (e.items[i].a == AUS_SWIM_SHORE) over = 2;
  }
  if (!over) {
    water.yaw = swim.yaw;
    water.x += swim.velocity_x * dt, water.y += swim.velocity_y * dt;
    water.speed = hypot(swim.velocity_x, swim.velocity_y);
  }
  if (!answers) return;
  numbers(answers, v, 16, &n);
  if (v[0] == 99 && (v[1] || v[2])) {
    CHECK(over == (v[1] ? 1 : 2) && swim.finished);
    return;
  }
  CHECK(n == 16);
  double got[] = {swim.index, swim.started, 0, swim.chain, swim.reverse, water.x, water.y, remainder(swim.yaw - v[7], 2 * M_PI) + v[7],
                  swim.velocity_x, swim.velocity_y, swim.time, swim.phase, swim.effort, swim.afloat, swim.steer, swim.drive};
  for (int i = 0; i < 16; i++) NEAR(got[i], v[i], i < 5 ? 0 : 1e-5);
  compared[4]++;
}

int main(int argc, char **argv) {
  const char *path = argc > 1 ? argv[1] : "Tests/sim/original/beach.txt";
  FILE *f = fopen(path, "r");
  CHECK(f != NULL);
  while (f && fgets(line, sizeof line, f)) {
    row_no++;
    int before = failures;
    if (line[0] == '#') sscanf(line, "# dt %lf", &dt);
    else if (!strncmp(line, "volley ", 7)) seen[0]++, play_volley(path, line + 7);
    else if (!strncmp(line, "dance ", 6)) seen[1]++, play_dance(line + 6);
    else if (!strncmp(line, "chess ", 6)) seen[2]++, play_chess(line + 6);
    else if (!strncmp(line, "desk ", 5)) seen[3]++, play_desk(line + 5);
    else if (!strncmp(line, "swim ", 5)) seen[4]++, play_swim(line + 5);
    else if (!strncmp(line, "note ", 5)) {
      AusNote note;
      double v[2];
      int n;
      numbers(line + 5, v, 2, &n);
      OK(aus_dance_note(notes++, &note));
      CHECK(note.lane == v[0]);
      NEAR(note.time, v[1], 1e-9);
    }
    if (failures != before) {
      printf("    line %d: %.200s\n", row_no, line);
      if (failures > 40) break;
    }
  }
  if (f) fclose(f);
  CHECK(notes == AUS_DANCE_STEPS && volley_ends[0] && volley_ends[1] && chess_won);
  const char *names[] = {"volleyball", "dance", "chess", "relay desk", "swimming"};
  for (int i = 0; i < 5; i++) {
    CHECK(compared[i] > 100);
    printf("  %s: %d steps, %d compared\n", names[i], seen[i], compared[i]);
  }
  printf("  %d matches won, %d lost; studies solved %d, failed by stalemate %d, no check %d, escape %d, answer %d\n", volley_ends[1],
         volley_ends[0], chess_won, chess_why[0], chess_why[1], chess_why[2], chess_why[3]);
  printf("  %d buoys, %d trials finished, strokes: %d good, %d early, %d late; %d times on the edge, %d walked ashore\n", swum[0], swum[1],
         swum[2], swum[3], swum[4], swum[6], swum[5]);
  return finish("beach");
}
