# Parity: gameplay rules (Sim)

Proof for every row is `Tests/sim/run.sh` unless stated. A rule is `verified` here when the library passes its test. It counts as playable only once an owner calls it in the game.

| Rule | Original source | Status | Proof |
| --- | --- | --- | --- |
| 14 stages, order, pay of 45, 90 and 240 lei, stars per stage | `src/story.ts`, `advance()` in `src/simulation.ts` | verified in library | `story.c` |
| Meter theft, 180 m escape, checkpoint, reload | same, `src/checkpoint.ts` | verified in library | `story.c` |
| Wrong serial, pipe sequences per floor, tuner needle | `src/life/allocation.ts`, `src/life/risers.ts`, `interact()` | verified in library | `story.c` |
| Broadcast: 25 s, 55 m, three cuts, detention costs 10 s and no money | `step()`, `recover()` | verified in library | `story.c` |
| Gate on foot or at 25 km/h, lift, both endings, notice | `impact()`, `advance()` | verified in library | `story.c` |
| 60/120 s of sprint, fountains, three relays, permanent sharing | `src/life/home.ts`, `src/life/life.ts` | verified in library | `story.c` |
| Stars, search, escape, 7 s arrest, grace | `respond()`, `src/streets/dispatch.ts` | partial test | `story.c` |
| Roadblock timing, patrol numbers and speeds, sight | `src/streets/{dispatch,intercept,traffic}.ts` | written, untested | |
| Officers' pistols | `src/combat/patrol-fire.ts` | written, untested | |
| Driving model: engine, clutch, gearbox, differentials, combined-slip tyres, load transfer, hills, 12 surfaces, aquaplaning, damage, keyboard ramps | new model, replaces `src/motor.ts` | verified in library on the reference chassis, not yet in the game | `vehicles.c` |
| Vehicle data | `src/fleet.ts`, `docs/fleet.md` | Scara B Dacia 1300 only, 31 missing | `vehicles.c` |
| Player combat, money, queue, factory, PECO, rally, passbook | `src/action.ts`, `src/life`, `src/plan` | missing | |
