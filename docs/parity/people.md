# People

Status: `missing`, `partial`, `playable` or `verified`. A row counts only with proof that ran.

The stage is a set of short scenes inside the game: `Tools/ue game "/Engine/Maps/Entry?Start=free" -PeopleStage=<lineup|faces|clothes|moves|player|fight|talk|nerves|stairwell|car|all>`, and `-PeopleStage=town` on `/Game/Maps/Romania?Start=free`. Join scenes with `+`. Without `Start=free` the story holds the player while it waits for ground that the empty map does not have. It logs a line for every check and puts its pictures in `Saved/People`.

| Feature | Original | Status | Proof |
| --- | --- | --- | --- |
| 18 people on one 53-bone skeleton with clothes, hair and hats, four levels of detail | `src/models/people` | playable | Stage `lineup` and `faces` |
| 105 moves for men and women, recorded walk and run, the rest authored | `src/models/gestures.ts`, `footwork.ts` | playable | Stage `moves`, test `Austerity.People.Moves` |
| Walk, run, sprint, steps, vault, climb, jump, wade | `src/locomotion.ts` | playable | Test `Austerity.People.Walk`, stage `player` |
| First and third person with the same body | `src/render/camera-arm.ts`, `src/models/first-person.ts` | partial | Stage `player`. Dark quills stood in his view when he ran. They were taken for lashes, and two repairs of the body that throws his shadow changed nothing. They are 88 loose strands of his hairline in the slot `Trim`, which first person hides since 854930f. The same picture at 07:24, `portrait-eyes-run`, is clear, and so is running over the square and the beach in the fourth package. A new game began with a look at Ilie's face: 1278 by 124 pixels of mouse arrived before the first frame. da5dc15 ignores the mouse for 0.3 s after he is placed and steps of more than 400 pixels. The same script then logged that one step and read the view behind him, in an editor run at 08:17 and not yet in a package. The camera in a car has no such guard |
| Combinations, heavy blows, guard, parry, counter, dodge | `src/action.ts` | playable | Tests `Austerity.People.Fight` and `Blows`, stage `fight` |
| Pulse, Scatter, Arc, spanner, signal pistol | `src/combat/arsenal.ts`, `signal.ts` | playable | Test `Austerity.People.Blows`, stage `fight` |
| Health, recovery, going down and getting up | `src/action.ts` | playable | Test `Austerity.People.Blows`, stage `fight` |
| Getting in and out on both sides, pulling a driver out, hands on the wheel | `src/motor.ts` `Transfer`, `src/takeover.ts` | playable | Stage `car` |
| Passers-by on the pavements: stroll, cross, wait, queue, sit, chat, sweep, shelter, watch from balconies | `src/life/footpath.ts`, `queue.ts` | partial | Stage `town` in the packaged game saw strolling, waiting, shopping, sitting, sweeping and people leaning on their balconies. Queues, crossing and shelter have no picture |
| Drivers with bodies in the nearest cars | | partial | Stage `town` |
| Seven outfits from the rack, whole bodies on the same skeleton. The bag stays on | `src/models/hero-coats.ts`, `wardrobe.ts` | playable | Test `Austerity.People.Outfits`, stage `clothes`. The work jacket is drawn as overalls |
| The camera in a narrow stairwell | `src/render/camera-arm.ts` | playable | Stage `stairwell`, four corners |
| Good blows for the medals: `feat` with `combo`, `parry`, `pulse`, `scatter`, `arc` | `src/achievements` | playable | Test `Austerity.People.Blows` |
| Fear, stepping aside, being knocked over, remembering a blow for five minutes | `src/life/footpath.ts`, `queue.ts` | playable | Stage `nerves` |
| Passers-by stay on the kerb while a siren is within 80 m | | partial | Written, no run has shown it |
| Lips move with story lines, eyes meet, lids blink, breath shows in the cold | | playable | Stage `talk` starts and stops the lips with a line, `faces` |
| Front crawl and breaststroke in the original's time, started over with each cycle of the water | `src/models/water-sports.ts` | partial | Seen in the sea in the fourth package: frog kick and alternating arms. He lies too high, almost on the surface, and swims with his backpack on |
| Bow and bear spray | `src/combat/hunting.ts` | | Belongs to away: `AwayHunt.cpp` and its own page. `player.hands` keeps his fists down meanwhile |
| Automatic cover: standing still behind a bonnet or a low wall he ducks while an officer aims, and the shot stops there | not in the original | partial | Test `Austerity.People.Cover`: behind a low wall he ducks and the shot stops there, in the open it hurts. No bonnet in it, and not seen in a picture |

`Tools/ue test Austerity.People` walks, fights, dresses and hides Ilie in a bare world without a screen. `Tools/ue test Austerity.People.Portraits -Portraits=all` puts a face and a whole figure of everybody in `Saved/People/portrait-*.png`; name some ids or `clothes` instead of `all` for less.

## What the stages showed

Night of 25 December 2026, 1600×900, editor build in game mode, other work running on the same machine. The pictures were looked at on contact sheets.

| Stage | Checks | What the pictures show |
| --- | --- | --- |
| `player` | 6 of 6: runs at 4.1 m/s, sprints at 7.4 m/s, climbs steps, vaults the low wall, climbs the high one | Third person is clean. In first person while running, dark quills at the edge of the view, gone since (see above) |
| `fight` | 11 of 11: three blows hurt, the officer stays down, a timely guard parries, a held one blocks most, Ilie goes down and gets up, the medals hear all five feats | The arm points where he aims, tracers and the arc meet the target, nobody bleeds |
| `clothes` | 8 of 8: seven outfits and back to the courier | Every outfit sits well. The pictures cut off head and feet, the framing is wider since |
| `car` | 4 of 4: in at the left door, out on foot again, stands on the ground, takes an occupied car | Boarding, the right door and pulling the driver out are readable |
| `lineup` and `faces` | No checks, pictures only | 18 people of one kind, natural eyes and hairlines. Brown slits under the chins of Anton, Nicu, Tata, the commuter and the worker, from the neck piece pulling the lip edge along. Closed since: the portraits of 06:55 show Nicu, Tata, the commuter and the worker without them, Anton only in Blender |
| `town` | 3 of 3 in the third package at 07:49: 72 passers-by and 85 people in all, 9 of 9 balconies have a building behind them | Pavements, stops, benches and stalls are alive, balconies are real. That package has the older light copies of the crowd |

Changed after these runs and seen in the fourth package:

- The eleven light copies for the crowd have new sheets: hair without black patches, solid beards, brows that blend into the skin, no lining of the mouth outside the chin. By day at AFI and Piața Victoriei nothing of the old faults shows. Only two to four people stand in one view there, far from the 60 the brief asked for in sight.
- Alex's photo camera hangs on the chest. It had a joint of its own beside the skeleton, which made the engine complain at every start. Alex stands and moves the arms correctly at the meeting place, and has not been seen walking.

What the crowd costs in the packaged game at 1600 x 900, from the same view with everybody, with nobody and with everybody again:

| | Median frame | 95 % | Game thread | GPU |
| --- | --- | --- | --- | --- |
| 72 passers-by | 14.97 ms | 25.27 ms | 3.79 ms | 9.85 ms |
| Nobody | 16.35 ms | 30.79 ms | 3.50 ms | 9.31 ms |
| 72 again | 14.25 ms | 27.12 ms | 3.39 ms | 9.10 ms |

The difference is smaller than the noise: the empty street was slower than the full one, on a machine with other games and compilers running. The median is under 16.7 ms, the 95 % is not, so 60 frames a second are not proven. The 72 are around the camera, not all in one picture.

## How the moves work

`Data/people/moves.bin` holds every clip as global bone turns relative to the bind pose, 30 frames a second, once for men and once for women. `UAusterityBody` samples and blends them natively, so one file serves every height and there is nothing to import. The price is that they are not `UAnimSequence` assets: Sequencer and Persona cannot open them. Cutscenes ask for them by name with `IAusterityPerson::PlayGesture`.

`Data/people/gestures.json` lists the names that story lines may use, the clip each one plays and the prop it needs. A clip name that is not listed works too.

## For the other areas

- An officer's swing starts with `PlayGesture("punch", 0)`. The blow should arrive 0.35 s later, which gives the player time to parry.
- `IAusterityVehicle::SetDriver(kind, body)` is called by the crowd for the nearest 14 cars, so a pulled-out driver is somebody.
- Hands look for a component tagged `SteeringWheel` and fall back to a rim in front of the seat.
- `Person` must be set before `FinishSpawning`. `crowd-0` to `crowd-9` are ten different passers-by.
