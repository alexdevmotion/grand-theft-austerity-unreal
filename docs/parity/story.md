# Story

Original sources are `src/story.ts`, `src/simulation.ts`, `src/checkpoint.ts`, `src/life/{allocation,risers,home}.ts` unless stated. Tests are in `Source/AusterityStory/Private/Tests` and run with `Tools/ue test Austerity.Story`. All 27 passed on 25 December at 08:19, with the red Dacia fix (d8cdf3d).

How much each kind of proof is worth:

- **Headless**: the test level with a floor, stand-in people, the real cars where they are built, the real rules, panels' models, saves and events. It proves the logic, not the staging.
- **Stage actions**: the real city with the real player, cars, militia, people and interface, but a script calls the action and moves Ilie between the places (`-AusterityPlaythrough=`).
- **Keys**: the real city, and only keys, walking and driving (`Tests/story/play_campaign.py`). Anything skipped is named.

| Feature | Status | Proof |
| --- | --- | --- |
| 14 stages from the bill to free play, exact lines, stars, 45 + 90 + 240 lei | headless, stage actions, in part keys | `Austerity.Story.Campaign.City`, `.Block`, `.Script`. City run at 06:18 and block run at 07:20 in Romania. Stages by keys: see below |
| Bill, register with two wrong serials, pipes per floor, tuner, valves, final notice as panel models | headless, stage actions, keys | same, contract in `docs/panels.md`. All five panels and the notice were opened and worked with keys in the packaged game, see below |
| 180 m escape, signal over 25 s with decay outside 55 m, three cuts on air, gate by hand or at 25 km/h, lift, both endings, relays and sharing | headless, stage actions, in part keys | same. In the city run 170 m were not enough and 181 m were, the signal fell when Ilie walked away, and the shutter held against a slow car. By keys the escape, the 25 s on air, the gate both ways, the lift and the last shouts of both endings have passed |
| A checkpoint after every stage: place, car and its damage, stars, lei, supply | headless, stage actions | `Austerity.Story.Checkpoints.Every` loads each of the 13 from disk in both endings and compares. The city run loaded every checkpoint again in Romania and compared it. The keyed runs go on from the same files after a restart |
| Interrupted write, interrupted rename, damaged file, unreadable file, impossible values | headless only | `Austerity.Story.Checkpoints.Damaged` |
| Detention: fine paid by the neighbours, 10 s of signal, stars the stage keeps | headless, seen by keys | `Austerity.Story.Detained`. Parked or stuck in a queue with stars, Ilie is arrested after about ten seconds, released near the spot and saved there. `Tests/functional/arrest.json` and `escape.json` are QA’s |
| Same campaign in the real city, city ending | stage actions whole, keys in part | `-AusterityPlaythrough=city -AusterityReload -AusterityShots` passed in Romania at 06:18 on 25 December: 14 stages to free play, every checkpoint loaded again and compared, then the consequences. Listed shortcuts: teleports between the places, stars cleared when no patrol gives up within 45 s, the car brought to the neighbour and to the gate. By keys (`Tests/story/campaign-city.json`, planned by `Tests/story/campaign.py`) it has not passed in one piece |
| Same campaign in the real city, block ending | stage actions whole, keys from the gate on | `-AusterityPlaythrough=block -AusterityReload -AusterityShots` passed in the packaged game (1e2c8f0) at 07:20 on 25 December: every checkpoint loaded again, the gate opened by hand, the ending for the block, the queue at the standpipe, the closed laundry, then the relays shared and all four places visited again as the city. Same shortcuts as above. By keys (`Tests/story/campaign-block.json`) it has been played from the gate to the last shout, not from the bill |
| Mission props: rack and meter, shutter with the SIGILAT sign, trestles and seals, two valve wheels, radio relays, noticeboards, laundry line | seen in the city, except the radio relays | `Tools/blender/story/props.py` makes `SourceArt/Story/props.glb`, `Tools/build-content.sh story` imports it. The dispatch console is the room’s own |
| Noticeboard on the landing, fountains | headless, the noticeboard also by keys | same campaign runs, `Austerity.Story.Life.Home`. E at the board of Scara B opens Ilie’s note in the packaged game |
| București ’89: its own save, 75 lei, card and bottles, six starts, each with its car, clock and place | headless, one start in the city | `Austerity.Story.Life.Starts` starts, saves and resumes all six and survives a damaged file. `-AusterityPlaythrough=1989` begins with the queue start in Romania. The other five starts have not been loaded there by this area |
| Milk and orange queues with a bag holding the place, Doina, Rodica, Nina’s bottles, Mioara’s basket | headless only | `Austerity.Story.Life.Queues` |
| Apartment 16: stove, supper for Anica, telephone, television with the 20:39 power cut, Gloria radio | headless only | `Austerity.Story.Life.Home`. The picture and the broadcasts belong to UI and audio |
| Factory shift at the inspection and at the press, pay slip, spanner | headless, the inspection by stage actions | `Austerity.Story.Life.Shift`. The 1989 run in Romania sorted all eight pieces and got the pay slip and the spanner. The press has not been played there |
| CEC, Dad’s savings book and the red Dacia, newspapers from tomorrow, the bus | headless only | `Austerity.Story.Life.Libret` |
| Ignat in Satul Nou, both ways, three guests | headless only | `Austerity.Story.Life.Ignat` |
| Unirea: coats, radio, pot. Cofetăria, Tehnometal, car hire, postcards, circus, țambal | headless only | `Austerity.Story.Life.Unirea` buys, hires and saves at every counter, collects the eight postcards, sits through the circus and plays the țambal to a prize |
| The household next to the campaign: same purse, kept in its checkpoints | headless only | `Austerity.Story.Life.WithTheCampaign` |
| Magistrala II, the coast and the mountains | see [away.md](away.md) | Module `AusterityAway` |
| PECO fuel and Sunday deliveries | headless in part | `Austerity.Story.Life.Sunday`. Play in the city is recorded in `docs/parity/jobs.md` |
| Photo prints at the Fotoclub, album on disk, family portrait at Foto Unirea | headless, the portrait by stage actions | `Austerity.Story.Life.Family`. `-AusterityPlaythrough=portrait` passed in the packaged game at 07:21: Dad, the red Dacia, the print on disk and framed beside the telephone. Two shortcuts: the savings book is stamped and the car is brought to the gate. In those pictures its bonnet is crushed: the script put it two metres into the car this start parks at the gate. A player’s car is delivered to a free place (`UAusterityLife::Deliver` looks for one), so only the script did that. Dents from the drive to the village would have shown as well, unlike in the original, so since then the car stands before the lens without them and gets them back afterwards. That change has not been photographed yet |
| Five jobs of Planul cincinal, archive, tapes and Radio 89,9 | built, city proof in `docs/parity/jobs.md` | `Austerity.Story.Plan.Jobs` plays all five, `.Plan.Tapes` |
| Four night events and the heist | built, city proof in `docs/parity/jobs.md` | `Austerity.Story.Night` plays all four. It found that a medal won just before the next session was lost |
| 48 achievements | headless, first medals seen in the city | `Austerity.Story.Merits`. Cable car, Vidraru, Salvamont, chalet delivery, rallies, boats and Costinești games are reported by `AusterityAway` with the event `feat`, whose names match. Nobody has won those in one sitting yet. „Going live” came up after the valves in the packaged game |
| New: the riser cut in 1989, mended with the spanner, a tub and three neighbours’ notes, then found behind the panel in 2039 | headless, stage actions | `Austerity.Story.Riser`, and `-AusterityPlaythrough=1989` passed in Romania, and again in the packaged game at 07:22: shift, spanner, elbow, the riser mended, then Ilie’s own name behind the panel in 2039. The campaign runs find Anica’s name instead. `Source/AusterityStory/Private/LifeRiser.cpp`. Its lines have no recording |
| New: consequences after each ending. Notices, postcard, laundry, water in the street fountains or the standpipe queue, at Scara B, the Ministry and the market | headless, stage actions | `Austerity.Story.Aftermath`, and the end of both campaign runs visits the bath, the laundry, the argument or the tap, and the bank. `Source/AusterityStory/Private/StoryAfter.cpp`. Its lines have no recording |
| New: the heating network. Eight manholes with gauges, steam, wet concrete and frost, the valve book at Primăverii, a quarter turn that warms Scara B, a dispatch screen that notices | headless, stage actions | `Austerity.Story.Network`, `-AusterityPlaythrough=heat`, `Data/story/network.json`, `Source/AusterityStory/Private/StoryNetwork.cpp`. Its lines have no recording. The `heat` run passed in the packaged game at 07:22: every gauge read, the valve book copied, the quarter turn, Scara B from 11 to 23 °C |
| New: a city that improvises. A neighbour who wants to go to the TV tower, his staircase during the broadcast, and the power cut after it: candles at the windows, a packed bus, a dead lift, the stairs or the fuse | headless, stage actions | `Austerity.Story.City`, `Data/story/city.json`, `Source/AusterityStory/Private/StoryCity.cpp`. Its lines have no recording. Costel, the staircase, the candles and the fuse are in the pictures of both campaign runs |
| New: the family garage. The yellow Dacia pulls left after the escape, two hands on the wheels, a wrong or right guess, barter, the neighbour’s ramps in five steps, two imperfect tyres, clean kilometres, and nea Fănică who knows the red hubcap weeks later | headless, stage actions in part | `Austerity.Story.Garage`, `-AusterityPlaythrough=garage`, `Data/story/garage.json`, `Source/AusterityStory/Private/StoryGarage.cpp`. Its lines have no recording. The run in the city at 06:14 felt the wheels (68 and 23 degrees), guessed wrong and right, bartered, went through the ramps and the tyres and met the red hubcap: the car pulled 6.8 degrees to the left from 50 km/h before the repair and 0.02 after it. It was still marked failed, because two brake tests gave up on a busy Mac before the car was fast enough |
| Closing beat outside Scara B: park, engine off, the metal ticks, „S-a dat apă!” from the third floor, „Închide, că se duce!” from the first before the stairwell | headless, stage actions | `Austerity.Story.Coda` for the timing, the end of both `Campaign` tests drives home, walks to the door and hears both. The two shouts are processed synthetic voices, `SourceArt/Audio/coda`. The city run put the car at the kerb, stopped the engine, walked Ilie to the door and heard both windows |
| Rules of the țambal, the typewriter, the junction box, the dance and the chess studies | headless only | `Austerity.Story.Life.Rules` plays each one to the end |

## The campaign by keys, stage by stage

City ending in package 4 (2acb9e5) between 07:38 and 07:48 on 25 December, unless stated. "Whole" means from the checkpoint before it to the next stage with nothing but keys.

| Stage | By keys | What was skipped |
| --- | --- | --- |
| The bill, the meter, loading it, getting into the yellow Dacia | whole | |
| Escape | whole, all 455 m to Victoriei in one go | |
| Alex and the register, the wrong serial first | whole | |
| Nicu’s invoice | the last 45 m, parking, walking, the talk | the rest of the drive. A patrol stopped him behind a queue after 340 m and arrested him |
| Losing the Milicia | not passed | he could not get back into the car: the traffic queue stood against its doors, and he was arrested twice beside it |
| Pipes at Anica’s door | whole, in package 3 (1e2c8f0) | started in the street, with the stars cleared |
| TV tower, the tuner | getting into the car, the last 45 m, the walk, all three feeds | the long drive. The save was given an undamaged Dacia parked at Luna Park |
| Keeping the signal for 25 s | whole, arrested twice meanwhile | |
| The gate, rammed | the last 45 m and the shutter at 27 km/h, 08:10 | the rest of the drive, with the stars cleared. Two lines before this one failed: too fast it slid past on the wet road, too slow the shutter held |
| Lift, valves for the city, 38 °C, the news and the notice | whole, 08:10 | |
| Drive home and the two windows | back out of the lobby, the last 45 m, both shouts, the end on disk, 08:11 | the rest of the drive |

The last three rows are one run that started from the checkpoint at the gate.

The block ending ran the same way between 08:05 and 08:07: from the checkpoint at the gate to the last shout in one run, with the stars cleared. By keys: opening the gate by hand, lift, valves for Scara B, 60 °C, the notice, back into the car, the last 45 m home, both shouts, the end on disk. Skipped: the two long drives but for their last 45 m. The stages before the gate are the same as in the city ending and were not played again.

Neither ending has been played by keys from the bill to the last shout in one piece.

## Known gaps

- On the way home the card at the top left changed to the milk queue next door, so the last shout was heard under “Alimentara”. Since then the ending keeps its own card within 150 m of Scara B until ten seconds after the second window. The scripted run checks it. It has not been seen in the packaged game yet.
- At the coast the paper at the top left keeps saying “Visit the B.T.T. counter for a summer pass” after the pass is bought. The original (`src/life/life.ts`, `atSea`) shows that line only without a pass and within 35 m of the camp, then “Bilet la mare · games, radio & hotel”, or Cătălin at the Obelisk when he has the hotel key. The port shows the start’s fixed line from `Data/story/life.json`. The place to change is the `Route` branch in `Source/AusterityStory/Private/LifeStatus.cpp`.
- When a saved game is loaded with the car standing in a lane, new traffic can queue against its doors before Ilie reaches it.
