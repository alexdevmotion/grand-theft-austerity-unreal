# Events

Names sent on `UAusterityEvents`. Audio owns this list and every area extends it. Add a row when you send a new name.

    UAusterityEvents::Send(this, TEXT("action"), TEXT("punch"), 1.0, Location, Attacker, Victim);

`Location` is in Unreal centimetres and is where the sound comes from. Without a location the sound follows `Source`, and without either it is heard at the listener. Units of `Value` are given per row. Spoken lines do not go here. Use `UAusterityState::Say` with a `CueId` from `Data/audio/cues.json`.

What each event plays is data: `Data/audio/triggers.json`. A new `Id` needs a row there, not code.

## People and combat

| Name | Id | Value | Notes |
| --- | --- | --- | --- |
| `foot.step` | Surface: `paving`, `wet`, `snow`, `gravel`, `grass`, `mud`, `sand`, `wood`, `terrazzo`, `metal`, `carpet`, `water` | Ground speed, m/s | One per heel contact. `None` lets audio trace the floor. |
| `action` | The original's `CueKind`: `jump` `land` `swing` `punch` `heavy` `block` `parry` `dodge` `hurt` `scuffle` `switch` `empty` `charge` `scatter` `arc` `pulse` `shock` `repair` `glass` `doorOpen` `doorShut` `bell` `ironDraw` `ironSwing` `ironHit` `ironGuard` `flareDraw` `flareFire` `flareBloom` `flareLoad` `patrolAim` `patrolFire` `patrolImpact` `bearRoar` `bearSnarl` `bearSwipe` `bearHurt` `bowDraw` `bowShot` `arrowHit` `spray` `bottles` `returns` `serveBall` `setBall` `spikeBall` `sandBall` `beachPoint` `pushboat` `landboat` `buoy` `lifeguard` `wings` | Strength, 0 to 1. 0 means 1. | One per action. |

## Vehicles

| Name | Id | Value | Notes |
| --- | --- | --- | --- |
| `vehicle.enter`, `vehicle.exit` | | | `Source` is the vehicle, `Target` the person. |
| `vehicle.door` | | 1 opens, 0 shuts | |
| `vehicle.horn` | | 1 pressed, 0 released | |
| `vehicle.indicator` | `left`, `right`, `hazard`, `off` | | |
| `vehicle.siren` | `cruiser`, `van` | 1 on, 0 off | |
| `vehicle.joint` | `joint`, `kerb`, `pothole`, `rail` | Speed, m/s | A wheel crossed an edge. |
| `vehicle.tyre` | | 1 burst | |
| `traffic` | `horn`, `long_horn`, `brakes`, `tram_bell`, `shout` | Style of the car | Somebody in traffic: a tap on the horn, a held horn, a hard stop, a tram ringing people off the rails, a driver shouting. `Source` is empty for cars that are only drawn. |
| `vehicle.cooling` | | Seconds | The engine has just been turned off after a hard drive: let the metal tick, slower and slower. `Source` is the vehicle. Story sends it at Scara B after the ending. |
| `vehicle.takeover` | `civilian`, `militia` | Door: -1 left, 1 right | Somebody is getting into a car with a driver in it. `Source` is the car, `Target` the person. Whoever steers the car lets go of it. |
| `vehicle.driver_out` | `civilian`, `militia` | Unreal yaw | The driver stands on the pavement at `Location`. `Target` is their body, or nothing when the car had none and the crowd may put somebody there. |
| `vehicle.wiper` | | | The wipers turn round at the far end. |
| `vehicle.water` | `in`, `stall`, `out` | Speed, m/s | A car drives into deep water, its engine drowns, or it comes out again. `in` comes with `impact` `water`. |
| `vehicle.towed` | | | The breakdown lorry has set the car down at `Location`: called with T, or pulled out of the water. |
| `vehicle.repair` | `start`, `stop`, `done` | | Somebody holds T by the car. `VehicleStatus().Repair` has the progress. |
| `vehicle.wheel_off` | | Wheel, 0 to 5 | A wheel has left in a very hard hit. |
| `impact` | `car` `dacia` `van` `tram` `wreck` `metal` `fence` `pole` `drum` `wood` `crate` `cone` `person` `body` `glass` `water` | Closing speed, m/s | Any vehicle or body hitting something. |
| `break` | The original's `PropKind`: `tree` `bench` `stall` `crate` `barrier` `rubble` `planter` `monument` `bollard` `glass` `shelter` `signal` `pole` `cabinet` `bin` `barrel` `wreck` `water` | Closing speed, m/s | A prop gave way. |
| `prop_broken` | The prop's id in `Data/world/props.json`, such as `street:30`, or `lamp:12` | Energy it took, kJ | For rules and saves. Sent with `break`, once per mesh. `Source` is the loose piece. |

Engine start, stop, stall, gear shifts, air brakes and tyre noise come from `IAusterityVehicle::VehicleStatus`. Do not send events for them.

## Story, street and household

| Name | Id | Value | Notes |
| --- | --- | --- | --- |
| `cue` | The original's cue names. Story: `start` `mission` `win` `fail` `delivered` `ping` `medal` `seal` `arrest` `waterOn` `spotted` `escaped`. Pipes: `pipeLeft` `pipeRight` `pipeReply` `pipeVote`. Paper: `stamp` `key` `newline` `paper` `shutter`. Shop: `till` `queue` `bite` `tin`. Home: `dial` `tvOn` `tvOff` `knock`. Factory: `shift` `partPass` `partMiss` `whistle`. Elsewhere: `ticket` `well` `ignat` `applause` `tune` `door` | | Bind the UI and the rules to these. |
| `job` | `press` `power` `video` `taxi` `rally` | | A Planul cincinal job was finished. |
| `tape` | `vhs1` to `vhs9` | 1 play, 0 stop | |
| `story.stage` | The original's stage: `brief` `meter` `load` `escape` `alex` `nicu` `evade` `petition` `tower` `hold` `gate` `lift` `desk` `free` | | Sent on entering a stage. |
| `story.ending` | `city`, `block` | | |
| `roadblock` | `left`, `right` | | The side that is **open**. |
| `pipes.floor` | `1`, `2`, `3` | 1 enter, 0 leave | Selects the acoustic character of the landing. |
| `pipes.tap` | `left`, `right` | Floor, 1 to 3 | A knock with that floor's character. Use this in the puzzle, not `cue`. |
| `water.rise` | | Seconds to climb four floors. 0 means 9. | The water climbs the riser. `Location` is the bottom of the riser. |
| `radio` | `next`, `skip`, `off`, `portable`, `pirate` | | `next` is R, `skip` is Shift+R, `portable` toggles the pocket set, `pirate` unlocks Radio 89,9. |
| `acoustics` | `outdoor` `street` `stairwell` `room` `hall` `metro` `tunnel` `car` | 1 enter, 0 leave | For interiors without an audio volume. |

## Sessions, checkpoints and requests

| Name | Id | Value | Notes |
| --- | --- | --- | --- |
| `session.start` | `story`, `continue`, `outing`, `garage`, `course`, `free`, `title` | | The game mode sends it once the level has begun. Story starts on `story` and `continue`, and stays away on the rest. |
| `session.request` | `new`, `continue`, `outing:<id>`, `title` | | A menu asks for another session in the running level. `new` keeps the old checkpoint until the first new one. |
| `story.checkpoint` | The stage | | The campaign file was written. |
| `story.act` | `1` to `4` | | A new act began. |
| `story.news` | `city`, `block` | Seconds | The water is running and Canal 0 cuts in. |
| `story.relay` | `0` to `5` | Relays so far | A radio relay was pirated. |
| `story.lead` | `jobs`, `tapes`, `walk` | | Chosen on the final notice. |
| `map.pin` | What it is: `home`, `relay` | 1 | Put the player's own pin at `Location`. |
| `pursuit.calm` | `None`, `detained` | Seconds | The chase starts over quietly and nobody can be detained for this long. |
| `player.detained` | | | Streets sends it when the Miliția have caught Ilie. Story answers with the fine, the stars the stage keeps and a place to stand. |
| `player.warm` | | Seconds of faster running | Hot water at home or at a fountain. |
| `toast` | | Seconds | Short English notice in `Text`. |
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

## Places

An actor that wants a continuous sound carries the tag `Audio:<bed>`, where the bed is a row in `beds` in `Data/audio/triggers.json` (`Audio:chatter`, `Audio:mill`, `Audio:gulls`, `Audio:fire`). Audio finds it and plays the bed while the listener is in range.

## Vehicle surfaces

Audio reads the road from the physical material's name: `asphalt` `concrete` `cobble` `gravel` `dirt` `grass` `mud` `sand` `snow` `water` `metal` `wood`. Anything else is asphalt.
