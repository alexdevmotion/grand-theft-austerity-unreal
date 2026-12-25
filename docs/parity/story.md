# Story

Original sources are `src/story.ts`, `src/simulation.ts`, `src/checkpoint.ts`, `src/life/{allocation,risers,home}.ts` unless stated. Tests are in `Source/AusterityStory/Private/Tests` and run with `Tools/ue test Austerity.Story`.

"Headless" means the test level: a floor, stand-in people, the real cars where they are built, the real rules, panels' models, saves and events. It proves the logic, not the staging.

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
| Noticeboard on the landing, fountains | verified headless | same campaign runs, `Austerity.Story.Life.Home` |
| București ’89: its own save, 75 lei, card and bottles, six starts, each with its car, clock and place | verified headless | `Austerity.Story.Life.Starts` starts, saves and resumes all six and survives a damaged file |
| Milk and orange queues with a bag holding the place, Doina, Rodica, Nina’s bottles, Mioara’s basket | verified headless | `Austerity.Story.Life.Queues` |
| Apartment 16: stove, supper for Anica, telephone, television with the 20:39 power cut, Gloria radio | verified headless | `Austerity.Story.Life.Home`. The picture and the broadcasts belong to UI and audio |
| Factory shift at the inspection and at the press, pay slip, spanner | verified headless | `Austerity.Story.Life.Shift` |
| CEC, Dad’s savings book and the red Dacia, newspapers from tomorrow, bus and Magistrala II | verified headless | `Austerity.Story.Life.Libret` |
| Ignat in Satul Nou, both ways, three guests | verified headless | `Austerity.Story.Life.Ignat` |
| Unirea: coats, radio, pot. Cofetăria, Tehnometal, car hire, postcards, circus, țambal | partial | Written with the original’s texts and prices, only the shared rules are tested |
| The household next to the campaign: same purse, kept in its checkpoints | verified headless | `Austerity.Story.Life.WithTheCampaign` |
| The coast: holiday pass, hotel key, dance, chess, volleyball, swimming, boats | missing | Arriving works. The dance and the chess studies have their rules |
| The pass: rally, cable car, Salvamont, chalet, P.T.T.R. | missing | Arriving works |
| PECO, Sunday deliveries, photo prints, family portrait | missing | |
| Jobs, night events, tapes, achievements | missing | |
| 1989 repair behind the 2039 panel, consequences to visit | missing | |
| Closing beat outside Scara B: park, engine off, the metal ticks, „S-a dat apă!” from the third floor, „Închide, că se duce!” from the first before the stairwell | verified headless | `Austerity.Story.Coda` for the timing, the end of both `Campaign` tests drives home, walks to the door and hears both. The two shouts are captions, cues `codaWater` and `codaShut` have no recording |
| Rules of the țambal, the dance, the typewriter, the junction box and the chess studies | verified headless | `Austerity.Story.Life.Rules` plays each one to the end |
