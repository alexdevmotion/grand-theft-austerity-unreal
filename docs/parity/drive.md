# Drive

Status: `missing`, `partial`, `playable` or `verified`. A row counts only with proof that ran.

| Feature | Original | Status | Proof |
| --- | --- | --- | --- |
| One car class for all 32 vehicles, numbers from `fleet.json` | `src/fleet.ts` | verified | `Austerity.Drive.Fleet`, `Austerity.Drive.Rest` |
| Engine, gearbox, tyres and suspension at 120 Hz | `src/motor.ts` `Powertrain` | verified | `Austerity.Drive.Handling`, telemetry in [handling.md](../handling.md) |
| Keyboard: rise, hold, release and countersteer. Pad: curve, dead zone and rumble. Automatic or manual gearbox, four aids | `src/controls.ts`, `src/controller` | playable | `Tests/sim/vehicles.c`, the course on keys in [handling.md](../handling.md). Rumble has not been felt on a real pad |
| Handling course: 17 sections, two cars, dry and wet, 30, 60 and 120 fps | new | verified | `Tools/ue test Austerity.Measure -Measure=<folder>`, numbers in [course.csv](../handling/course.csv), plots in [handling.md](../handling.md) |
| Walk to a free door, round the bumper if needed, get in, get out | `src/motor.ts` `Transfer` | playable | `Austerity.Drive.Boarding`, `Tests/functional/garage-drives.json`, and `escape-wing.json` in the packaged app: from behind the barrier to the wheel in 2.9 s |
| No headway for a second and a half: round the other bumper or to the other door | new | verified | `Austerity.Drive.Barrier`: a barrier at the nose, the passenger's door blocked, a body that cannot move |
| The player's own empty car seats him within three seconds of the first press, whatever is in the way | new | verified | `Austerity.Drive.Barrier`: walled in, unable to move, and pressing again and again |
| Hail a moving car and pull its driver out | `src/takeover.ts` | playable | `Austerity.Drive.Takeover` |
| A blocked door or a change of mind ends it cleanly | `checkDoor` | playable | `Austerity.Drive.Interrupted` |
| With somebody at the driver's door one gets out on the other side | new | verified | `Austerity.Drive.Interrupted`: an officer who waits there, and one who arrives while the door opens |
| Chase, cockpit and bonnet cameras, look around and back | `src/render/camera-arm.ts`, `src/render/driver.ts` | playable | Pictures from `-CourseView=all` and `garage-drives` |
| Cockpit: needles, steering wheel, pedals, lever, handbrake, wipers, demister, pendant | new | playable | Pictures from `-CourseView=all` and `garage-drives` |
| Mirrors that show the road behind. One small capture per frame, only in the cockpit | `src/render/rearview.ts` | playable | Picture `sunset-cockpit` from `garage-drives`: the car behind is in the mirror |
| Headlamps, tail, brake, reverse, indicators, beacon | `src/render/headlamps.ts` | playable | Pictures from `garage-drives` at night |
| Damage has a direction and changes the handling. An extreme hit takes one wheel | new | verified | `Austerity.Drive.Damage` |
| With a free road behind it, a car gets away from a kerb: hung across it, after a crash, and with any one wheel lost | new | verified | `Austerity.Drive.BackOut`: Dacia, Tico and a rear-wheel-drive BMW. The sections `backout` and `post` of the course |
| Lamps, glass and bumpers break. The hit zone crumples: the material moves its vertices, the collision hulls keep their shape | `src/models/vehicles/damage.ts` | playable | `Austerity.Drive.Damage`, `-Atelier` pictures of three dented cars from the packaged app |
| Hold T by the car: 2.5 seconds with the spanner put it right | `src/simulation.ts` | playable | `Austerity.Drive.Damage` |
| T brings the car | `src/simulation.ts` | playable | `Austerity.Drive.Call`, `garage-drives` |
| Deep water drowns the engine, then a tow to dry ground with the dents kept | `src/water.ts` | playable | `Austerity.Drive.Water` |
| Damage, fuel and engine survive a checkpoint | `src/checkpoint.ts` | verified | `Austerity.Drive.Checkpoint` |
| Garage: 31 cars in Sunset, Night and Pursuit without touching the campaign | `src/garage.ts` | playable | `Tests/functional/garage-drives.json` drives three cars in the three modes |
| Turntable with opening doors and a damage preview | `src/garage.ts` | playable | `-Atelier` pictures of three cars from the packaged app: shut, doors open, dented |

## Missing

- The bonnet and the boot lid stay shut on the turntable. Their meshes have no underside, so an open one looks like a hole.
- The deformed metal is only seen. The collision hulls keep their shape.
- On a crumpled nose the letters of the number plate sink into the plate.
- The wheel that an extreme hit takes off falls and rolls, but nothing can pick it up again. The spanner puts a new one on.
- Rumble and the pad curve were tested with recorded input and not with a pad in the hand.
- The keyboard drives four of the 17 sections: slalom, kerb, hairpins and high speed. The rest is driven on the pad model only.

## Not checked in the packaged app

- The handling course on its own map. The package that was driven, with a Dacia and a Tico, had no such map and built the yard out at sea instead.
- Mirrors at night. By day they show the road behind.
- Dents since the last work on the cars' materials. The pictures of three dented cars come from an earlier package.
- The three-second limit at the own car. It passed in the test world, the package that was played is older than the limit.

## How a body gets into a car

The vehicle decides where the body is. The body decides how that looks.

1. On `vehicle` (F) the pawn finds the nearest actor with `IAusterityVehicle` and calls `BeginBoarding(this)`. The car stops, picks a door and shows a notice if there is none. `State->StoryVehicle` is the player's own car: empty, it never refuses. Calling it again on the way changes nothing.
2. Every frame `BoardingPose(this, Pose)` returns true while the move runs. In `Stopping` stand still. In `Walking` walk to `Goal` at `Pace` with normal movement. In `Entering`, `Leaving` and `Pulled` put the body at `Pose.Body` without collision and drive the animation with `Progress`, `Seat`, `Hand`, `Grip` and `Haul`.
3. `IAusterityPassenger::BoardingEnded` says how it ended. On `Seated` the body attaches itself to the vehicle at `Where`, and the player's controller already possesses the car. F in the car starts `Leaving`: the controller goes back to the body as soon as the door opens.
4. Pressing F again while stopping or walking calls `CancelBoarding`.
5. A driver with a body gets `Pulled` poses through the same call. Without one, `vehicle.driver_out` says where the crowd may put somebody.
