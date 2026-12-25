# Testing

`Tools/ue test Austerity` runs everything. `Tools/smoke.sh` runs `Austerity.Core`, which needs no map.

## Scripts

`Tests/functional/*.json` and `Tests/perf/*.json` are played by `UAusterityHarness` with the same key events a keyboard sends. The scripts work in three places:

    Tools/ue test Austerity.Functional.<name>                       in the editor
    Tools/ue game /Game/Maps/Romania?Start=story -AusterityPlay=<name>                         in a game window
    <app>/Contents/MacOS/Austerity /Game/Maps/Romania?Start=story -AusterityPlay=/full/path.json   in the packaged game

`Tools/play.sh` plays all of them in the packaged game, one after the other, and writes a table to `Saved/Play/results.txt`. Give it names to play only those. `story:city` and `story:block` play the whole campaign to that ending. `--again` leaves out what has already passed with this build of the app.

Without `?Start=` the game opens on its title screen, and the first E starts a new story and undoes what the script has done so far. `Tools/play.sh` uses `story`, or the `"start"` a script names at its top level (`free`, `title`).

Results go to `Saved/Harness/<name>/`: `result.json`, `log.txt`, `frames.csv` and the pictures.

Every script starts as a new player. Its saves go to `ScriptProgress/` in the results folder, so a run never touches your own progress, and every measurement uses the default preset.

`limit` is the time a script may take, in seconds. It counts from the first frame the map draws, and stands still while another session loads. Loading has its own `load_limit`, 1800 seconds unless the script says otherwise, because a cold shader cache can hold back the first frame for minutes. `"strict": true` ends the run at its first failure, for long scripts where every step needs the one before it.

Positions are in the original's metres, as in `Data/world`. `anchor` names a place in `Data/world/anchors.json`, such as `sites.brief`, `story.dacia` or `contacts.mara`.

| Step | What it does |
| --- | --- |
| `{"wait": 2}` | Waits |
| `{"keys": ["W", "LeftShift"], "hold": 3}` | Holds keys. Without `hold` it taps them |
| `{"press": ["W"]}`, `{"release": ["W"]}` | Holds a key across steps |
| `{"axes": {"MouseX": 200}, "seconds": 1}` | Moves the mouse (per second) or a pad stick |
| `{"teleport": {"anchor": "sites.meter", "dx": 1}}` | Moves the player, or the car the player drives. Takes `x`, `z` and `yaw` in place of an anchor |
| `{"teleport": {"beside": "Civilian", "side": -1}}` | Stands at the door of the nearest car with that kind of driver: `Nobody`, `Civilian` or `Militia` |
| `{"walk": {"to": "contacts.mara", "radius": 2}, "run": true}` | Faces the place and holds W until it is there. `path` takes points to pass on the way |
| `{"start": "continue"}` | Loads the level again with that session, as the menu does |
| `{"take": 0}` | Sits in the nearest car of that registration number. `-1` takes any |
| `{"drive": {"via": ["sites.alex"], "speed": 60}, "seconds": 40}` | The automatic driver follows the lanes. `path` takes points, `pass` takes metres along the mountain road. It moves over for cars and people in its way, waits behind a queue, and backs out when it is stuck. After `patience` seconds without progress (default 45) the step fails. `halt` comes to rest at the end. `until` ends it early |
| `{"fight": {"people": ["doru"], "moves": [["J", 1.1], ["", 0.3], ["G", 0.7]], "radius": 12}, "seconds": 60, "until": {...}}` | Keeps the nearest one still standing in the middle of the view and repeats the keys, each for its seconds. An empty key is a rest. `until` takes the same words as `expect` and ends it early |
| `{"camera": {"via": [[0, 0]], "speed": 50, "height": 2}, "seconds": 20}` | Flies a camera along the same kinds of path |
| `{"impact": 30}` | Hits the front of the player's car, for that much damage |
| `{"quality": 0}` | Chooses a preset as the Picture page does: 0 Performance, 1 Mac 60, 2 Cinema |
| `{"stars": 5}`, `{"money": 75}`, `{"console": "stat fps"}`, `{"event": {"name": "cue", "id": "seal"}}` | Changes the state |
| `{"profile": {"plan": {"archive": {"done": ["viteza"]}}}}` | Replaces sections of the Profile slot, for what an earlier evening unlocks |
| `{"panel_act": {"act": "choose", "id": "take"}}` | Answers the open panel as the UI would ([panels.md](panels.md)) |
| `{"panel_result": "{...}"}` | Closes the open panel with that result |
| `{"shot": "gate"}` | Saves a picture |
| `{"expect": {...}, "within": 5, "because": "..."}` | Fails unless it becomes true in time. `"again": {"keys": ["E"], "every": 6}` taps the keys again until it does, for a door that somebody is standing in |

`"repair": 100` on a timed step keeps the car whole while it runs.

Add `"segment": "name"` and `"warmup": 3` to a timed step to record its frames for [performance.md](performance.md).

Expectations: `objective`, `stars`, `stars_min`, `stars_max`, `money_min`, `money_max`, `panel`, `vehicle`, `style`, `engine`, `speed_min`, `speed_max`, `condition_min`, `condition_max`, `rain_min`, `height_min`, `moved_min` (metres since the step began), `near` (`anchor`, `radius`), `heard` (`name`, `id`, `times`), `saved` (`slot`, `section`, `field` such as `rules.stage`, `equals`) and `actors` (`class`, `min`, `max`, `radius`).

`take`, `teleport`, `impact`, `profile` and `panel_result` are shortcuts. A script that uses them does not prove the part it skips.
