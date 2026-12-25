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

`Data/vehicles/course.json` describes a yard with 17 sections: parking, turning circle, standing start, stops from 50 and 90 km/h, slalom, a stop on wet cobbles, kerb with potholes, rails and a loose shoulder, lift-off in a bend, handbrake turn, a kerb at 45 degrees and one with a lamp post behind it, each followed by backing out, hill restart in first and in third, a run at the hill, hairpin descent, and high speed with two lane changes.

A driver model drives each section once at 60 fps through the same inputs as a player, and its inputs are recorded. The same tapes are replayed at 30 and 120 fps. Any difference then comes from the frame rate and not from the driver.

### Results

At 60 fps on the pad. Every number is in [course.csv](handling/course.csv).

<!-- results -->
| Measure | Dacia 1300 | Daewoo Tico |
| --- | --- | --- |
| 0 to 50 km/h, s | 5.5 | 5.1 |
| 0 to 100 km/h, s | 17.1 | 16.7 |
| Stop from 50 km/h, m, dry / wet | 12.1 / 15.9 | 11.5 / 15.3 |
| Stop from 90 km/h, m, dry / wet | 36.6 / 49.4 | 34.8 / 47.9 |
| Stop from 50 km/h on wet cobbles, m | 20.3 | 19.6 |
| Slalom, s, dry / wet | 25.1 / 29.2 | 25.1 / 28.7 |
| Roll through the slalom, degrees side to side | 10.1 | 6.1 |
| Peak side force in the slalom, m/s² | 7.1 | 6.2 |
| Dive in the stop from 90 km/h, degrees | 6.3 | 3.0 |
| Turning circle at the middle of the car, m | 7.9 | 6.9 |
| Kerb at 30 km/h, peak up, m/s² | 31.4 | 47.1 |
| Handbrake turn, degrees, dry / wet | 189 / 204 | 194 / 249 |
| Hill restart in first, km/h after 11 s | 49.4 | 39.5 |
| Hill restart in third, km/h after 11 s | 0.0 | 0.0 |
| Hairpin descent, s, dry / wet | 37.1 / 41.4 | 36.3 / 41.2 |
| Top speed in the high-speed section, km/h | 108.0 | 108.4 |
<!-- /results -->

![Standing start, stops and nose dive](handling/straight.svg)

![Slalom, lift-off and handbrake turn](handling/corners.svg)

In the high-speed section two puddles, 16 mm deep, lie across the lane at 107 km/h. The tyres float for about a second and the car goes straight on, whatever the driver does. Then the grip comes back all at once. The Dacia slides by up to 12 degrees in the dry and 19 in the rain. The lighter Tico slides by 32 and 72 degrees, and the driver on the pad catches both. On the keyboard in the dry the Tico keeps weaving and ends its stop across the road. The tyres begin to float at 44 km/h in water that deep. Slower than that, the same puddles only splash.

![Kerb, potholes, hill and hairpins](handling/rough.svg)

Two sections drive over a 15 cm kerb at 45 degrees with the brakes on and back out again. The Dacia is on the kerb at 42 km/h and the Tico at 52, in the rain at 27 and 41. Neither is damaged. In the first 3 seconds after it stands the Dacia backs away 6 to 7 m and the Tico 9 m. Behind the second kerb stands a lamp post that does not give, hit at 44 to 58 km/h. It crushes the nose, and the car still backs away: the Dacia by 2.4 to 2.8 m in 3 seconds, the Tico by 9 to 15 m.

### Badge swap

Could a driver tell the two cars apart with the badge covered? "Felt" means the two differ by more than a tenth, which is about where a driver notices.

<!-- badge -->
| With the badge covered | Dacia 1300 | Daewoo Tico | Apart | Felt |
| --- | --- | --- | --- | --- |
| Engine speed at 60 km/h | 4546 rpm | 4509 rpm | 1 % | no |
| Gear changes to 95 km/h | 2  | 3  | 40 % | yes |
| Time to 50 km/h | 5.5 s | 5.1 s | 7 % | no |
| Roll in the slalom, side to side | 10.1 degrees | 6.1 degrees | 50 % | yes |
| Delay from the wheel to the turn | 0.133 s | 0.067 s | 67 % | yes |
| Nose dive in the stop from 90 km/h | 6.3 degrees | 3.0 degrees | 71 % | yes |
| Suspension travel over the kerb, front left | 0.219 m | 0.188 m | 15 % | yes |
| Jolt over the kerb and potholes | 21.6 m/s² | 37.2 m/s² | 53 % | yes |
| Pitching over the kerb and potholes | 8.6 degrees | 10.2 degrees | 16 % | yes |
<!-- /badge -->

### Frame rate

The largest distance between two cars that got the same input tape at different frame rates. The replay has no driver who corrects, so a small difference in the first metres stays and grows until the end. In most sections that is less than a metre. In parking it comes from the pedal: at walking pace the 30 fps car creeps 0.2 to 0.4 km/h faster. A driver holds a speed and a line and would not see it. Two cases go further apart, because they multiply the smallest difference: the Tico that slides out of the puddles, 9 m, and the Tico that spins off the lamp post, 11 m.

<!-- rates -->
| Section | Car | Driven, m | Largest gap 30 to 60 fps, m | Largest gap 120 to 60 fps, m |
| --- | --- | --- | --- | --- |
| parking | Dacia 1300 | 71 | 2.90 | 0.51 |
| parking | Daewoo Tico | 71 | 3.52 | 0.75 |
| turning | Dacia 1300 | 74 | 0.30 | 0.10 |
| turning | Daewoo Tico | 78 | 0.19 | 0.08 |
| launch | Dacia 1300 | 297 | 0.46 | 0.23 |
| launch | Daewoo Tico | 293 | 0.46 | 0.23 |
| stop50 | Dacia 1300 | 53 | 0.25 | 0.14 |
| stop50 | Daewoo Tico | 49 | 0.23 | 0.12 |
| stop90 | Dacia 1300 | 249 | 0.90 | 0.23 |
| stop90 | Daewoo Tico | 235 | 0.46 | 0.21 |
| slalom | Dacia 1300 | 274 | 0.34 | 0.13 |
| slalom | Daewoo Tico | 273 | 0.32 | 0.27 |
| cobbles | Dacia 1300 | 261 | 0.53 | 0.21 |
| cobbles | Daewoo Tico | 260 | 1.00 | 0.51 |
| kerb | Dacia 1300 | 317 | 0.57 | 0.44 |
| kerb | Daewoo Tico | 318 | 2.33 | 2.49 |
| liftoff | Dacia 1300 | 296 | 0.51 | 0.30 |
| liftoff | Daewoo Tico | 298 | 0.77 | 0.18 |
| handbrake | Dacia 1300 | 48 | 0.44 | 0.11 |
| handbrake | Daewoo Tico | 50 | 0.34 | 0.16 |
| backout | Dacia 1300 | 114 | 0.26 | 0.13 |
| backout | Daewoo Tico | 120 | 0.26 | 0.13 |
| post | Dacia 1300 | 99 | 0.26 | 0.13 |
| post | Daewoo Tico | 131 | 0.27 | 11.46 |
| hill1 | Dacia 1300 | 81 | 0.30 | 0.11 |
| hill1 | Daewoo Tico | 86 | 0.31 | 0.09 |
| hill3 | Dacia 1300 | 0 | 0.00 | 0.00 |
| hill3 | Daewoo Tico | 0 | 0.00 | 0.00 |
| climb | Dacia 1300 | 245 | 0.21 | 0.14 |
| climb | Daewoo Tico | 245 | 0.20 | 0.19 |
| hairpin | Dacia 1300 | 440 | 1.90 | 1.02 |
| hairpin | Daewoo Tico | 439 | 4.55 | 0.59 |
| highspeed | Dacia 1300 | 1223 | 0.63 | 0.97 |
| highspeed | Daewoo Tico | 1225 | 9.04 | 1.36 |
<!-- /rates -->

![The same tape at three frame rates](handling/frame-rate.svg)

### Keyboard and pad

<!-- keys -->
| Section | Car | Pad, s | Keyboard, s | Largest slide on the keyboard, degrees |
| --- | --- | --- | --- | --- |
| slalom | Dacia 1300 | 25.1 | 25.4 | 3.8 |
| slalom | Daewoo Tico | 25.1 | 25.1 | 1.6 |
| kerb | Dacia 1300 | 40.0 | 40.0 | 0.6 |
| kerb | Daewoo Tico | 40.0 | 40.0 | 1.1 |
| hairpin | Dacia 1300 | 37.1 | 37.9 | 5.0 |
| hairpin | Daewoo Tico | 36.3 | 37.2 | 6.0 |
| highspeed | Dacia 1300 | 51.4 | 52.2 | 10.2 |
| highspeed | Daewoo Tico | 52.1 | 51.7 | 43.4 |
<!-- /keys -->

## Why not Chaos Vehicles

`AAusterityStockCar` is Unreal's own wheeled vehicle with the Dacia's mass, engine, gears, springs, brakes and tyre peak. Both cars do the same four tests in the same yard.

<!-- stock -->
| Measure | Ours | Stock Chaos |
| --- | --- | --- |
| Stop from 50 km/h, m | 12.3 | 14.3 |
| Dive in that stop, degrees | 6.3 | 5.6 |
| Stop from 50 km/h on wet cobbles, m | 14.8 | 15.8 |
| Most side force at 60 km/h, m/s² | 7.6 | 7.2 |
| Lock where it peaks, share of full | 0.24 | 1.00 |
| Lock between 80 % of the peak and the peak | 0.08 | 0.42 |
| Side force left at full lock, share of the peak | 0.93 | 0.97 |
| Pitch over the kerb and potholes, degrees | 8.4 | 7.6 |
| Sharpest vertical jolt there, m/s² | 14 | 18 |
| Slowest speed there, km/h | 31.9 | 33.2 |
<!-- /stock -->

![Our Dacia and the stock vehicle in the same tests](handling/stock.svg)

What the four tests say: the two cars are close in a stop and over a kerb. The clear difference is the steering at 60 km/h. The stock car needs most of its lock for the grip that ours has at a quarter. On dry asphalt ours keeps 93 % of its side force at full lock, so the peak is real but shallow.

The reasons we kept ours are not all in that table. Read in the engine's `WheelSystem.cpp`:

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
