# Away: metro, mountains and coast

Owner: `away` (`Source/AusterityAway`). Original sources are `src/metro/*`, `src/life/transit.ts`, `src/carpati/*` and `src/litoral/*`.

- **verified**: a script in `Tests/functional` played it in the running game and the pictures were looked at.
- **playable**: reached and used in the running game, with something named that was not checked.
- **partial**: written, but not yet reached in the running game, or a named piece is missing.
- **missing**: not there.

"Rules" means `Tests/away/run.sh`, which compiles the rules alone and plays them without the engine. It proves the logic, not that a player can get there.

The runs below are from the night of 25 December 2026: the editor's game build, package 4 (coast, cable car, errands) and package 5 (metro, bears, volleyball, rally). Their pictures are not in Git; `Tools/play.sh` plays a script again.

## Magistrala II

| Feature | Status | Proof |
| --- | --- | --- |
| Four stations, their stairs, one leu at the turnstile | playable | `metro.json`: down by the stairs at Piața Unirii, up at Piața Romană. `metro-moved.json`: Universitate and Piața Victoriei. Not checked: the stairs down at the other three |
| Two Arad trains at once, one each way, doors on the platform's side, dwell and departure from the original's timetable | verified | `metro.json` |
| Riding along inside the moving train, first person | playable | `metro.json`: Unirii to Romană in one ride. Not checked: walking about at full speed |
| Seats | playable | `metro-moved.json`: E by the seat he looks at sits him down, and he rides on seated. Not checked: getting up again. No seated move of his own is made for the coach |
| The change of station half way through the tunnel | verified | `metro.json`, twice |
| Announcements, clocks, line board | playable | `metro.json`: board, clocks and subtitles. Not checked: the voices by ear |
| Getting off by holding the stop, leaving by the stairs | verified | `metro.json` |
| Anything else that moves him ends the visit and hides the board | playable | `metro-moved.json`: a teleport off the platform and one out of the seat of a moving train. The second leaves him under the city, and after a second he is put back on the last ground. An arrest and the hospital go through the same check, but were not played |
| No way down while the Miliția is after him | partial | Not run yet |
| Lost property: four things, the box, 23 lei for each | playable | `metro-lost.json`: the lunch pail from the bench at Piața Unirii, handed in at Universitate for 23 lei. Not checked: the other three things |
| Passengers and people waiting | playable | `metro.json`. They are simple figures, not the cast |
| One-leu buses | see `story.md` | Story owns the ticket and the ride |

## Transfăgărășan

| Feature | Status | Proof |
| --- | --- | --- |
| Bears in groups, warnings with a direction, charge and swipe | verified | `pass-bears.json`, by night and by day. The fur is smoother than the original's |
| Safe areas | playable | `pass-bears.json`: nobody follows him into the A.C.R. yard. Not checked: the other areas |
| No bears on the road during a rally | partial | Rules |
| Bow on 7 and spray on 8 | playable | `pass-bears.json`: three arrows hit and the spray empties its cells. Not checked: that the spray turns a bear round. The right hand does not hold the string. Not checked: both are handed back below the mountain |
| Salvamont drives the bears off when he falls | verified | `pass-bears.json` |
| The rescue case for the two hikers, from Toma to Ina and the radio at the chalet | verified | `pass-errands.json`: 72 lei and a stamped return ticket |
| Flares | partial | Not run yet |
| Four A.C.R. routes: navigator, gates, times, medals, best times kept | partial | `pass-rally.json` fails: the club's Dacia, the countdown, the clock and the "wrong way" call work on the first route, but the automatic driver leaves the road in the first bend, at 72 and at 48 km/h. No finish, medal or best time was seen, and T for the road was not tried |
| Cable car, 46 s each way, with the rope's sag and the pylons | playable | `pass-errands.json`: up to Bâlea Lac, inside and outside view, the other cabin passing. Not checked: down again, a paid ticket |
| Cheese to the chalet, road book stamps, postcards, the letter at home | playable | `pass-errands.json`: the delivery, all five stamps, a card to Anica and her answer in the letter box. `life.goods` for bread and cake needs a listener |
| The model of the dam: copy the lamps | partial | `pass-errands.json`: the panel opens and shows the pattern. No round was played to its end |
| The mechanic at the foot of the pass | partial | Not run yet |
| Clerks behind the counters, two hikers on the lake path | playable | `pass-errands.json`: Toma, Ina, Aurel, Leana, the post office, Mircea and Lidia all answer |

## Costinești

| Feature | Status | Proof |
| --- | --- | --- |
| B.T.T. pass and a room at Hotel Forum | playable | `coast-holiday.json`: the pass is paid, and he sleeps until 11:30. Not checked: sunrise and the evening. The paper top left still asks for the pass after it is bought. That line is Story's (`Data/story/life.json`) |
| The lost key to 208 | verified | `coast-holiday.json`: the key in the sand, Cătălin gets it back, 24 lei and the medal "Camera 208" |
| The obelisk and the wreck as places to visit | partial | The wreck is in the pictures of the swim. Neither was visited |
| Radio Vacanța dedications | playable | `coast-holiday.json`: one for Dana, paid and read out with subtitles. Not checked: the other dedications, the sound by ear |
| Volleyball, Ilie and Dana against Mircea and Ana | playable | `coast-volley.json`: a match won 5–0 with prize and medal. The net and the lines of the court are missing. The players use their ordinary moves. Not checked: a lost match |
| Chess with the three studies | playable | `coast-holiday.json`: mate in the first study, by its card and prize. Not checked: the other two |
| Disco Ring dance | playable | `coast-holiday.json`: music, arrows, misses counted, the jury. Not checked: a note hit in time, the prize. The music does not go through the audio area's faders |
| Swimming, buoys, the timed swim | playable | `coast-water.json`: free swimming, then the swimming school in 0:36.35 with steering help, prize and medal. Not checked: walking into the sea, steering the school by hand |
| Rowing on the sea | playable | `coast-water.json`: he rows, turns and lands, and the boat and oars move. His hands do not hold the oars |
| Rowing on the lake and the regatta | partial | Not run yet |
| Guests on the sand with hints, beach balls to kick, dancers at Ring in its hours, clerks behind the counters | partial | Dancers and clerks are in the pictures. Not checked: hints and balls. The cast has no swimwear, so everybody wears street clothes |
| The holiday car home | partial | Not run yet |
