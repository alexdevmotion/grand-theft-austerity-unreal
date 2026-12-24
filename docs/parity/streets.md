# Streets

Rules are plain C++ in `Source/AusterityStreets/Private/Core` and run without the engine: `Tests/streets/run.sh`, or `run.sh sweep` for 240 chases. The game is checked with `-StreetsYard` (a grey city made of the exported collision boxes), `-StreetsShots=` and `-StreetsChase=<style>,<stars>[,<give up after>]`. Traces and pictures go to `Saved/Streets`.

| Feature | Source | Status | Proof |
| --- | --- | --- | --- |
| Lanes, junctions, working lights, right of way | `src/streets/roads.ts`, `traffic.ts` | partial | `Tests/streets/soak.cpp`: 30 minutes, 150 vehicles, no red light passed. Runs in the game with 167 vehicles at 0.5 ms a frame |
| Headways, overtaking, horns, annoyed drivers | `src/streets/traffic.ts` | partial | `Tests/streets/soak.cpp` |
| Trams that run and stop | `src/streets/transit.ts` | partial | `Tests/streets/soak.cpp` |
| Heat from witnessed acts, stars, search, blue stars | `docs/militia.md` | partial | `Tests/streets/pursuit.cpp` |
| Formation of five, ramming, boxing in, arrest | `docs/militia.md` | partial | `Tests/streets/pursuit.cpp`: a driver who stops is caught in every car at every star count |
| Roadblocks with a gap | `docs/militia.md` | partial | `Tests/streets/pursuit.cpp sweep`: set up in every four- and five-star chase, passed cleanly in some |
| Shots with a warning | `src/combat/patrol-fire.ts` | partial | `Tests/streets/pursuit.cpp` |
| Helicopter from four stars | `docs/militia.md` | partial | Compiled, not looked at yet |
| Taking an occupied car | `docs/militia.md` | partial | Written against the vehicle contract, not proven with a real car |
