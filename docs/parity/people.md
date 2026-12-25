# People

Status: `missing`, `partial`, `playable` or `verified`. A row counts only with proof that ran.

The stage is a set of short scenes inside the game: `Tools/ue game "/Engine/Maps/Entry?Start=free" -PeopleStage=<lineup|faces|clothes|moves|player|fight|talk|nerves|stairwell|car|all>`, and `-PeopleStage=town` on `/Game/Maps/Romania?Start=free`. Join scenes with `+`. Without `Start=free` the story holds the player while it waits for ground that the empty map does not have. It logs a line for every check and puts its pictures in `Saved/People`.

| Feature | Original | Status | Proof |
| --- | --- | --- | --- |
| 18 people on one 53-bone skeleton with clothes, hair and hats, four levels of detail | `src/models/people` | playable | Stage `lineup` and `faces` |
| 103 moves for men and women, recorded walk and run, the rest authored | `src/models/gestures.ts`, `footwork.ts` | playable | Stage `moves`, test `Austerity.People.Moves` |
| Walk, run, sprint, steps, vault, climb, jump, wade | `src/locomotion.ts` | playable | Test `Austerity.People.Walk`, stage `player` |
| First and third person with the same body | `src/render/camera-arm.ts`, `src/models/first-person.ts` | partial | Stage `player` |
| Combinations, heavy blows, guard, parry, counter, dodge | `src/action.ts` | playable | Tests `Austerity.People.Fight` and `Blows`, stage `fight` |
| Pulse, Scatter, Arc, spanner, signal pistol | `src/combat/arsenal.ts`, `signal.ts` | playable | Test `Austerity.People.Blows`, stage `fight` |
| Health, recovery, going down and getting up | `src/action.ts` | playable | Test `Austerity.People.Blows`, stage `fight` |
| Getting in and out on both sides, pulling a driver out, hands on the wheel | `src/motor.ts` `Transfer`, `src/takeover.ts` | partial | Stage `car` |
| Passers-by on the pavements: stroll, cross, wait, queue, sit, chat, sweep, shelter, watch from balconies | `src/life/footpath.ts`, `queue.ts` | partial | Stage `town` saw strolling, waiting, shopping, sitting and sweeping |
| Drivers with bodies in the nearest cars | | partial | Stage `town` |
| Seven outfits from the rack, whole bodies on the same skeleton. The bag stays on | `src/models/hero-coats.ts`, `wardrobe.ts` | playable | Test `Austerity.People.Outfits`, stage `clothes`. The work jacket is drawn as overalls |
| The camera in a narrow stairwell | `src/render/camera-arm.ts` | playable | Stage `stairwell`, four corners |
| Good blows for the medals: `feat` with `combo`, `parry`, `pulse`, `scatter`, `arc` | `src/achievements` | playable | Test `Austerity.People.Blows` |
| Fear, stepping aside, being knocked over, remembering a blow for five minutes | `src/life/footpath.ts`, `queue.ts` | playable | Stage `nerves` |
| Lips move with story lines, eyes meet, lids blink, breath shows in the cold | | playable | Stage `talk` starts and stops the lips with a line, `faces` |
| Bow and bear spray | `src/combat/hunting.ts` | | Belongs to away: `AwayHunt.cpp` and its own page. `player.hands` keeps his fists down meanwhile |
| Automatic cover: standing still behind a bonnet or a low wall he ducks while an officer aims, and the shot stops there | not in the original | partial | Test `Austerity.People.Cover` |

`Tools/ue test Austerity.People` walks, fights, dresses and hides Ilie in a bare world without a screen. `Tools/ue test Austerity.People.Portraits -Portraits=all` puts a face and a whole figure of everybody in `Saved/People/portrait-*.png`; name some ids or `clothes` instead of `all` for less.

## How the moves work

`Data/people/moves.bin` holds every clip as global bone turns relative to the bind pose, 30 frames a second, once for men and once for women. `UAusterityBody` samples and blends them natively, so one file serves every height and there is nothing to import. The price is that they are not `UAnimSequence` assets: Sequencer and Persona cannot open them. Cutscenes ask for them by name with `IAusterityPerson::PlayGesture`.

`Data/people/gestures.json` lists the names that story lines may use, the clip each one plays and the prop it needs. A clip name that is not listed works too.

## For the other areas

- An officer's swing starts with `PlayGesture("punch", 0)`. The blow should arrive 0.35 s later, which gives the player time to parry.
- `IAusterityVehicle::SetDriver(kind, body)` is called by the crowd for the nearest 14 cars, so a pulled-out driver is somebody.
- Hands look for a component tagged `SteeringWheel` and fall back to a rim in front of the seat.
- `Person` must be set before `FinishSpawning`. `crowd-0` to `crowd-9` are ten different passers-by.
