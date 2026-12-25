# Events

Names sent on `UAusterityEvents`. Audio owns this list and every area extends it. Add a row when you send a new name.

    UAusterityEvents::Send(this, TEXT("action"), TEXT("punch"), 1.0, Location, Attacker, Victim);

`Location` is in Unreal centimetres and is where the sound comes from. Without a location the sound follows `Source`, and without either it is heard at the listener. Units of `Value` are given per row. Spoken lines do not go here. Use `UAusterityState::Say` with a `CueId` from `Data/audio/cues.json`.

What each event plays is data: `Data/audio/triggers.json`. A new name or `Id` needs a row there, not code.

## People and combat

| Name | Id | Value | Notes |
| --- | --- | --- | --- |
| `foot.step` | Surface: `paving`, `wet`, `snow`, `gravel`, `grass`, `mud`, `sand`, `wood`, `terrazzo`, `metal`, `carpet`, `water` | Ground speed, m/s | One per heel contact. `None` lets audio trace the floor. |
| `action` | The original's `CueKind`: `jump` `land` `swing` `punch` `heavy` `block` `parry` `dodge` `hurt` `scuffle` `switch` `empty` `charge` `scatter` `arc` `pulse` `shock` `repair` `glass` `doorOpen` `doorShut` `bell` `ironDraw` `ironSwing` `ironHit` `ironGuard` `flareDraw` `flareFire` `flareBloom` `flareLoad` `patrolAim` `patrolFire` `patrolImpact` `bearRoar` `bearSnarl` `bearSwipe` `bearHurt` `bowDraw` `bowShot` `arrowHit` `spray` `bottles` `returns` `serveBall` `setBall` `spikeBall` `sandBall` `beachPoint` `pushboat` `landboat` `buoy` `lifeguard` `wings` | Strength, 0 to 1. 0 means 1. | One per action. `windup` is silent: somebody is about to hit `Target`, in `Value` seconds. The interface shows the guard key. |

## Vehicles

| Name | Id | Value | Notes |
| --- | --- | --- | --- |
| `vehicle.enter`, `vehicle.exit` | | | `Source` is the vehicle, `Target` the person. |
| `vehicle.door` | | 1 opens, 0 shuts | The car itself sends `vehicle.door_open` and `vehicle.door_shut` with the side, -1 or 1. |
| `vehicle.starter`, `vehicle.engine_off`, `vehicle.stall`, `vehicle.gear` | | | Audio hears these through `VehicleStatus` and does not need them. |
| `vehicle.relay` | | 1 click, 0 clack | The indicator relay behind the dashboard. |
| `vehicle.impact` | | Change of speed, m/s | The bodywork took a blow at `Location`. `Target` is what it hit. |
| `vehicle.glass` | The pane | Damage | A window gave way. |
| `vehicle.horn` | | 1 pressed, 0 released | |
| `vehicle.indicator` | `left`, `right`, `hazard`, `off` | | |
| `vehicle.siren` | `cruiser`, `van` | 1 on, 0 off | |
| `vehicle.joint` | `joint`, `kerb`, `pothole`, `rail` | Speed, m/s | A wheel crossed an edge. |
| `vehicle.tyre` | | 1 burst | |
| `traffic` | `horn`, `long_horn`, `brakes`, `tram_bell`, `shout` | Style of the car | Somebody in traffic: a tap on the horn, a held horn, a hard stop, a tram ringing people off the rails, a driver shouting. `Source` is empty for cars that are only drawn. |
| `vehicle.cooling` | | Seconds | The engine has just been turned off after a hard drive: let the metal tick, slower and slower. `Source` is the vehicle. Music, loudspeakers and gossip keep quiet that long. Story sends it at Scara B after the ending. |
| `vehicle.takeover` | `civilian`, `militia` | Door: -1 left, 1 right | Somebody is getting into a car with a driver in it. `Source` is the car, `Target` the person. Whoever steers the car lets go of it. |
| `vehicle.driver_out` | `civilian`, `militia` | Unreal yaw | The driver stands on the pavement at `Location`. `Target` is their body, or nothing when the car had none and the crowd may put somebody there. |
| `vehicle.wiper` | | | The wipers turn round at the far end. |
| `vehicle.water` | `in`, `stall`, `out` | Speed, m/s | A car drives into deep water, its engine drowns, or it comes out again. `in` comes with `impact` `water`. |
| `vehicle.towed` | | | The breakdown lorry has set the car down at `Location`: called with T, or pulled out of the water. |
| `vehicle.repair` | `start`, `stop`, `done` | | Somebody holds T by the car. `VehicleStatus().Repair` has the progress. |
| `vehicle.repair_time` | | Seconds | Send this when a file or a spanner changes how long the job takes. 2.5 at the start; the original uses half with the third file and 0.55 of that with the spanner. |
| `vehicle.call_rule` | | | Send this with `Text` while T must not bring a car, such as `{cancel}   /   Leave the event to recover a vehicle`. Empty `Text` allows it again. |
| `vehicle.wheel_off` | | Wheel, 0 to 5 | A wheel has left in a very hard hit. |
| `impact` | `car` `dacia` `van` `tram` `wreck` `metal` `fence` `pole` `drum` `wood` `crate` `cone` `person` `body` `glass` `water` | Closing speed, m/s | Any vehicle or body hitting something. |
| `break` | The original's `PropKind`: `tree` `bench` `stall` `crate` `barrier` `rubble` `planter` `monument` `bollard` `glass` `shelter` `signal` `pole` `cabinet` `bin` `barrel` `wreck` `water` | Closing speed, m/s | A prop gave way. |
| `prop_broken` | The prop's id in `Data/world/props.json`, such as `street:30`, or `lamp:12` | Energy it took, kJ | For rules and saves. Sent with `break`, once per mesh. `Source` is the loose piece. |

Engine start, stop, stall, gear shifts, air brakes and tyre noise come from `IAusterityVehicle::VehicleStatus`. Every actor with that interface has an engine to hear, up to eight of them at once besides the player's. The booleans `bHorn` and `bSiren` are read by name if the actor has them.

Trams, trains, helicopters and buses that are only drawn are not vehicles. An actor carries the tag `Audio:tram`, `Audio:bus`, `Audio:metro`, `Audio:cablecar` or `Audio:helicopter`. Without an actor, send `mover` a few times a second.

| Name | Id | Value | Notes |
| --- | --- | --- | --- |
| `mover` | Any stable key | Speed, m/s | `Text` is the kind: `tram`, `bus`, `metro`, `cablecar`, `helicopter`. `Location` is where it is now. It falls silent a second after the last one. |

## Story, street and household

| Name | Id | Value | Notes |
| --- | --- | --- | --- |
| `cue` | The original's cue names. Story: `start` `mission` `win` `fail` `delivered` `ping` `medal` `seal` `arrest` `waterOn` `spotted` `escaped`. Pipes: `pipeLeft` `pipeRight` `pipeReply` `pipeVote`. Paper: `stamp` `key` `newline` `paper` `shutter`. Shop: `till` `queue` `bite` `tin`. Home: `dial` `tvOn` `tvOff` `knock`. Factory: `shift` `partPass` `partMiss` `whistle`. Elsewhere: `ticket` `well` `ignat` `applause` `tune` `door`. Pages: `tick` `pin` `denied` `map.open` `map.close` | Volume, 0 to 1. 0 means 1. | Bind the UI and the rules to these. Heard while the game is paused. `python3 Tools/audio/check-events.py` finds a name in the code that has no sound. |
| `job` | `press` `power` `video` `taxi` `rally` | Seconds, turns or lei | A Planul cincinal job was finished. |
| `tape` | `vhs1` to `vhs9`, `hit` | 1 play, 0 stop. For `hit` the damage | `hit` is a bump that wears the cassette during the video job. |
| `plan.open` | `plan`, `night`, `tapes`, `city`, `protocol` | | The map and the pause menu open the book of jobs, night events, tapes, rumours and Ministry cars. Story answers with a `form` panel. |
| `plan.track` | A job, `vhs-1` to `vhs-8`, `cinema`, `file`, `circuit`, `None` clears it | | The map puts an errand of Planul cincinal on the GPS. |
| `plan.cancel`, `night.cancel` | | | Give up the running job or night event. X does the same. |
| `night.track` | `fight` `heist` `gallery` `circuit`, `None` clears it | | The map puts a night event on the GPS. |
| `city.lights` | `obor` | Seconds | The windows of the block come on one after the other. |
| `story.stage` | The original's stage: `brief` `meter` `load` `escape` `alex` `nicu` `evade` `petition` `tower` `hold` `gate` `lift` `desk` `free` | | Sent on entering a stage. |
| `story.ending` | `city`, `block` | | |
| `roadblock` | `left`, `right` | | The side that is **open**. |
| `pipes.floor` | `1`, `2`, `3` | 1 enter, 0 leave | Selects the acoustic character of the landing. |
| `pipes.tap` | `left`, `right` | Floor, 1 to 3 | A knock with that floor's character. Use this in the puzzle, not `cue`. |
| `water.rise` | | Seconds to climb four floors. 0 means 9. | The water climbs the riser. `Location` is the bottom of the riser. The voices at the windows are the story's. |
| `radio` | `next`, `skip`, `off`, `portable`, `pirate` | `portable`: 1 on, 0 off | `next` turns the knob, `skip` changes the song, `portable` is the pocket set, `pirate` unlocks Radio 89,9 and tunes in (after the eighth hidden tape). Audio binds the player's radio keys itself, so send `next` and `skip` only from a menu or a script. Whoever sells the pocket set sends `portable`. |
| `ui.sound` | `move` `choose` `back` `paper` `stamp` `knob` `switch` `ping` `denied` | | Menus. Heard while the game is paused. |
| `mix` | `master` `voices` `music` `radio` `effects` `engines` `ambience` | 0 to 1 | A fader, for tests. Players use `UAusteritySettings`. |
| `thunder` | | | Lightning struck at `Location`. The sound follows at 343 m/s. |
| `life.television`, `life.blackout`, `life.circus` | | 1 on, 0 off | The set, the fridge and the crowd follow. |
| `life.radio` | A music cue, or `off` | | The old radio at home. |
| `acoustics` | `outdoor` `street` `stairwell` `room` `hall` `metro` `tunnel` `car` | 1 enter, 0 leave | For interiors that the probes misread. `metro` is also the ride: doors, rails, and the name of the station nearest the player on leaving. |

## Sessions, checkpoints and requests

| Name | Id | Value | Notes |
| --- | --- | --- | --- |
| `session.start` | `story`, `continue`, `outing`, `job`, `night`, `garage`, `course`, `free`, `title` | | The game mode sends it once the level has begun, from `?Start=`. Story starts on `story`, `continue` and the outings, and stays away on the rest. |
| `session.request` | `new`, `continue`, `outing`, `outing:<id>`, `job:<id>`, `night:<id>`, `title` | | A menu asks for another session in the running level. `new` keeps the old checkpoint until the first new one. `outing` goes on with the last day of 1989, `outing:line` `works` `promenade` `ignat` `sea` `pass` starts that one with 75 lei. A job or a night event as the `<id>` lends its car and starts there. The title does the same with `?Start=outing?Outing=<id>`. |
| `story.checkpoint` | The stage | | The campaign file was written. |
| `story.act` | `1` to `4` | | A new act began. |
| `story.news` | `city`, `block` | Seconds | The water is running and Canal 0 cuts in. |
| `story.relay` | `0` to `5` | Relays so far | A radio relay was pirated. |
| `story.lead` | `jobs`, `tapes`, `walk` | | Chosen on the final notice. |
| `story.riser` | Who signed the repair: `anica`, `ilie`, `block` | 3 | In 1989 the riser of Scara B has been repaired, or in 2039 the old elbow got its quarter turn. |
| `story.after` | `bath` `laundry` `tap` `bank` `argument` | Visits so far | The player looked at something the ending has left behind. |
| `story.trail` | A manhole (`plant` `victoriei` `ministry` `magheru` `dorobanti` `pool` `obor` `scara-b`), `book`, `copied`, `eased` | Degrees at Scara B | The player read a gauge or the valve book of the heating network, or eased the valve. |
| `story.city` | `asked` `seated` `home` `gone`, `through`, `cut` `power` `stairs` | Seconds the power stays off for `cut`, crossings so far for `through` | The neighbour with a lift to the TV tower, the staircase during the broadcast and the power cut after it. |
| `story.garage` | `pull` `noticed` `felt` `suspect` `deal`, a step (`nuts` `lift` `swap` `bleed` `torque`), `wrong` `fixed` `knock` `pump` `spare` `careful` `recognised` | Depends on the id | The brakes of the yellow Dacia and what nea Fănică does about them. |
| `strip` | Who sends it | 1 while it is up, 0 to take it down | A plate at the top of the screen for a ride, a race or a match. `Text` is JSON, everything optional but `title`: `badge`, `tone` as 0xRRGGBB, `over`, `value`, `right`, `rightUnder`, `stops` with `at` between them, `progress` 0 to 1, `hint` with keys as "T  Back on the road   ·   X  Retire", `count` to a start with 0 for "Start", and the co-driver's `bend` (`straight` `right` `tight` `hairpin`), `left`, `metres`, `said`, `english`. Send it when it changes. |
| `threat` | | How many | Where the bears are. `Text` is JSON: `from`, a list of `angle` in degrees right of the view, `near` 0 to 1 and `runs`. |
| `map.pin` | What it is: `home`, `relay`, a counter or a stop | 1, 0 takes it away | Put the player's own pin at `Location`. |
| `pursuit.calm` | `None`, `detained` | Seconds | The chase starts over quietly and nobody can be detained for this long. |
| `pursuit.launch` | | | The five cars on the garage's starting grid set off, because the player did. |
| `player.detained` | | | Streets sends it when the Miliția have caught Ilie. Story answers with the fine, the stars the stage keeps and a place to stand. |
| `player.warm` | | Seconds of faster running | Hot water at home or at a fountain. |
| `player.heal` | | Health to add | Food, supper and the village table. |
| `player.equip` | `spanner`, `signal`, `pulse`, `fists` | Flares for `signal`, else 1 | Bought or taken from the wardrobe: put it in his hand. |
| `player.outfit` | `courier`, `palton`, `munte`, … from `rack` in `Data/story/life.json` | 1 worn, 0 only trying it on | |
| `player.hands` | What is in them: `bow`, `spray`, `oars`, `volley`, `swim`, or `own` when free | 1 full, 0 free | Somebody else's tool. No blows, dodges or devices while it is held, but he can aim. When `Source` has scene components called `GripLeft` and `GripRight`, his hands stay on them while they are visible. |
| `player.view` | `indoors` | 1 enter, 0 leave | A coach, a gondola or a boat is too tight for the camera behind him: first person, then his own choice again. |
| `player.hands` | What is in them: `bow`, `spray`, `oars`, `volley`, `swim`, or `own` when free | 1 full, 0 free | Somebody else's tool. No blows, dodges or devices while it is held, but he can aim. |
| `player.view` | `indoors`, or `seat` from a car's cockpit view | 1 enter, 0 leave | A coach, a gondola or a boat is too tight for the camera behind him: first person, then his own choice again. |
| `player.sit` | `bench` | 1 sits, 0 rises | On a seat in the train. Nobody poses him for it yet. |
| `life.goods` | `bread`, `cake` | How many | Bought away from the city's counters, for the kitchen of No. 16. |
| `life.dance` | `ring` | 1 starts, 0 ends | The half minute at Disco Ring brings its own copy of the song, in step with the arrows. The bed `disco` should be quiet meanwhile. |
| `metro.enter` | | Station, 0 to 3 | Takes Ilie down the stairs of a station, for tests and menus. He pays the leu. |
| `metro.board` | `pipera`, `imgb` | Station, 0 to 3 | The doors have shut and he is on the train. |
| `metro.arrive`, `metro.alight` | | Station, 0 to 3 | His train has stopped there, and he has stepped onto the platform. |
| `life.start` | The outing | | A day in 1989 has begun. |
| `life.open` | `bag`, `bus` | | A menu or the map opens the bag or the bus ticket. |
| `life.travel` | A stop's `key` in `stops` in `Data/story/life.json` | | The map asks for the bus. Story says why when it cannot come. |
| `life.track` | A counter such as `returns`, `works` or a stop, `None` clears it | | The map or the phone puts an errand on the GPS. |
| `life.television`, `life.blackout`, `life.circus` | | 1 on, 0 off | The set in No. 16, the block without power from 20:39 to 20:51, the act in the tent. The campaign sends `life.blackout` too, from the end of the broadcast until the console. |
| `life.radio` | The station's `music` in `dial`, `off` | Which one | The Gloria in No. 16. |
| `family` | `photograph` | 1 begins, 0 ends | Dad at the gate of Satul Nou. The scene is timed for `winterPortrait`, so it carries the voice. |
| `photo.print` | The sight: `press` `arch` `committee` `concert` `hotel` `theatre` `unirea` `village`, `semnal` `epava` `forum` `radio` `fulger` `cabana` `cascada` `streza`, or `familie` | 1 for the first print, 0 for a retake | UI sends it for its own prints. Fotoclub pays 10 lei a view and 45 more for a full roll. |
| `sky.hour` | | Hour, 0 to 24 | An outing or the television moves the clock. |
| `feat` | `provisions` `norm` `supper` `metro` `wardrobe` `press` `album` `basket` `concert` `spared` `pomana` `libret`. For medals from other areas: `combo` (the finisher of three quick blows lands), `parry`, `pulse` `scatter` `arc` (that emitter hit somebody), `takeover` (a civilian's car), `patrol` (a patrol car), `contender`, `circuit`, `getaway`. From the coast, the pass, the metro and the water: the medal’s own id, `subway` `property` `forumKey` `doubles` `checkmate` `ringDance` `swimTime` `lakeTime` `seaTime` `tripleGold` `cable` `circuitBoard` `saved` `mountainBook` `cheese` `stageDriver` `passDriver` `raceGold` | For those, how much of it is done so far, or nothing for all of it | Something worth a medal was done. |
| `medal` | The medal's `id` in `Data/story/life.json` | Medals so far | One of the 48 was earned. Progress is in the Profile slot, section `medals`: a number by id. |
| `toast` | | Seconds | Short English notice in `Text`. |
| `bout` | The cue: `guard` `counter` `combo` `break` `return` `canvas` `won`, or `None` | How close the blow is, 0 to 1 | Twenty times a second while a boxing match is on. `Text` is JSON: `rival`, `nick`, `round` from 1, `clock` in seconds, `own` and `theirs` 0 to 1. The corners go when it stops. |
| `verdict` | `won`, `lost` | Seconds, or 0 for 5 | A result stamped across the case file, instead of the toast. `Text` is JSON: `case` the small line, `title`, `detail`. Night events use it. The interface stamps its own for `player.detained` and for a chase that ends without one. |
| `receipt` | | Seconds | A slip in Ilie's hand. `Text` is JSON, see [panels.md](panels.md). |

## The garage

The garage page sends these. `UAusterityState::GaragePicture` is the picture of the turntable, 1600 × 900, once the first one has been answered.

| Name | Value | Notes |
| --- | --- | --- |
| `garage.show` | Style, 0 to 31 | Put this car on the turntable. `Text` is the edition, normally empty. |
| `garage.turn` | Degrees of yaw | `Location.Y` is degrees of pitch. The table turns by itself after four quiet seconds. |
| `garage.zoom` | Notches, positive is closer | |
| `garage.doors`, `garage.damage` | 1 or 0 | Doors, bonnet and boot open. Show the car dented. |
| `garage.close` | | The page has closed. Frees the car and the picture. |
| `garage.escaped` | Seconds | Vehicles sends it when a Pursuit drive has lost its five stars. The best time per car is in the Profile slot. |

## Sent by audio

| Name | Id | Value | Notes |
| --- | --- | --- | --- |
| `radio.station` | `plan` `recorder` `nocturna` `off` `pirate` | | For the dial on the HUD. `Text` is the name to print. |
| `water.floor` | `0` to `4` | | The water has just reached this landing, at `Location`. Shake a pipe there. |

## Places

An actor that wants a continuous sound carries the tag `Audio:<bed>`, where the bed is a row in `beds` in `Data/audio/triggers.json` (`Audio:chatter`, `Audio:mill`, `Audio:gulls`, `Audio:fire`). Audio finds it and plays the bed while the listener is in range. The places the original had are already in `Data/audio/places.json`, exported by `Tools/ref-export/audio-places.mjs`.

## Vehicle surfaces

Audio reads the road from the physical material's name: `asphalt` `concrete` `cobble` `gravel` `dirt` `grass` `mud` `sand` `snow` `water` `metal` `wood`. Anything else is asphalt.

## From the interface

| Name | Id | Value | Notes |
| --- | --- | --- | --- |
| `photo.print` | The Fotoclub subject in `Data/ui/photo.json`: `press` `arch` … `streza` | 1 the first print, 0 a new one | The landmark was in the frame and the print is in the album. Nobody pays for it but Story. |
| `life.track`, `life.travel`, `life.open` | See Story | | Sent by the map and the pause menu during a story or an outing. |

The title opens sessions through the level options: `?Start=story`, `continue`, `outing?Outing=<id>`, `night?Outing=<id>` (`fight` `heist` `gallery` `circuit`), `job?Outing=<id>` (`press` `power` `video` `taxi` `rally`, with `?Style=<n>` for another car) and `garage?Style=<n>?Mode=<Sunset, Night or Pursuit>`.
