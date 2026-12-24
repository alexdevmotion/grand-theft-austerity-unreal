#pragma once
#include "austerity_sim.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int checks, failures;
#define CHECK(x) \
  do { \
    checks++; \
    if (!(x)) { failures++; printf("  FAIL %s:%d  %s\n", __FILE__, __LINE__, #x); } \
  } while (0)
#define NEAR(a, b, tolerance) \
  do { \
    double got_ = (a), want_ = (b); \
    checks++; \
    if (!(fabs(got_ - want_) <= (tolerance))) { \
      failures++; \
      printf("  FAIL %s:%d  %s is %.6g, expected %.6g\n", __FILE__, __LINE__, #a, got_, want_); \
    } \
  } while (0)
/* Every call must succeed. A trap is always a failure. */
static void ok(int32_t result, const char *what, int line) {
  checks++;
  if (result == AUS_OK) return;
  failures++;
  printf("  FAIL line %d  %s returned %d, trap %d %s\n", line, what, result, aus_rt_last_trap_code(),
         aus_rt_last_trap_msg() ? aus_rt_last_trap_msg() : "");
}
#define OK(call) ok((call), #call, __LINE__)
static int finish(const char *name) {
  printf("%s: %d checks, %d failed\n", name, checks, failures);
  return failures != 0;
}
__attribute__((unused)) static const AusEvent *find(const AusEvents *e, uint32_t kind) {
  for (uint32_t i = 0; i < e->count; i++)
    if (e->items[i].kind == kind) return &e->items[i];
  return NULL;
}
