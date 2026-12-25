# Parity: gameplay rules (Sim)

Proof for every row is `Tests/sim/run.sh` unless stated. A rule is `verified` here when the library passes its test. It counts as playable only once an owner calls it in the game.

| Rule | Original source | Status | Proof |
| --- | --- | --- | --- |
| 14 stages, order, pay of 45, 90 and 240 lei, stars per stage | `src/story.ts`, `advance()` in `src/simulation.ts` | verified in library | `story.c` |
| Meter theft, 180 m escape, checkpoint, reload | same, `src/checkpoint.ts` | verified in library: story, chase, money and car in one recorded run, bit for bit equal at 30, 60 and 120 fps | `heist.c`, `traces/meter-theft.trace` |
| Wrong serial, pipe sequences per floor, tuner needle | `src/life/allocation.ts`, `src/life/risers.ts`, `interact()` | verified in library | `story.c` |
| Broadcast: 25 s, 55 m, three cuts, detention costs 10 s and no money | `step()`, `recover()` | verified in library | `story.c` |
| Gate on foot or at 25 km/h, lift, both endings, notice | `impact()`, `advance()` | verified in library | `story.c` |
| 60/120 s of sprint, fountains, three relays, permanent sharing | `src/life/home.ts`, `src/life/life.ts` | verified in library | `story.c` |
| Stars, search, escape, 7 s arrest, grace | `respond()`, `src/streets/dispatch.ts` | verified in library, step for step against the original over random chases | `militia.c`, `original/militia.mjs` |
| Patrol numbers | `src/streets/traffic.ts` | verified in library against the original | `militia.c` |
| Roadblock timing, sight, arrest pressure of one unit | `src/streets/{dispatch,intercept,traffic}.ts` | verified in library by their numbers. Driving to the marks is for the engine | `militia.c` |
| Officers' pistols | `src/combat/patrol-fire.ts` | verified in library, step for step against the original over random officers | `militia.c`, `original/militia.mjs` |
| Driving model: engine, clutch, gearbox, differentials, combined-slip tyres, load transfer, hills, 12 surfaces, aquaplaning, damage, keyboard ramps | new model, replaces `src/motor.ts` | verified in library on the reference chassis. In the game it moves every car the player drives, see `drive.md` | `vehicles.c` |
| Vehicle data: 31 cars and the Ministry van. `facts`, `estimated` and `tuned` are separate, with sources | `src/fleet.ts`, `docs/fleet.md` | verified in library: every car parks, launches, stops, turns and nears its documented top speed. Many ratios are estimates | `vehicles.c` |
| Recorded drives: standing start, wrong gear uphill, hill restart, keyboard escape, puddle, split braking, snow climbs, 930 lift-off, loaded DAC. Same result at 30, 60 and 120 fps | new | verified in library | `replay.c`, `tapes/`, `traces/` |
| Player combat: combo, heavy, spanner sweep, guard, parry, counter, dodge, belt, charges, health, down and rescue | `src/action.ts`, `src/combat/{signal,hunting}.ts` | verified in library, step for step against the original over random buttons | `fight.c`, `original/fight.mjs` |
| Damage, push, stun and offence of each blow, emitter, arrow and flare. Officers' blows | `strike()`, `shock()`, `src/combat/arsenal.ts`, `src/streets/traffic.ts` | verified in library | `fight.c` |
| Money and the bag: 31 deals from bread to Dad's savings book, all or nothing, with a repair for damaged saves | `src/life/{pocket,unirea,places}.ts` | verified in library, deal for deal against the original | `life.c`, `original/life.mjs` |
| Queues: two lines at once, a bag that holds the place, 24 s when called | `src/life/queue.ts` | verified in library by its numbers. Walking in line is for the engine | `life.c` |
| Factory shift: parts by shift number, inspection and press, wage | `src/life/shift.ts` | verified in library, part for part against the original | `life.c`, `original/life.mjs` |
| The night shift: three rounds, guards, returns, braces, parries, prize | `src/night/{ring,club}.ts` | verified in library, step for step against the original over whole bouts. Played in the city: see `jobs.md` | `ring.c`, `original/ring.mjs` |
| City jobs: typewriter, switchboard, video, taxi and rally runs with the state's ghost car, the archive, eight tapes | `src/plan/{boards,plan,archive,pace}.ts` | verified in library, step for step against the original. Played in the city: see `jobs.md` | `jobs.c`, `original/jobs.mjs` |
| PECO: odd and even Sundays, the line, the pump, consumption, delivery, bill, checkpoint repair, hire prices | `src/life/{sunday,hire}.ts` | verified in library, step for step against the original. Played in the city: see `jobs.md` | `jobs.c`, `original/jobs.mjs` |
| Motorcade, sound check with its 15 lamps, outer circuit | `src/night/{club,gallery}.ts` | verified in library, step for step against the original. Hits on the lamps are for the engine. Played in the city: see `jobs.md` | `jobs.c`, `original/jobs.mjs` |
| Mountain rally: four courses, time controls, wrong way, penalty, medals, 34 pace notes | `src/carpati/{rally,notes}.ts` | verified in library, step for step against the original. Same time to 0.02 s at 30, 60 and 120 fps | `jobs.c`, `original/jobs.mjs` |
| Concert on the tambal: 60 notes, windows, streak, prize | `src/life/concert.ts`, `concert-score.json` | verified in library, tap for tap against the original | `jobs.c`, `original/jobs.mjs` |
| Beach volleyball: serve, dig, set, spike, the rival pair, sets | `src/litoral/volleyball.ts` | verified in library, step for step against the original over whole matches | `beach.c`, `original/beach.mjs` |
| Disco Ring: choreography, windows, streak | `src/litoral/ring.ts` | verified in library, step for step against the original | `beach.c`, `original/beach.mjs` |
| Swimming and rowing: strokes, buoys, trials, the deep edge | `src/litoral/{aquatics,waters}.ts` | verified in library, step for step against the original | `beach.c`, `original/beach.mjs` |
| Garden chess: legal moves, seven studies, hints | `src/litoral/chess.ts` | verified in library, move for move against the original | `beach.c`, `original/beach.mjs` |
| Relay desk on the mountain | `src/carpati/panou.ts` | verified in library, step for step against the original | `beach.c`, `original/beach.mjs` |
| Bears: the pack, warnings, charges, swipes, spray, bow, safe areas | `src/carpati/bears.ts` | verified in library, state for state against the original | `bears.c`, `original/bears.mjs` |
| Trip book: pass, room 208, dedications, cable car, cheese, stamps, postcards | `src/litoral/{holiday,aquatics}.ts`, `src/carpati/{desks,mountain}.ts` | verified in library by its numbers, not against a recording | `bears.c` |
| Accidents and knock-downs | `src/simulation.ts`, `src/streets/fall.ts` | verified in library against the original | `city.c`, `original/city.mjs` |
| Personal papers, midnight circuit, repairs | `src/paperwork.ts`, `src/simulation.ts` | verified in library. Circuit and repair times agree to 0.05 s at 30, 60 and 120 fps | `city.c`, `original/city.mjs` |
| Metro trains: timetable, position, doors. Sea swell | `src/metro/line.ts`, `src/litoral/waters.ts` | verified in library against the original | `city.c`, `original/city.mjs` |
| 48 achievements and the order they are earned in | `src/achievements/profile.ts` | verified in library over 2400 looks at 40 ledgers | `city.c`, `original/city.mjs` |
| Movement on foot | `src/action.ts` | not in this library. The people area owns it | |
| Way home from the coast | `src/litoral` | not in this library. The away area owns it, see `away.md` | |
