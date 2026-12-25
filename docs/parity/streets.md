# Streets

Rules are plain C++ in `Source/AusterityStreets/Private/Core` and run without the engine: `Tests/streets/run.sh`, or `run.sh sweep` for 240 chases. The Miliția's numbers come from the Blood library (`aus_*`).

In the game: `Tools/ue test Austerity.Streets`, the scripts `Tests/functional/patrol-car.json` and `arrest.json`, and these arguments for `Tools/ue game /Game/Maps/Romania -RenderOffscreen`:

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
@@ROWS@@
