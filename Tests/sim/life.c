/* The pocket, the queue and the factory of 1989, against the original and by rule. */
#include "check.h"

static AusEvents e;
static const double STEP = 1.0 / 60;

static int same_pocket(const AusPocketState *p, const char *text) {
  int32_t want[45];
  int n = 0, used;
  while (n < 45 && sscanf(text, "%d%n", &want[n], &used) == 1) text += used, n++;
  uint32_t got[45];
  int m = 0;
  got[m++] = (uint32_t)p->lei;
  got[m++] = (uint32_t)p->savings;
  for (int i = 0; i < 10; i++) got[m++] = p->bag[i];
  const uint32_t rest[] = {p->empties, p->collected, p->ration, p->fruit, p->shifts, p->perfect_shifts, p->spanner, p->signal,
                           p->flares, p->radio, p->pot, p->packed, p->dinners, p->outfits, p->wearing, p->papers, p->visits,
                           p->prints, p->travel_prints, p->metro, p->returned, p->portions, p->sundays, p->parcel,
                           p->baskets, p->ignat, p->passbook};
  for (size_t i = 0; i < sizeof rest / sizeof *rest; i++) got[m++] = rest[i];
  if (n != m) return 0;
  for (int i = 0; i < n; i++)
    if ((int32_t)got[i] != want[i]) {
      printf("    column %d is %d, not %d\n", i + 1, (int32_t)got[i], want[i]);
      return 0;
    }
  return 1;
}

static void original(void) {
  FILE *f = fopen("Tests/sim/original/life.txt", "r");
  CHECK(f != NULL);
  if (!f) return;
  char line[600];
  AusPocketState p;
  AusShiftState s;
  AusShiftView v;
  int deals = 0, paid = 0, parts = 0;
  while (fgets(line, sizeof line, f) && !failures) {
    if (!strncmp(line, "new", 3)) OK(aus_pocket_init(&p));
    if (line[0] == 'p') {
      int action, arg, value, done, used;
      sscanf(line, "p %d %d %d %d%n", &action, &arg, &value, &done, &used);
      AusPocketState before = p;
      OK(aus_pocket_act(&p, (uint32_t)action, arg, value, &e));
      int receipt = find(&e, AUS_EV_RECEIPT) != NULL;
      CHECK(receipt == !find(&e, AUS_EV_REFUSED) && receipt == done);
      CHECK(receipt || !memcmp(&before, &p, sizeof p));
      CHECK(!receipt || find(&e, AUS_EV_RECEIPT)->a == p.lei - before.lei);
      CHECK(same_pocket(&p, line + used));
      AusPocketState loaded = p;
      OK(aus_pocket_restore(&loaded));
      CHECK(!memcmp(&loaded, &p, sizeof p));
      deals++;
      paid += done;
    }
    if (line[0] == 's') {
      unsigned work, sequence;
      int used;
      sscanf(line, "s %u %u%n", &work, &sequence, &used);
      OK(aus_shift_begin(work, sequence, &s));
      const char *text = line + used;
      for (uint32_t i = 0; i < AUS_SHIFT_PARTS; i++) {
        double diameter, target, speed;
        unsigned holes;
        sscanf(text, "%lf %u %lf %lf%n", &diameter, &holes, &target, &speed, &used);
        text += used;
        AusShiftState at = s;
        at.index = i;
        OK(aus_shift_view(&at, &v));
        CHECK(v.diameter == diameter && v.holes == holes);
        NEAR(v.band, target, 1e-8);
      }
    }
    if (line[0] == 'd') {
      int steps, verdict, net, complete;
      unsigned index, passed, correct, streak, decisions;
      double pointer, target, half;
      sscanf(line, "d %d %d %u %u %u %u %u %lf %lf %lf %d %d", &steps, &verdict, &index, &passed, &correct, &streak,
             &decisions, &pointer, &target, &half, &net, &complete);
      for (int i = 0; i < steps; i++) OK(aus_shift_step(&s, &e, 0.0163));
      OK(aus_shift_decide(&s, (uint32_t)verdict, &e));
      OK(aus_shift_view(&s, &v));
      CHECK(s.index == index && s.passed == passed && s.correct == correct && s.streak == streak && s.decisions == decisions);
      NEAR(v.pointer, pointer, 1e-6);
      NEAR(v.band, target, 1e-8);
      NEAR(v.band_half, half, 1e-8);
      CHECK(v.net == net && (int)v.complete == complete);
      parts++;
    }
    if (failures) printf("    at: %s", line);
  }
  fclose(f);
  printf("  %d random deals (%d agreed) and %d parts follow the original\n", deals, paid, parts);
}

static AusPocketState pocket;
static int deal(uint32_t action, int arg, double value) {
  OK(aus_pocket_act(&pocket, action, arg, value, &e));
  return find(&e, AUS_EV_RECEIPT) != NULL;
}

/* A day: queue for milk, hold the place, fetch fruit, cook, work, deposit, win the Dacia. */
static void a_day(void) {
  AusQueueState milk, fruit;
  AusShiftState shift;
  AusShiftView v;
  OK(aus_pocket_init(&pocket));
  OK(aus_queue_init(AUS_LINE_UP_RATION, &milk));
  OK(aus_queue_init(AUS_LINE_UP_FRUIT, &fruit));
  CHECK(pocket.lei == 75 && milk.ahead == 8 && fruit.ahead == 3);
  OK(aus_queue_act(&milk, AUS_QUEUE_JOIN, pocket.ration, &e));
  int frames = 0, called = 0;
  for (; frames < 60; frames++) OK(aus_queue_step(&milk, pocket.ration, 0, &e, STEP));
  OK(aus_queue_act(&milk, AUS_QUEUE_LEAVE, pocket.ration, &e));
  OK(aus_queue_act(&fruit, AUS_QUEUE_JOIN, pocket.fruit, &e));
  while (fruit.ahead && frames++ < 60 * 60) {
    OK(aus_queue_step(&milk, pocket.ration, 0, &e, STEP));
    OK(aus_queue_step(&fruit, pocket.fruit, 0, &e, STEP));
  }
  NEAR(frames / 60.0 - 1, 3 * 2.35, 0.1);
  CHECK(deal(AUS_POCKET_FRUIT, 0, 0) && pocket.lei == 61);
  OK(aus_queue_act(&fruit, AUS_QUEUE_SERVED, pocket.fruit, &e));
  CHECK(!deal(AUS_POCKET_FRUIT, 0, 0) && find(&e, AUS_EV_REFUSED)->a == AUS_NO_AGAIN);
  while (milk.ahead && frames++ < 60 * 60) {
    OK(aus_queue_step(&milk, pocket.ration, 0, &e, STEP));
    called += find(&e, AUS_EV_QUEUE) != NULL;
  }
  NEAR(frames / 60.0, 8 * 2.48, 0.2);
  CHECK(milk.status == AUS_QUEUE_HELD && called > 0);
  OK(aus_queue_act(&milk, AUS_QUEUE_JOIN, pocket.ration, &e));
  CHECK(milk.ahead == 0 && milk.status == AUS_QUEUE_WAITING);
  CHECK(deal(AUS_POCKET_RATION, 0, 0) && pocket.lei == 52);
  OK(aus_queue_act(&milk, AUS_QUEUE_SERVED, pocket.ration, &e));
  OK(aus_queue_act(&milk, AUS_QUEUE_JOIN, pocket.ration, &e));
  CHECK(milk.status == AUS_QUEUE_CLOSED);

  CHECK(deal(AUS_POCKET_BASKET, 0, 0) && pocket.lei == 94);
  CHECK(!deal(AUS_POCKET_SAVE, 200, 0));
  CHECK(find(&e, AUS_EV_REFUSED)->a == AUS_NO_MONEY && find(&e, AUS_EV_REFUSED)->value == 106);

  /* A perfect shift: 24 + 8 x 7 + 30 + 18 lei, a spanner, and fresh coupons. */
  OK(aus_shift_begin(AUS_WORK_PRESS, pocket.shifts, &shift));
  int wage = 0, perfect = 0;
  for (int i = 0; i < 60 * 120 && !wage; i++) {
    OK(aus_shift_view(&shift, &v));
    if (fabs(v.pointer - v.band) < v.band_half && shift.slide == 0) {
      OK(aus_shift_decide(&shift, AUS_PART_STAMP, &e));
      if (find(&e, AUS_EV_SHIFT)) wage = find(&e, AUS_EV_SHIFT)->a, perfect = find(&e, AUS_EV_SHIFT)->b;
    }
    OK(aus_shift_step(&shift, &e, STEP));
  }
  CHECK(wage == 128 && perfect == 1);
  CHECK(deal(AUS_POCKET_WORK, wage, perfect) && pocket.spanner && !pocket.ration && !pocket.fruit);
  OK(aus_queue_step(&milk, pocket.ration, 0, &e, STEP));
  CHECK(milk.status == AUS_QUEUE_IDLE && milk.ahead == 8);

  /* Dad's savings book needs the money to stay at CEC until the keys. */
  CHECK(deal(AUS_POCKET_PASSBOOK, 1, 0));
  CHECK(!deal(AUS_POCKET_PASSBOOK, 2, 0) && find(&e, AUS_EV_REFUSED)->value == 200);
  CHECK(!deal(AUS_POCKET_PASSBOOK, 3, 0) && find(&e, AUS_EV_REFUSED)->a == AUS_NO_YET);
  CHECK(deal(AUS_POCKET_SAVE, 200, 0) && pocket.lei == 22);
  CHECK(deal(AUS_POCKET_PASSBOOK, 2, 0) && deal(AUS_POCKET_PASSBOOK, 3, 0));
  CHECK(deal(AUS_POCKET_SAVE, -50, 0) && !deal(AUS_POCKET_PASSBOOK, 4, 0));
  CHECK(deal(AUS_POCKET_SAVE, 50, 0) && deal(AUS_POCKET_PASSBOOK, 4, 0));

  /* Coffee and Brifcor carry a sprint. Peas from the pot count twice. */
  CHECK(deal(AUS_POCKET_BUY, AUS_ITEM_COFFEE, 0) && deal(AUS_POCKET_EAT, AUS_ITEM_COFFEE, 0));
  CHECK(find(&e, AUS_EV_HEAL)->value == 5 && find(&e, AUS_EV_SPRINT)->value == 45);
  CHECK(!deal(AUS_POCKET_EAT, AUS_ITEM_COFFEE, 0) && !find(&e, AUS_EV_HEAL) && !find(&e, AUS_EV_SPRINT));
  pocket.pot = 1;
  pocket.bag[AUS_ITEM_TINNED] = 1;
  CHECK(deal(AUS_POCKET_EAT, AUS_ITEM_TINNED, 0) && find(&e, AUS_EV_HEAL)->value == 30);
  CHECK(aus_pocket_price(&pocket, AUS_POCKET_WEAR, AUS_OUTFIT_COJOC) == 148);
  CHECK(aus_pocket_price(&pocket, AUS_POCKET_BUY, AUS_ITEM_KIT) == 38);
  CHECK(aus_pocket_price(&pocket, AUS_POCKET_SIGNAL, 0) == 65);
}

static void places_lost(void) {
  AusQueueState q;
  /* A called bag waits 24 s. */
  OK(aus_queue_init(AUS_LINE_UP_FRUIT, &q));
  OK(aus_queue_act(&q, AUS_QUEUE_JOIN, 0, &e));
  OK(aus_queue_act(&q, AUS_QUEUE_LEAVE, 0, &e));
  int frames = 0;
  do OK(aus_queue_step(&q, 0, 0, &e, STEP));
  while (!find(&e, AUS_EV_QUEUE_LOST) && ++frames < 6000);
  NEAR(frames / 60.0, 3 * 2.35 + 24, 0.1);
  CHECK(find(&e, AUS_EV_QUEUE_LOST)->b == 1 && q.status == AUS_QUEUE_IDLE && q.ahead == 3);
  /* The Militia, a fall or the wheel of a car give it up at once. */
  OK(aus_queue_act(&q, AUS_QUEUE_JOIN, 0, &e));
  OK(aus_queue_step(&q, 0, 1, &e, STEP));
  CHECK(find(&e, AUS_EV_QUEUE_LOST)->b == 0 && q.status == AUS_QUEUE_IDLE);
}

/* Any bytes in a save give a pocket that works. */
static void damaged(void) {
  uint32_t seed = 5;
  for (int i = 0; i < 4000; i++) {
    AusPocketState p;
    OK(aus_pocket_init(&p));
    unsigned char *bytes = (unsigned char *)&p;
    for (int k = 0; k < 24; k++) {
      seed = seed * 1664525u + 1013904223u;
      bytes[8 + (seed >> 8) % (sizeof p - 8)] = (unsigned char)(seed >> 24);
    }
    OK(aus_pocket_restore(&p));
    CHECK(p.lei >= 0 && p.savings >= 0 && p.passbook <= 4 && p.parcel <= 4 && p.wearing < 8);
    for (uint32_t a = 0; a <= AUS_POCKET_SUNDAY; a++) {
      seed = seed * 1664525u + 1013904223u;
      OK(aus_pocket_act(&p, a, (int32_t)seed, (seed & 1) ? 1 : 0, &e));
      OK(aus_pocket_act(&p, a, (int32_t)((seed >> 9) % 14), 1, &e));
      CHECK(p.lei >= 0);
    }
  }
  AusPocketState p;
  OK(aus_pocket_init(&p));
  CHECK(aus_pocket_act(&p, 999, 0, 0, &e) == AUS_ERR_NOT_FOUND);
  CHECK(aus_pocket_act(&p, AUS_POCKET_PAY, INT32_MAX, 0, &e) == AUS_OK && find(&e, AUS_EV_REFUSED));
}

int main(void) {
  original();
  a_day();
  places_lost();
  damaged();
  return finish("life");
}
