# Streets

Rules are plain C++ in `Source/AusterityStreets/Private/Core` and run without the engine: `Tests/streets/run.sh`, or `run.sh sweep` for 240 chases. The Miliția's numbers come from the Blood library (`aus_*`).

In the game: `Tools/ue test Austerity.Streets`, the scripts `takeovers.json`, `five-stars.json` and `arrest.json` in `Tests/functional`, and these arguments for `Tools/ue game /Game/Maps/Romania -RenderOffscreen`:

| Argument | What it does |
| --- | --- |
| `-StreetsChase=<style>,<stars>[,<give up after>]` | A scripted driver at AFI. Writes `chase-<style>-<stars>.csv` and a picture of the end |
| `-StreetsSuite=7:5,15:5,9:5,21:5,7:5:12` | Several chases one after another |
| `-StreetsTake=car,patrol,van` | Takes an occupied car, a patrol car and the Ministry's van |
| `-StreetsShots=5,20 -StreetsCam=x,y,z,yaw,pitch` | Pictures at these seconds, from a fixed camera |
| `-StreetsQuit=600` | Lets it run. A line every five seconds goes to `soak.csv` |
| `-StreetsBlackout`, `-StreetsPeriod=1989`, `-StreetsYard` | Power cut, the cars of 1989, a grey city made of the collision boxes |

Traces and pictures go to `Saved/Streets`.

| Feature | Source | Status | Proof |
| --- | --- | --- | --- |
| Lanes, junctions, working lights, right of way, room for sirens | `src/streets/{roads,traffic,priority}.ts` | verified | `Tests/streets/soak.cpp`, without the engine: 10 minutes, 487 km, 0 red lights, 0 collisions, longest wait 50 s. In the game around AFI for a few minutes at a time: 192 vehicles, 0 red lights, 0 collisions (`soak.csv`). The ten minutes have not been run in the game |
| Headways, overtaking, horns, annoyed drivers, braking for people | `src/streets/traffic.ts` | playable | `Tests/streets/soak.cpp`, `incidents.cpp` |
| Trams and buses that keep to their stops | `src/streets/traffic.ts` | playable | `Tests/streets/soak.cpp`: 22 tram and 8 bus calls in 10 minutes. Meshes from `Tools/blender/streets/coaches.py` |
| Parked cars | `src/scenery.ts`, `src/city/` | verified | `Tests/streets/parking.cpp`: 1980 cars, none in a lane, a wall or a doorway |
| Ring road, seaside and mountain traffic, mix by district and period | `src/streets/{orbital,capital,pass-traffic}.ts`, `docs/fleet.md` | playable | `Tests/streets/country.cpp`: outskirts, seaside and mountains. `Data/streets/traffic.json` |
| Accidents, queues and closed lanes that never cut the story off | `src/life/`, `docs/city.md` | playable | `Tests/streets/incidents.cpp`: 25 crashes and 2 queues at 9 places, always a way past, longest wait 163 s |
| Power cuts: dead signals, junctions taken in turn | `docs/city.md` | verified | `Tests/streets/incidents.cpp`. On the Romania map in 1989 with `-StreetsPeriod=1989 -StreetsBlackout`: dead signals and lamps, 192 vehicles, no collision in 30 s, 0.7 to 0.8 ms a frame (picture looked at) |
| Heat from witnessed acts, stars, search, blue stars | `docs/militia.md` | verified | `Tests/streets/pursuit.cpp`. In the game: `chase-7-3.csv`, escaped through the search |
| Officers on the beat and patrol cars in traffic | `docs/militia.md` | playable | `Tests/streets/beat.cpp`: 9 places, someone on the beat 99% of the time, all join a chase |
| Formation of five, ramming, boxing in, arrest | `docs/militia.md` | verified | `Tests/streets/pursuit.cpp`. On the Romania map at five stars: ARO caught after 29 s, DAC after 29 s, 930 after 44 s, a Tico that stops after 32 s (`chase-*.csv`) |
| Pursuits out of town: avenues, seaside, mountain road | `src/streets/{capital-patrol,orbital,pass-patrol}.ts` | playable | `Tests/streets/pursuit.cpp`: 18 chases at two, three and five stars, all decided within 95 s, whoever stops is arrested. Not filmed in the game |
| Five cars waiting on the grid for the garage's hardest mode | `src/garage.ts` | verified | `Tests/functional/five-stars.json` passes in the editor build and in package 3: five patrols wait 22 s, go when the player does, arrest the Tico and stand on the grid again. A picture shows the pack behind the Tico at dusk. `Tests/streets/pursuit.cpp` |
| Escapes | `docs/militia.md` | verified | The first act in package 2: `Tests/functional/escape.json` passes, 541 m in 67 s from the Dacia to Victoriei. On the Romania map: Tico at three stars 31 s and 0.4 km, at five stars 61 s and 0.8 km with 26 units after it |
| Roadblocks with a gap, called on the radio | `docs/militia.md` | playable | `run.sh sweep`: set up in every four- and five-star chase. On the Romania map in the chases with the Tico, the ARO and the 930 (`roadblock.png`) |
| Shots with a warning | `src/combat/patrol-fire.ts` | playable | `Tests/streets/pursuit.cpp`. On the Romania map 6 to 9 in a five-star chase |
| Helicopter with a searchlight from four stars | `docs/militia.md` | verified | `Private/Helicopter.cpp`, `Tools/blender/streets/coaches.py`. In package 3 over the 930 at five stars with its light on (`helicopter.png`), in the editor build over the avenue at dusk. Pictures looked at |
| Taking an occupied car, a patrol car or the van | `docs/militia.md` | verified | `Tests/functional/takeovers.json` passes in the editor build and in packages 2 and 3: with the keyboard, a Dacia, a patrol car and the Ministry's van, each with its driver left in the road, two or three stars and the medal |
| Detention, release and the point to try again from | `docs/militia.md`, `src/checkpoint.ts` | verified | `Tests/functional/arrest.json` passes in package 2, not repeated in later ones: standing still on foot at two stars ends in an arrest after 22 s. In the first act the story answers with the fine and Ilie stands by the Dacia again (`escape.json`) |
| 60 cars around AFI inside 2.5 ms | the brief | verified | 192 vehicles, 59 to 93 of them within 180 m, up to 12 real: 0.7 to 1.25 ms a frame with a chase on, worst 6 ms after loading |
