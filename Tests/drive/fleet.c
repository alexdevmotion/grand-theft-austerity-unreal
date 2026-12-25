/* Every car on the same tests, from the simulation library alone. Tests/drive/fleet.sh writes docs/handling/fleet.md. */
#include "../sim/car.h"

static double degrees(double r) { return r * 180 / M_PI; }

static void hold(Car *c, double v) { c->u.throttle = fmin(1, fmax(0, (v - kmh(c)) * 0.25 + 0.15)); }

static Car keyed(int style, double v, int gear) {
  Car c = car(style);
  rolling(&c, v, gear);
  c.u.flags |= AUS_IN_DIGITAL;
  c.u.aid_steer = 0.5;
  c.u.steer = 1;
  return c;
}

/* "name": "..." of a style, read from the fleet file. */
static void name_of(int style, char *out, size_t size) {
  char key[24];
  snprintf(key, sizeof key, "\"style\": %d,", style);
  const char *at = strstr(fleet, key);
  const char *name = at ? strstr(at, "\"name\": \"") : NULL;
  size_t n = 0;
  if (name) for (name += 9; *name != '"' && n + 1 < size; name++) out[n++] = *name;
  out[n] = 0;
}

int main(void) {
  load_fleet();
  fleet = realloc(fleet, fleet_size + 1);
  fleet[fleet_size] = 0;
  puts("| Car | Laden, kg | 0 to 50 km/h, s | 0 to 100 km/h, s | Top, km/h | Stop from 90 km/h, m | Side force on a held key, m/s² | Roll at that force, degrees | Handbrake for 1 s at 50 km/h, degrees |");
  puts("| --- | --- | --- | --- | --- | --- | --- | --- | --- |");
  for (int style = 0; style < 32; style++) {
    char name[64];
    name_of(style, name, sizeof name);
    Car c = car(style);
    double fifty = 0, hundred = 0;
    c.u.throttle = 1;
    for (int i = 0; i < 70 * HZ; i++) {
      step(&c);
      if (!fifty && kmh(&c) >= 50) fifty = c.t;
      if (!hundred && kmh(&c) >= 100) hundred = c.t;
    }
    double top = kmh(&c);

    c = car(style);
    double from = fmin(90, top);
    rolling(&c, from, 4);
    c.u.brake = 1;
    double x = c.r.x;
    for (int i = 0; i < 12 * HZ && kmh(&c) > 0.5; i++) step(&c);
    double stop = c.r.x - x;

    c = keyed(style, fmin(70, 0.8 * top), 3);
    double pace = kmh(&c), side = 0, roll = 0;
    for (int i = 0; i < 4 * HZ; i++) {
      hold(&c, pace);
      step(&c);
      if (i >= 3 * HZ) side += c.r.accel_y / HZ, roll += degrees(fabs(c.r.roll)) / HZ;
    }

    c = keyed(style, 50, 2);
    drive(&c, 0.25);
    c.u.flags |= AUS_IN_HANDBRAKE;
    drive(&c, 1);
    printf("| %s | %.0f | %.1f | ", name, c.p.mass, fifty);
    if (hundred) printf("%.1f", hundred);
    printf(" | %.0f | %.0f%s | %.1f | %.1f | %.0f |\n", top, stop, from < 89.9 ? " (from its top speed)" : "", side, roll, degrees(c.r.yaw));
  }
  return 0;
}
