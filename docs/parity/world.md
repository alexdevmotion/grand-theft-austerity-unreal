# World

The map is `/Game/Maps/Romania`, made by `Tools/build-world.sh` from what `Tools/ref-export/world.sh` takes out of the original. "Seen" means photographed in the running game with `Austerity.Shots` and looked at. The pictures are in `Saved/Shots`, which is not in Git: `Tools/ue exec` the editor with `-ExecCmds="Austerity.Shots <views.json>"` to take them again.

| Feature | Source | Status | Proof |
| --- | --- | --- | --- |
| Anchors, doors, stops, counters | `src/world.ts`, `src/life/places.ts`, `src/plan/districts.ts` and friends | playable | `Data/world/anchors.json`. `Tests/functional/escape.json` walks and drives between them |
| Road graph with lanes, turns and signals | `src/streets/roads.ts`, `src/outer*.ts`, `src/carpati/terrain/` | playable | `Data/world/roads.json`. Carries the traffic in `docs/parity/streets.md` |
| Fixed collision with a surface under every wheel | `src/world.ts` solids | playable | The picture is its own collision. The original's boxes are in `collision.json` |
| AFI district, AFI Park 1 lobby and dispatch office | `src/city/`, `src/house.ts` | partial | Seen by day, at dusk and at night |
| Scara B with stairs and flats | `src/render/life/`, `src/city/` | partial | Seen: the front by day (glass and curtains) and in a blackout, a flat, its kitchen, the stairs in the story's own pictures. The street in a blackout came out too bright in a run with a hitching machine |
| TVR, Piața Victoriei, Palatul, the streets between them | `src/city/` | partial | Seen: Studioul 1 and the television terminal, Palatul, the market stalls and the obelisk of Piața Victoriei |
| Four metro stations and their tunnels | `src/city/metro/` | partial | Seen: the ticket hall of Piața Victoriei. The order of the four murals is assumed |
| Luna Park with a wheel, carousel and swings that turn | `src/city/luna-park.ts`, `carousel.ts` | partial | Seen at dusk, as a still. Nobody has watched the rides turn |
| Transfăgărășan, Bâlea, Vidraru | `src/carpati/`, `src/render/carpati/` | partial | Seen: the chalet with its signs and flag, the lake, the falling water of Bâlea Cascadă, the dam road at Vidraru, the pass under snow |
| Litoral and the free port | `src/render/litoral/`, `src/city/freeport.ts` | partial | Seen: the beach with the obelisk, the E. Evangelia. The port has not been looked at |
| Street furniture that gives way by its weight | `src/streets/fall.ts`, `src/render/break-effects.ts` | partial | `Tests/functional/ram-street.json` is written, not passed yet |
| Weather: dry day, wet dusk, night rain, blackout, mountain after rain, snow | `src/render/weather.ts`, `sky.ts` | partial | All six seen: the first four and snow in AFI, mountain after rain and snow at Bâlea |
| The long sunset of the first act: sun over the pass at the end of AFI's street, lamps, signs and windows on from about 15:50 | `src/render/sky.ts` (`solarPath`) | partial | `AusterityWeather.cpp`. Set by console in the packaged game and seen ([trial](media/world-sunset-trial.png), sun 900 lux). The code compiles and has values a little brighter than the trial. Not seen from the code yet |
| No old light after the clock leaps | none, the original has no such memory | partial | Forced by console in the packaged game: twelve seconds after noon turned to night the sky over AFI was 138 of 255, after the refresh 53. The code does the same 1.2 seconds after a leap of more than an hour. It compiles, not seen yet |
| August by the sea: high sun, late sunset, no rain | `src/life/weather.ts`, `src/render/sky.ts` | partial | `AusterityWeather.cpp`. Seen at noon, in the evening and at the disco. The sand at noon is still darker than the original's |
| Fires, smoke and litter | `src/render/`, `Data/world/scene.json` | partial | Seen in AFI |

## What it costs

QA measured the packaged game at AFI at dusk (3024x1964 at 55 %, "Mac 60") at about 35 ms a frame. What the world changed after that, in `AusterityWeather.cpp` and `AusterityStreet.cpp`:

- Clouds took 10.8 ms. They now take 38 steps with 3 towards the light in place of 96 with 10, and 14 with 2 in place of 80 with 10 in the sky's own reflection. No cloud shadows once the sun is down.
- Shadow maps took 5.6 ms, most of it for a sun two degrees under the horizon. It has no shadows below 1.7 degrees under it, and only one of sun and moon ever has any.
- Three street lamps cast shadows (four while one hands over to the next), not five to seven. The others are cheap: 38 of them took 0.8 ms.

QA measured the clouds again after it: 1.0 ms, from 6.9. The beach fell from 28 to 16.2 ms a frame.

The sun of the long sunset is up and has its shadow again. Standing still at AFI at 1920x1080 and 55 % that made no difference to the GPU that could be told from noise (9.3 and 10.0 ms with it, 10.0 and 10.8 without). It has not been measured at 3024x1964 or while driving.
