# Away: metro, mountains and coast

Owner: `away` (`Source/AusterityAway`). Original sources are `src/metro/*`, `src/life/transit.ts`, `src/carpati/*` and `src/litoral/*`.

- **verified**: a script in `Tests/functional` played it in the running game and the pictures were looked at.
- **playable**: reached and used in the running game, with something named that was not checked.
- **partial**: written, but not yet reached in the running game, or a named piece is missing.
- **missing**: not there.

"Rules" means `Tests/away/run.sh`, which compiles the rules alone and plays them without the engine. It proves the logic, not that a player can get there.

The runs below are from the night of 25 December 2026: the editor's game build, package 2 (coast) and package 3 (rally). Their pictures are not in Git; `Tools/play.sh` plays a script again.

## Magistrala II

| Feature | Status | Proof |
| --- | --- | --- |
| Four stations, their stairs, one leu at the turnstile | playable | `metro.json`: down by the stairs at Piața Unirii, up at Piața Romană. `metro-moved.json`: Universitate and Piața Victoriei. Not checked: the stairs down at the other three |
| Two Arad trains at once, one each way, doors on the platform's side, dwell and departure from the original's timetable | verified | `metro.json` |
| Riding along inside the moving train, first person | playable | `metro.json`: Unirii to Romană in one ride. Not checked: walking about at full speed |
| Seats | partial | He could hardly sit, because a door was always nearer. E now takes the seat he looks at (rule test). Not seen in the game yet. No seated move of his own |
| The change of station half way through the tunnel | verified | `metro.json`, twice |
| Announcements, clocks, line board | playable | `metro.json`: board, clocks and subtitles. Not checked: the voices by ear |
| Getting off by holding the stop, leaving by the stairs | verified | `metro.json` |
| Anything else that moves him ends the visit and hides the board | playable | `metro-moved.json`: a teleport off the platform. An arrest and the hospital go through the same check, but were not played, nor was a teleport off a moving train |
| No way down while the Miliția is after him | partial | Not run yet |
| Lost property: four things, the box, 23 lei for each | partial | Rules. The booth says where to look. Not checked: finding a thing and handing it in |
| Passengers and people waiting | playable | `metro.json`. They are simple figures, not the cast |
| One-leu buses | see `story.md` | Story owns the ticket and the ride |

## Transfăgărășan

| Feature | Status | Proof |
| --- | --- | --- |
| Bears in groups, warnings with a direction, charge and swipe | verified | `pass-bears.json`, by night and by day |
| Safe areas | playable | `pass-bears.json`: nobody follows him into the A.C.R. yard. Not checked: the other areas |
| No bears on the road during a rally | partial | Rules |
| Bow on 7 and spray on 8 | playable | `pass-bears.json`: three arrows hit and the spray empties its cells. Not checked: that the spray turns a bear round. The right hand does not hold the string. Not checked: both are handed back below the mountain |
| Salvamont drives the bears off when he falls | verified | `pass-bears.json` |
| Flares | partial | Not run yet |
| Four A.C.R. routes: navigator, gates, times, medals, best times kept | partial | `pass-rally.json`: the club's Dacia, the countdown, the clock and the navigator on the first route. The automatic driver hit the wall in the first bend, so no finish, medal or best time was seen |
| Cable car, 46 s each way, with the rope's sag and the pylons | partial | Not run yet |
| Cheese to the chalet, road book stamps, postcards, the letter at home | partial | One stamp, at the A.C.R. gate. The rest was not run yet. `life.goods` for bread and cake needs a listener |
| The mechanic at the foot of the pass | partial | Not run yet |
| Clerks behind the counters, two hikers on the lake path | partial | Mircea and Toma stand at their desks. The rest was not run yet |

## Costinești

| Feature | Status | Proof |
| --- | --- | --- |
| B.T.T. pass and a room at Hotel Forum | playable | `coast-holiday.json`: the pass, and sleep until 11:30. Not checked: sunrise and the evening |
| The lost key to 208 | partial | Cătălin asks for it at the Obelisk. Not checked: finding it and giving it back |
| The obelisk and the wreck as places to visit | partial | The wreck is in the pictures of the swim. Neither was visited |
| Radio Vacanța dedications | partial | The desk opens and the station greets the beach. No dedication was bought |
| Volleyball, Ilie and Dana against Mircea and Ana | partial | Not run yet. The players use their ordinary moves |
| Chess with the three studies | playable | `coast-holiday.json`: mate in the first study, by its card and prize. Not checked: the other two |
| Disco Ring dance | partial | `coast-holiday.json`: music, half a minute, the jury. No arrows came, which is fixed but not seen again. The music does not go through the audio area's faders |
| Swimming, buoys, the timed swim | playable | `coast-water.json`: the swimming school with steering help, medal and prize. In slow frames he swam faster than the clock, which is fixed but not seen again. Not checked: walking into the sea |
| Rowing on the sea | partial | `coast-water.json`: he rows, turns and lands. That package had no boat to see. The hands do not hold the oars |
| Rowing on the lake and the regatta | partial | Not run yet |
| Guests on the sand with hints, beach balls to kick, dancers at Ring in its hours, clerks behind the counters | partial | Dancers and clerks are in the pictures. Not checked: hints and balls. The cast has no swimwear, so everybody wears street clothes |
| The holiday car home | partial | Not run yet |
