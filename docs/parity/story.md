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
| Same campaign in the real city with the real player, cars, militia, people and interface | partial | `Tools/ue game "/Game/Maps/Romania?Start=story" -AusterityPlaythrough=city -AusterityShots` passes all 14 stages with no failure on the build of 7a8a3bf. That run teleports between the places and clears the stars after 45 s. The run with every walk walked and every road driven is `Tests/story/campaign-city.json`, not passed yet |
| Mission props: rack and meter, shutter with the SIGILAT sign, trestles and seals, two valve wheels, radio relays, noticeboards, laundry line | built, not yet seen in the city | `Tools/blender/story/props.py` makes `SourceArt/Story/props.glb`, `Tools/build-content.sh story` imports it. The dispatch console is the room’s own |
| Noticeboard on the landing, fountains | verified headless | same campaign runs, `Austerity.Story.Life.Home` |
| București ’89: its own save, 75 lei, card and bottles, six starts, each with its car, clock and place | verified headless | `Austerity.Story.Life.Starts` starts, saves and resumes all six and survives a damaged file |
| Milk and orange queues with a bag holding the place, Doina, Rodica, Nina’s bottles, Mioara’s basket | verified headless | `Austerity.Story.Life.Queues` |
| Apartment 16: stove, supper for Anica, telephone, television with the 20:39 power cut, Gloria radio | verified headless | `Austerity.Story.Life.Home`. The picture and the broadcasts belong to UI and audio |
| Factory shift at the inspection and at the press, pay slip, spanner | verified headless | `Austerity.Story.Life.Shift` |
| CEC, Dad’s savings book and the red Dacia, newspapers from tomorrow, bus and Magistrala II | verified headless | `Austerity.Story.Life.Libret` |
| Ignat in Satul Nou, both ways, three guests | verified headless | `Austerity.Story.Life.Ignat` |
| Unirea: coats, radio, pot. Cofetăria, Tehnometal, car hire, postcards, circus, țambal | partial | Written with the original’s texts and prices, only the shared rules are tested |
| The household next to the campaign: same purse, kept in its checkpoints | verified headless | `Austerity.Story.Life.WithTheCampaign` |
| The coast: holiday pass, hotel key, dance, chess, volleyball, swimming, boats | see `docs/parity/away.md` | Module `AusterityAway`. The dance and the chess studies have their rules here |
| The pass: rally, cable car, Salvamont, chalet, P.T.T.R. | see `docs/parity/away.md` | Module `AusterityAway` |
| PECO fuel and Sunday deliveries | verified headless in part | `Austerity.Story.Life.Sunday`. Play in the city is recorded in `docs/parity/jobs.md` |
| Photo prints at the Fotoclub, album on disk, family portrait at Foto Unirea | built, not yet run | `Austerity.Story.Life.Family` |
| Five jobs of Planul cincinal, archive, tapes and Radio 89,9 | built, city proof in `docs/parity/jobs.md` | `Austerity.Story.Plan.Jobs`, `.Plan.Tapes`, not run yet |
| Four night events and the heist | built, city proof in `docs/parity/jobs.md` | `Austerity.Story.Night`, not run yet |
| 48 achievements | built, not yet run | `Austerity.Story.Merits`. Cable car, Vidraru, Salvamont, chalet delivery, rallies, boats and Costinești games only count once `AusterityAway` reports them |
| New: the riser cut in 1989, mended with the spanner, a tub and three neighbours’ notes, then found behind the panel in 2039 | built, not yet played | `Austerity.Story.Riser`, `Source/AusterityStory/Private/LifeRiser.cpp`. Its lines have no recording |
| New: consequences after each ending. Notices, postcard, laundry, water in the street fountains or the standpipe queue, at Scara B, the Ministry and the market | built, not yet played | `Austerity.Story.Aftermath`, `Source/AusterityStory/Private/StoryAfter.cpp` |
| New: the heating network. Eight manholes with gauges, steam, wet concrete and frost, the valve book at Primăverii, a quarter turn that warms Scara B, a dispatch screen that notices | built, not yet played | `Austerity.Story.Network`, `-AusterityPlaythrough=heat`, `Data/story/network.json`, `Source/AusterityStory/Private/StoryNetwork.cpp`. Its lines have no recording |
| New: a city that improvises. A neighbour who wants to go to the TV tower, his staircase during the broadcast, and the power cut after it: candles at the windows, a packed bus, a dead lift, the stairs or the fuse | built, not yet played | `Austerity.Story.City`, `Data/story/city.json`, `Source/AusterityStory/Private/StoryCity.cpp`. Its lines have no recording |
| New: the family garage. The yellow Dacia pulls left after the escape, two hands on the wheels, a wrong or right guess, barter, the neighbour’s ramps in five steps, two imperfect tyres, clean kilometres, and nea Fănică who knows the red hubcap weeks later | built, not yet played | `Austerity.Story.Garage`, `-AusterityPlaythrough=garage`, `Data/story/garage.json`, `Source/AusterityStory/Private/StoryGarage.cpp`. Its lines have no recording |
| Closing beat outside Scara B: park, engine off, the metal ticks, „S-a dat apă!” from the third floor, „Închide, că se duce!” from the first before the stairwell | verified headless | `Austerity.Story.Coda` for the timing, the end of both `Campaign` tests drives home, walks to the door and hears both. The two shouts are captions, cues `codaWater` and `codaShut` have no recording |
| Rules of the țambal, the dance, the typewriter, the junction box and the chess studies | verified headless | `Austerity.Story.Life.Rules` plays each one to the end |
