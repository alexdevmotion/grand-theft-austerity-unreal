# Interface parity

Proof prints come from `Tools/ue game "/Engine/Maps/Entry?Start=free" -UiGallery=<dir> -UiOnly=<page> -UiSizes=1920x1080`: the real Slate pages, drawn with the models in `SourceArt/UI/proofs.json`. A row is `partial` until it has been used with live input in the running game, which `Tests/functional/interface.json` does for the pages in its list. `Austerity.UI.*` tests the presets, the saved settings, key swaps and the street route. `Austerity.UI.Panels` plays Story's half of docs/panels.md against every panel with keyboard and pad. `Austerity.UI.Reach` walks 14 menu pages with the arrows and the pad's cross alone and finds every row.

| Feature | Original | Status | Proof |
| --- | --- | --- | --- |
| Objective, marker, stars, money, speed and gear, prompt, toast | `src/hud.ts`, `hud.css` | playable | Scripts `interface`, `opening`, `escape` and `garage-drives`: slip, marker, dial and gear at 46 km/h, five stars, door toast. Gallery `hud0`, `hud1`, `hud2` |
| Weapon belt, charges, crosshair | `src/combat/hud.ts` | partial | Gallery `hud2`. Needs `UAusterityState::Hands` from the player pawn |
| Round mini-map with district names, route and militia | `src/cartography.ts` | playable | Scripts `interface` and `garage-drives` with patrols on it. Gallery `hud0`, `hud1` |
| Romanian subtitles, optional English, speaker, sizes, sound captions | `src/subtitles.ts` | playable | Scripts `opening` and `garage-drives` (a line, its English, the speaker, `[horn]`). Gallery `hud2` |
| Guard, dodge and counter cues, blow results, bar over the opponent, which side they are on, corners of the boxing match | `src/combat/hud.ts` | partial | Gallery `hud5`, `hud6`, `hud7`. Works from `action` and `bout` |
| Plate for the metro, a stage of the pass with the co-driver's next bend and the start, the cable car and the volleyball score; which way the bears are | `src/metro/hud.ts`, `src/carpati/hud.ts`, `src/litoral/hud.ts` | partial | Gallery `hud9`, `hud10`, `hud11`, `hud12`, test `Austerity.UI.Strip`. Away sends `strip` and `threat` |
| Miliția filter with the open lane | `src/hud.ts` | partial | Gallery `hud7`. Listens to `roadblock` |
| Keys that matter right now, by what is in hand, the car, the outing and what can be given up | `src/hud.ts` | playable | Scripts `interface` on foot and `garage-drives` at the wheel. Gallery `hud3`, `hud4` |
| Name of the car, its bruises by side, repair sheet | `src/hud.ts` | partial | Gallery `hud1`, `hud8`. |
| Camcorder look and the glitch when a bump wears the tapes | `src/render/film.ts` | partial | Test `Austerity.UI.Camcorder`: Y after 198.9 km/h (`viteza` in the archive). Script `hud` takes its picture. `/Game/UI/Workshop/M_Tape` |
| Floor plan of the dispatch office on the mini-map | `src/cartography.ts` | partial | Gallery `hud5` |
| Chase result, detained, wound at the edges, radio station | `src/hud.ts` | partial | Gallery `hud3`, `hud4`. Listens to `player.detained`, `verdict`, `radio.station` |
| Medal banner | `src/achievements` | partial | Gallery `hud2`. Listens to the `medal` event |
| Title with the apometru key art, Continue, New story, credits and notices | `src/home.css`, `src/game.ts` | playable | Script `interface`. Gallery `title`, `ask`, `credits` |
| Six starts of 1989, night events, street jobs | `src/life/menu.ts`, `src/night` | playable | Script `interface` opens the night chooser with the keyboard, `Austerity.UI.Reach` walks all three. They open `?Start=outing\|night\|job` with `?Outing=<id>`. Best times and recovered annexes come from the Profile. G picks another car for a job, `?Style=<n>`. Gallery `outings`, `night`, `jobs` |
| Garage: Atelier 06 with the real car on the turntable, door, damage, fast cars and classics, logbook notes | `src/garage.ts`, `src/render/depot.ts` | playable | Script `interface`. Opens `?Start=garage` with `?Style` and `?Mode` |
| Achievements cabinet | `src/achievements` | partial | `Austerity.UI.Reach` finds all 48. Reads Profile `medals`. Gallery `medals` |
| Canal 0 opening and the news after the valves | `src/arrival.ts` | playable | Script `opening`: card, ident, wall of sets, Cotroceni, walking. The news after the valves has only been seen in the gallery. Gallery `opening0` to `opening7`, `news` |
| Pause | `src/game.ts` | playable | Script `interface`. Gallery `pause` |
| Settings: picture, sound, subtitles, comfort, driving, controls | `src/settings.ts`, `src/controls.ts` | playable | Script `interface`, tests `Austerity.UI.Settings`, `Austerity.UI.Graphics` and `Austerity.UI.Reach` (every row by arrows and by the cross). Gallery `settings*` |
| The bill | `src/paperwork.ts` | playable | Script `escape` reads and takes it. Test `Austerity.UI.Panels`. Gallery `bill` |
| Meter register, accounting | `src/paperwork.ts` | partial | Test `Austerity.UI.Panels`. Gallery `meter_register`, `accounting` |
| Pipes, tuner, valves, dispatch | `src/arrival.ts`, `src/paperwork.ts` | partial | Test `Austerity.UI.Panels`. Gallery `pipes*`, `tuner`, `valves`, `dispatch` |
| Factory line, press | `src/life/shift.ts` | partial | Test `Austerity.UI.Panels`. Gallery `shift`, `press` |
| Țambal and dance, typewriter, junction box, chess, tapes | `src/life/concert.ts`, `src/plan` | partial | Test `Austerity.UI.Panels`. Gallery `rhythm`, `dance`, `typewriter`, `switchboard`, `chess`, `cinema*` |
| Counters, bag, ledger, wardrobe, savings book, radio, television, postcards | `src/life/counters.ts`, `passbook.ts`, `wireless.ts` | partial | Test `Austerity.UI.Panels`. Gallery `form*`. Story owns the pages, the interface draws them. `form_riser` is the pencilled note behind the riser cover |
| City map with places, pins, route, tracks and bus map | `src/cartography.ts` | playable | Script `interface`, test `Austerity.UI.Map`. Gallery `map`, `buses` |
| Photo mode, album, contact sheet | `src/photo` | playable | Script `interface` takes a picture, prints it and finds it in the album. Gallery `photo`, `album` |

## Different from the original

- The jobs book opens from the map with B, or a click of the right stick, and from the pause menu.
- The title offers "Continue the day" when an outing was left unfinished.
- Prints are JPG files in `Saved/Fotoclub`, so they can be shared.
