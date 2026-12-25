# Handling

How the cars drive, how that is measured, and what the numbers say. The tables and plots come from the handling course, see [Run it again](#run-it-again).

## What moves a car

A car is one rigid body in Chaos and up to six wheels that exist only as rays and numbers.

1. Physics runs at a fixed 120 Hz on its own thread. The picture shows a car between two finished steps, so 30 fps and 120 fps drive the same.
2. Up to seven rays per wheel feel the road around the front, bottom and back of the tyre. A kerb pushes the wheel back and up before it lets it over. Traffic uses three rays.
3. `AusteritySim` (Blood) takes the pedals, the rack and what each wheel stands on. It returns a force per wheel from the engine, clutch, gears, differential, brakes, springs, dampers, anti-roll bars and tyres.
4. `AusterityCarSim` puts those forces on the body at the contact points. That is the only thing that moves or turns a car. There is no lane help, no turning force and no speed limit.

Every car has its own numbers in `Data/vehicles/fleet.json`. `facts` come from period data. `tuned` is for feel. Change a number and restart.

### The parts a driver notices

| What | How |
| --- | --- |
| Weight moves | Springs and dampers per axle, centre of mass from the load. The roof rack of the Scara B is a second mass that leans late and settles late |
| Grip goes away slowly | The tyre peaks at 7 to 9.5 degrees of slip and keeps 80 % of its grip when it slides. The last third of the wheel's travel gives less and less, so the driver feels the end coming |
| The tyre answers late | A new slip angle needs 0.45 m of road to build up. At walking pace the car is lazy, at speed it is sharp |
| Lift off in a bend | The load goes to the front, the rear gets light and the nose tucks in |
| The wrong gear uphill | The engine falls off its torque and the car slows down. Nothing rescues it but a lower gear |
| Handbrake | Locks the rear wheels only. How far the car turns depends on speed, steering and the surface |
| Surface | Asphalt, concrete, cobbles, gravel, dirt, grass, sand, mud, snow, ice, rails and potholes have their own grip, roughness and rolling drag. Rain lays a film on all of them. Puddles float a tyre at speed |

## Controls

- **Keyboard**: the rack moves towards full lock while a key is held, returns faster when it is released and faster still when the opposite key asks for countersteer. The three speeds are `steer_keys` in the fleet file. Lock gets smaller with speed because of the steering aid, and the aid can be turned off. A held key also opens the wheel a little when the car turns faster than its grip can carry. Without that the Dacia at 80 km/h swung between 43 and 4 degrees a second with the key held. With it the car stays between 20 and 29. The handbrake switches it off, because then a slide is what the driver wants.
- **Pad**: the dead zone is the player's setting. A curve of 1.55 gives fine control around the centre. The throttle starts past the engine's own drag, so the first touch does something.
- **Aids**: countersteer help, stability help, anti-lock, automatic or manual gearbox. An aid moves the driver's own controls. It never pushes the car.

## The course

`Data/vehicles/course.json` describes a yard with 15 sections: parking, turning circle, standing start, stops from 50 and 90 km/h, slalom, a stop on wet cobbles, kerb with potholes, rails and a loose shoulder, lift-off in a bend, handbrake turn, hill restart in first and in third, a run at the hill, hairpin descent, and high speed with two lane changes.

A driver model drives each section once at 60 fps through the same inputs as a player, and its inputs are recorded. The same tapes are replayed at 30 and 120 fps. Any difference then comes from the frame rate and not from the driver.

### Results

At 60 fps on the pad. Every number is in [course.csv](handling/course.csv).

<!-- results -->
<!-- /results -->

![Standing start, stops and nose dive](handling/straight.svg)

![Slalom, lift-off and handbrake turn](handling/corners.svg)

![Kerb, potholes, hill and hairpins](handling/rough.svg)

### Badge swap

Could a driver tell the two cars apart with the badge covered? "Felt" means the two differ by more than a tenth, which is about where a driver notices.

<!-- badge -->
<!-- /badge -->

### Frame rate

The largest distance between two cars that got the same input tape at different frame rates. The replay has no driver who corrects, so a small difference in the first metres stays and grows until the end. The largest gap is in parking: at walking pace the 30 fps car creeps 0.2 to 0.4 km/h faster on the same pedal. A driver holds a speed and a line and would not see it.

<!-- rates -->
<!-- /rates -->

![The same tape at three frame rates](handling/frame-rate.svg)

### Keyboard and pad

<!-- keys -->
<!-- /keys -->

## Why not Chaos Vehicles

`AAusterityStockCar` is Unreal's own wheeled vehicle with the Dacia's mass, engine, gears, springs, brakes and tyre peak. Both cars do the same four tests in the same yard.

<!-- stock -->
<!-- /stock -->

![Our Dacia and the stock vehicle in the same tests](handling/stock.svg)

What the numbers come from, read in the engine's `WheelSystem.cpp`:

- **Side force.** A stock tyre pushes in proportion to its slip angle and is then cut off at the friction circle. A graph can replace the straight line, but the force follows the angle at once, and twice the load gives twice the grip. Ours has a peak, falls off past it and needs some distance to build up, so a slide announces itself and can be caught.
- **Wheel spin.** The stock wheel turns at road speed plus the torque the tyre could not hold, worked out anew in every step. A locked wheel loses a tenth of its speed per step, so how fast it locks depends on how long a physics step is. Ours has a mass that the engine, the brakes and the road turn against each other. Wheelspin, a locked wheel and a stall come out of that.
- **The road under the wheel.** A stock wheel asks for the ground once, with a ray or a swept shape. Ours takes seven rays along the tread under the player's car and three under others, so a kerb lifts the wheel before the axle is on it and a pothole narrower than the tyre does not swallow it.
- **Outside Unreal.** Our car is a function in the simulation library. All 32 vehicles run their tests in seconds without an editor, and a feel problem can be found and fixed there. The swinging keyboard car above was.

The stock vehicle would have given us less code of our own and Epic's debugging tools. For a slow city car the four points above matter more, so ours stayed.

## Run it again

```sh
Tools/ue test Austerity.Drive                   # limits for both cars, water, damage, boarding, T
Tools/ue test Austerity.Measure -Measure=Saved/Measure   # 60 fps, the same tapes at 30 and 120, the keyboard, the stock vehicle
Tests/drive/report.py Saved/Measure docs/handling
Tests/drive/stock.py Saved/Measure/stock docs/handling
Tests/drive/fleet.sh                            # all 32 vehicles without Unreal, in seconds
```

To look at a section, start `/Engine/Maps/Entry?game=/Script/Engine.GameModeBase` with `Tools/ue game` and `-Course=<folder>`. `-CourseCars=0,7`, `-CourseWeather=dry,wet`, `-CourseOnly=slalom,kerb`, `-CourseKeys`, `-CourseReplay` and `-CourseShots=0.5` with `-CourseView=all` choose a part of the course. Every run writes one CSV with speed, gear, engine speed, steering, pedals, slip, yaw rate, wheel loads and suspension travel, and one line per result in `summary.csv`.
