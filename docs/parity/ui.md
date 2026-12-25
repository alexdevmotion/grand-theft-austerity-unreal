# Interface parity

Proof prints come from `Tools/ue game "/Engine/Maps/Entry?Start=free" -UiGallery=<dir> -UiOnly=<page> -UiSizes=1920x1080`: the real Slate pages, drawn with the models in `SourceArt/UI/proofs.json`. A row is `partial` until it has been used with live input in the running game, which `Tests/functional/interface.json` does for the pages in its list. `Austerity.UI.*` tests the presets, the saved settings, key swaps and the street route. `Austerity.UI.Panels` plays Story's half of docs/panels.md against every panel with keyboard and pad. `Austerity.UI.Reach` walks 14 menu pages with the arrows and the pad's cross alone and finds every row.

"Package" means the packaged game of 25 December (`1e2c8f0`, or `2acb9e5` where it says package 4), played by script with real key presses, and every picture looked at. The pipes, the monitor, the valves and the notice were reached from a test save set to that stage, not by playing up to it. All seven `Austerity.UI.*` tests passed on `97a392d`.

| Feature | Original | Status | Proof |
| --- | --- | --- | --- |
| Objective, marker, stars, money, speed and gear, prompt, toast | `src/hud.ts`, `hud.css` | playable | Scripts `interface`, `opening`, `escape` and `garage-drives`: slip, marker, dial and gear at 46 km/h, five stars, door toast. Gallery `hud0`, `hud1`, `hud2` |
| Weapon belt, charges, crosshair | `src/combat/hud.ts` | playable | Package, script `hud`: six slots with the pulse chosen, its charges, the sight while aiming, the belt folding to one slot. Bow and spray in `pass-bears`. Gallery `hud2` |
| Round mini-map with district names, route and militia | `src/cartography.ts` | playable | Scripts `interface` and `garage-drives` with patrols on it. Gallery `hud0`, `hud1` |
| Romanian subtitles, optional English, speaker, sizes, sound captions | `src/subtitles.ts` | playable | Scripts `opening` and `garage-drives` (a line, its English, the speaker, `[horn]`). Gallery `hud2` |
| Blow results, bar over the opponent, which side one is on, corners of the boxing match | `src/combat/hud.ts` | playable | Package, script `night-fight`: both corners, round, clock, "Finish ×3" and "Round won" through three rounds. The bar over an officer at the tower, and "Left" for one outside the picture at the gate in package 4. Gallery `hud5`, `hud6`, `hud7` |
| Guard, dodge and counter cues | `src/combat/hud.ts` | partial | Gallery `hud5`, `hud6`. Work from `action`. They are short, and no picture of the running game has caught one yet |
| Plate for the metro, the cable car, a stage of the pass with the start and the co-driver's next bend, and the volleyball score; which way the bears are | `src/metro/hud.ts`, `src/carpati/hud.ts`, `src/litoral/hud.ts` | playable | Package: `metro` (platform, aboard, tunnel), `pass-rally` (count-down, clock, "Stânga scurtă 1 m"), `coast-volley` (score, whose ball), `pass-errands` in package 4 (Spre Bâlea Lac and the metres climbed), `pass-bears` (arcs). Test `Austerity.UI.Strip`. Gallery `hud9` to `hud12` |
| Miliția filter with the open lane | `src/hud.ts` | partial | Gallery `hud7`. Listens to `roadblock`. Not seen in the running game |
| Keys that matter right now, by what is in hand, the car, the outing and what can be given up | `src/hud.ts` | playable | Scripts `interface` on foot and `garage-drives` at the wheel. Gallery `hud3`, `hud4` |
| Name of the car, its bruises by side, repair sheet | `src/hud.ts` | playable | Package: a Tico taken from the traffic, its name over the dial, the front red after a blow, "Hold to repair" when it stands and the sheet at 41%. T while rolling says "Stop first to recover the car". Gallery `hud1`, `hud8` |
| Camcorder look | `src/render/film.ts` | playable | Package, script `hud`: Y after 198.9 km/h (`viteza` in the archive) gives the scan lines, the tear and REC with the date. Test `Austerity.UI.Camcorder`. `/Game/UI/Workshop/M_Tape` |
| The glitch when a bump wears the tapes | `src/render/film.ts` | partial | Listens to `tape`. Not seen in the running game |
| Floor plan of the dispatch office on the mini-map | `src/cartography.ts` | playable | Package, at the valves. Gallery `hud5` |
| Chase result, detained, wound at the edges, radio station | `src/hud.ts` | playable | Package: "Dosar clasat" in `hud`, "Reținut" with the neighbours' receipt at the tower and in `arrest`, the wound and five stars in `five-stars`, the station in a street job. Gallery `hud3`, `hud4` |
| Medal banner | `src/achievements` | playable | Package, in most runs, with its number of 48. It hangs below a stamped verdict and below the corners of the ring since `c29557e`, which the package does not have yet. Gallery `hud2` |
| Title with the apometru key art, Continue, New story, credits and notices | `src/home.css`, `src/game.ts` | playable | Script `interface`. Gallery `title`, `ask`, `credits` |
| Six starts of 1989, night events, street jobs | `src/life/menu.ts`, `src/night` | playable | Script `interface` opens the night chooser with the keyboard, `Austerity.UI.Reach` walks all three. They open `?Start=outing\|night\|job` with `?Outing=<id>`. Best times and recovered annexes come from the Profile. G picks another car for a job, `?Style=<n>`. Gallery `outings`, `night`, `jobs` |
| Garage: Atelier 06 with the real car on the turntable, door, damage, fast cars and classics, logbook notes | `src/garage.ts`, `src/render/depot.ts` | playable | Script `interface`. Opens `?Start=garage` with `?Style` and `?Mode`. The fourth choice, Poligonul, opens `?Start=course?Style=<n>`: played with the keys in package 4, script `cabinet`. That package has no `Course.umap`, so the car stood on the bare fallback yard |
| Achievements cabinet | `src/achievements` | partial | `Austerity.UI.Reach` finds all 48. Reads Profile `medals`. Gallery `medals` |
| Canal 0 opening and the news after the valves | `src/arrival.ts` | playable | Package and script `opening`: card, ident, wall of sets, Cotroceni, walking. The news after the valves has only been seen in the gallery. Gallery `opening0` to `opening7`, `news` |
| Pause | `src/game.ts` | playable | Script `interface`. Gallery `pause` |
| Settings: picture, sound, subtitles, comfort, driving, controls | `src/settings.ts`, `src/controls.ts` | playable | Script `interface`, tests `Austerity.UI.Settings`, `Austerity.UI.Graphics` and `Austerity.UI.Reach` (every row by arrows and by the cross). Gallery `settings*` |
| The bill | `src/paperwork.ts` | playable | Package, story campaign. Script `escape` reads and takes it. Test `Austerity.UI.Panels`. Gallery `bill` |
| Meter register, notice at the end (accounting) | `src/paperwork.ts` | playable | Package: the register at Victoriei in the story campaign, the notice after the valves with its four errands. Test `Austerity.UI.Panels`. Gallery `meter_register`, `accounting` |
| Pipes, tuner, valves | `src/arrival.ts`, `src/paperwork.ts` | playable | Package, on the keys: three floors knocked and signed, three channels locked and the broadcast running, the water sent to all of Bucharest. Test `Austerity.UI.Panels`. Gallery `pipes*`, `tuner`, `valves`, `dispatch` |
| Factory line, press | `src/life/shift.ts` | partial | The inspection and the payslip in the running city (Story's `1989` playthrough). The press only in the gallery. Test `Austerity.UI.Panels`. Gallery `shift`, `press` |
| Typewriter, junction box, chess | `src/life/concert.ts`, `src/plan` | playable | Running city, scripts `job-press`, `job-power` and `coast-holiday`. Test `Austerity.UI.Panels`. Gallery `typewriter`, `switchboard`, `chess` |
| Țambal, dance, tapes | `src/life/concert.ts`, `src/plan` | partial | The dance opened in `coast-holiday` without its arrows. Repaired in `b8fb32f`, not seen again since. The țambal and the tapes only in the gallery. Test `Austerity.UI.Panels`. Gallery `rhythm`, `dance`, `cinema*` |
| Counters, notice board, workshop papers, book of jobs | `src/life/counters.ts`, `src/plan` | playable | Running city: Mircea's gate, Dana's court and the holiday desk, the board in Scara B, the workshop, the riser note, the book with its annexes. Test `Austerity.UI.Panels`. Gallery `form*`. Story owns the pages, the interface draws them |
| Bag, ledger, wardrobe, savings book, radio, television, postcards | `src/life/passbook.ts`, `wireless.ts` | partial | Test `Austerity.UI.Panels`. Gallery `form*` |
| City map with places, pins, route, tracks and bus map | `src/cartography.ts` | playable | Script `interface`, test `Austerity.UI.Map`. Gallery `map`, `buses` |
| Photo mode, album, contact sheet | `src/photo` | playable | Script `interface` takes a picture, prints it and finds it in the album. Gallery `photo`, `album` |

## Different from the original

- The jobs book opens from the map with B, or a click of the right stick, and from the pause menu.
- The title offers "Continue the day" when an outing was left unfinished.
- Prints are JPG files in `Saved/Fotoclub`, so they can be shared.
