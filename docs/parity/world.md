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
| Fires, smoke and litter | `src/render/`, `Data/world/scene.json` | partial | Seen in AFI |
