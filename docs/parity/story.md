# Story

Original sources are `src/story.ts`, `src/simulation.ts`, `src/checkpoint.ts`, `src/life/{allocation,risers,home}.ts` unless stated. Tests are in `Source/AusterityStory/Private/Tests` and run with `Tools/ue test Austerity.Story`.

"Headless" means the test level: a floor, stand-in people and cars, the real rules, panels' models, saves and events. It proves the logic, not the staging.

| Feature | Status | Proof |
| --- | --- | --- |
| 14 stages from the bill to free play, exact lines, stars, 45 + 90 + 240 lei | verified headless | `Austerity.Story.Campaign.City`, `.Block`, `.Script` |
| Bill, register with two wrong serials, pipes per floor, tuner, valves, final notice as panel models | verified headless | same, contract in `docs/panels.md` |
| 180 m escape, signal over 25 s with decay outside 55 m, three cuts on air, gate by hand or at 25 km/h, lift, both endings, relays and sharing | verified headless | same |
| A checkpoint after every stage: place, car and its damage, stars, lei, supply | verified headless | `Austerity.Story.Checkpoints.Every` loads each of the 13 from disk in both endings and compares |
| Interrupted write, interrupted rename, damaged file, unreadable file, impossible values | verified headless | `Austerity.Story.Checkpoints.Damaged` |
| Detention: fine paid by the neighbours, 10 s of signal, stars the stage keeps | verified headless | `Austerity.Story.Detained` |
| Same campaign in the real city with the real player, car and interface | missing | `Tools/ue game "/Game/Maps/Romania?Start=story" -AusterityPlaythrough=city` once the level lands |
| Mission props: meter and rack, shutter with the SIGILAT sign, console and two wheels, relay lamps | partial | Engine shapes in `StorySet.cpp`, no art yet |
| Noticeboard, fountains | partial | Warm up and share work. The menu on the landing is missing |
| București ’89, jobs, night events, tapes, achievements, portrait | missing | |
| 1989 repair behind the 2039 panel, consequences to visit | missing | |
| Closing beat outside Scara B: park, engine off, the metal ticks, „S-a dat apă!” from the third floor, „Închide, că se duce!” from the first before the stairwell | verified headless | `Austerity.Story.Coda` for the timing, the end of both `Campaign` tests drives home, walks to the door and hears both. The two shouts are captions, cues `codaWater` and `codaShut` have no recording |
| Rules of the țambal, the dance, the typewriter, the junction box and the chess studies | partial | Panel contracts are in `docs/panels.md`, the rules follow with the 1989 life |
