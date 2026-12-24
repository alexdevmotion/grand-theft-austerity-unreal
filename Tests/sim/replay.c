/* Plays the recorded inputs in Tests/sim/tapes and compares the drive with Tests/sim/traces.
 *
 * A tape is a car, a length and what the driver did when:
 *   car 0
 *   run 20
 *   at 1.0 throttle 1
 * Names are listed in set() below. `rolling` starts at a speed in km/h in the current gear.
 */
#include "car.h"
#include <dirent.h>

typedef struct { double at; char name[24]; double value; } Cue;

static void flag(Car *c, uint32_t bit, double on) { c->u.flags = on != 0 ? c->u.flags | bit : c->u.flags & ~bit; }

static int set(Car *c, const char *name, double v) {
#define IS(x) (!strcmp(name, x))
  if (IS("throttle")) c->u.throttle = v;
  else if (IS("brake")) c->u.brake = v;
  else if (IS("steer")) c->u.steer = v;
  else if (IS("clutch")) c->u.clutch = v;
  else if (IS("shift")) c->u.shift = (int32_t)v;
  else if (IS("ignition")) flag(c, AUS_IN_IGNITION, v);
  else if (IS("handbrake")) flag(c, AUS_IN_HANDBRAKE, v);
  else if (IS("keys")) flag(c, AUS_IN_DIGITAL, v);
  else if (IS("manual")) flag(c, AUS_IN_MANUAL, v);
  else if (IS("pedal")) flag(c, AUS_IN_CLUTCH, v);
  else if (IS("reverses")) flag(c, AUS_IN_BRAKE_REVERSES, v);
  else if (IS("aid_steer")) c->u.aid_steer = v;
  else if (IS("aid_traction")) c->u.aid_traction = v;
  else if (IS("aid_brake")) c->u.aid_brake = v;
  else if (IS("grade")) c->r.grade = v;
  else if (IS("camber")) c->r.camber = v;
  else if (IS("surface")) c->r.surface = (uint32_t)v;
  else if (IS("surface_right")) { c->r.surface_right = (uint32_t)v; c->r.split = 1; }
  else if (IS("water")) c->r.water = v;
  else if (IS("loose")) c->r.loose = v;
  else if (IS("gear")) c->s.gear = c->s.gear_target = (int32_t)v;
  else if (IS("rolling")) rolling(c, v, c->s.gear > 0 ? c->s.gear : 1);
  else if (IS("flat")) c->s.tyre_damage[(int)v] = 1;
  else if (IS("fuel")) c->s.fuel = v;
  else return 0;
  return 1;
}

/* One line each quarter second: t, km/h, gear, rpm, heading, sideways angle, x, y, pitch, roll, slip. */
#define COLUMNS 11
static const double tolerance[COLUMNS] = {0.001, 0.15, 0, 25, 0.4, 0.4, 0.25, 0.25, 0.1, 0.1, 0.08};
static void sample(const Car *c, double *out) {
  const double deg = 180 / M_PI;
  double v = hypot(c->r.velocity_x, c->r.velocity_y);
  double row[COLUMNS] = {c->t, kmh(c), c->o.gear, c->o.rpm, c->r.yaw * deg,
    v > 1 ? atan2(c->r.velocity_y, c->r.velocity_x) * deg : 0, c->r.x, c->r.y, c->r.pitch * deg, c->r.roll * deg,
    fmin(c->o.slip, 9)};
  memcpy(out, row, sizeof row);
}

static void play(const char *name, int update, int fps) {
  char path[512], line[256];
  snprintf(path, sizeof path, "Tests/sim/tapes/%s.tape", name);
  FILE *f = fopen(path, "r");
  if (!f) { CHECK(!"tape"); return; }
  int style = 0, cues = 0;
  double length = 10;
  static Cue tape[256];
  while (fgets(line, sizeof line, f)) {
    Cue q;
    if (line[0] == '#' || line[0] == '\n') continue;
    if (sscanf(line, "car %d", &style) == 1 || sscanf(line, "run %lf", &length) == 1) continue;
    if (sscanf(line, "at %lf %23s %lf", &q.at, q.name, &q.value) == 3 && cues < 256) tape[cues++] = q;
    else { printf("  %s: cannot read %s", name, line); CHECK(!"tape line"); }
  }
  fclose(f);

  snprintf(path, sizeof path, "Tests/sim/traces/%s.trace", name);
  FILE *trace = fopen(path, update ? "w" : "r");
  if (!trace) { printf("  %s has no trace. Run Tests/sim/run.sh --update and look at the result.\n", name); CHECK(!"trace"); return; }
  if (update) fputs("# seconds km/h gear rpm heading sideways x y pitch roll slip\n", trace);
  else if (!fgets(line, sizeof line, trace)) { CHECK(!"trace"); fclose(trace); return; }

  Car c = car(style);
  int next = 0, total = (int)lround(length * HZ), done = 0, off = 0;
  for (int frame = 1; done < total; frame++) {
    int due = (int)((int64_t)frame * HZ / fps);
    if (due > total) due = total;
    for (; done < due; done++) {
      c.u.shift = 0;
      while (next < cues && tape[next].at <= c.t + 1e-9) {
        if (!set(&c, tape[next].name, tape[next].value)) { printf("  %s: no such cue %s\n", name, tape[next].name); CHECK(!"cue"); }
        next++;
      }
      step(&c);
      if ((done + 1) % (HZ / 4)) continue;
      double now[COLUMNS];
      sample(&c, now);
      if (update) {
        fprintf(trace, "%.2f %.2f %.0f %.0f %.2f %.2f %.2f %.2f %.2f %.2f %.3f\n", now[0], now[1], now[2], now[3], now[4], now[5],
                now[6], now[7], now[8], now[9], now[10]);
        continue;
      }
      double was[COLUMNS] = {0};
      char *at = fgets(line, sizeof line, trace) ? line : NULL;
      for (int i = 0; at && i < COLUMNS; i++) was[i] = strtod(at, &at);
      for (int i = 0; i < COLUMNS && !off; i++) {
        checks++;
        if (fabs(now[i] - was[i]) <= tolerance[i]) continue;
        failures++;
        off = 1;
        printf("  FAIL %s at %.2f s, %d fps: column %d is %.3f, the trace has %.3f\n", name, c.t, fps, i + 1, now[i], was[i]);
      }
    }
  }
  fclose(trace);
}

int main(int argc, char **argv) {
  int update = argc > 1 && !strcmp(argv[1], "--update"), tapes = 0;
  load_fleet();
  DIR *dir = opendir("Tests/sim/tapes");
  for (struct dirent *e; dir && (e = readdir(dir));) {
    char *dot = strrchr(e->d_name, '.');
    if (!dot || strcmp(dot, ".tape")) continue;
    *dot = 0;
    tapes++;
    if (update) play(e->d_name, 1, 60);
    /* The same tape at three frame rates gives the same drive. */
    for (int fps = 30; fps <= 120; fps *= 2) play(e->d_name, 0, fps);
  }
  if (dir) closedir(dir);
  CHECK(tapes > 0);
  printf("  %d tapes at 30, 60 and 120 fps\n", tapes);
  return finish("replay");
}
