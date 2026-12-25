# Away: metro, mountains and coast

Owner: `away` (`Source/AusterityAway`). Original sources are `src/metro/*`, `src/life/transit.ts`, `src/carpati/*` and `src/litoral/*`.

- **verified**: a script in `Tests/functional` played it in the running game and the pictures were looked at.
- **playable**: reached and used in the running game, with something named that was not checked.
- **partial**: written, but not yet reached in the running game, or a named piece is missing.
- **missing**: not there.

"Rules" means `Tests/away/run.sh`, which compiles the rules alone and plays them without the engine. It proves the logic, not that a player can get there.

## Magistrala II

| Feature | Status | Proof |
| --- | --- | --- |
| Four stations, their stairs, one leu at the turnstile | partial | Rules. Not run yet |
| Two Arad trains at once, one each way, doors on the platform's side, dwell and departure from the original's timetable | partial | Rules |
| Walking about in a moving train, seats, first person inside | partial | Rules. The seated pose is missing: nobody listens to `player.sit` |
| The change of station half way through the tunnel | partial | Rules |
| Announcements, clocks, line board | partial | Rules |
| Lost property: four things, the box, a leu for each | partial | Rules |
| Getting off by holding the stop, leaving by the stairs, not while the Miliția is after him | partial | Rules |
| One-leu buses | see `story.md` | Story owns the ticket and the ride |

## Transfăgărășan

| Feature | Status | Proof |
| --- | --- | --- |
| Bears in groups, warnings with a direction, safe areas, none on the road during a rally | partial | Rules (`AusteritySim`). Not run yet |
| Bow and spray, only on the mountain, handed back below it | partial | Not run yet |
| Flares and the Salvamont rescue | partial | Not run yet |
| Four A.C.R. routes: navigator, gates, times, medals, best times kept | partial | Not run yet |
| Cable car, 46 s each way, with the rope's sag and the pylons | partial | Not run yet |
| Cheese to the chalet, road book stamps, postcards, the letter at home | partial | Not run yet. `life.goods` for bread and cake needs a listener |
| The mechanic at the foot of the pass | partial | Not run yet |
| Clerks behind the counters, two hikers on the lake path | partial | Not run yet |

## Costinești

| Feature | Status | Proof |
| --- | --- | --- |
| B.T.T. pass, Forum reception, key to 208, the room | partial | Not run yet |
| The obelisk and the wreck as places to visit | partial | Not run yet |
| Radio Vacanța dedications | partial | Not run yet |
| Volleyball, Ilie and Dana against Mircea and Ana | partial | Not run yet. The players use their ordinary moves |
| Chess with the three studies | partial | Not run yet |
| Disco Ring dance | partial | Not run yet. Its music does not go through the audio area's faders |
| Swimming, buoys, the timed swim | partial | Not run yet. The swimmer is pitched into another move |
| Rowing on the lake and on the sea | partial | Not run yet. The hands do not hold the oars |
| Guests on the sand with hints, beach balls to kick, dancers at Ring in its hours, clerks behind the counters | partial | Not run yet. The cast has no swimwear, so everybody lies there in street clothes |
| The holiday car home | partial | Not run yet |
