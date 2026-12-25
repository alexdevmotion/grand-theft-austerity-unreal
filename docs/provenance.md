# Provenance

Every third-party or generated asset, with its licence and source. Each area owns a section.

## Audio

`Data/audio/cues.json` carries `origin`, `licence` and `source` for each of the 635 cues. This is the summary. The originals are cut from the banks of the original game at revision `d50079d` by `Tools/ref-export/audio-cues.mjs`. The original's own credits are its `public/audio/NOTICES.txt`.

### In this repository

| Origin | Cues | What | Licence and source |
| --- | --- | --- | --- |
| `gemini` | 219 | Romanian lines, the shortwave bulletin, the crowd, „S-a dat apă!” | Made for the original game with Google Gemini 3.8 Flash, 3.8 Flash Lite, 3.1 Flash Preview and 2.5 Flash Preview TTS |
| `cc0` | 212 | Engines, street, weather, till, paper, glass, animals, instruments | CC0 1.0. Freesound recordings listed below, [VSCO 2 Community Edition](https://github.com/sgossner/VSCO-2-CE) and [Versilian Community Sample Library](https://github.com/sgossner/VCSL) |
| `synthesis` | 138 | Sirens, machines, signals, water, footsteps, music without voices | Rendered from code of the original game or written for this project |
| `piper` | 8 | Songs and one photograph with voices, „Închide, că se duce!” | Composed for the original game. Voices from Piper `ro_RO-mihai`, trained on a CC0 dataset |

- *Cântecul tricolorului* is a new arrangement of the melody by Ciprian Porumbescu, 1880, public domain, on CC0 instruments.
- `Data/audio/vehicle-bank.bin` holds engine takes and starters cut by `Tools/ref-export/audio-vehicles.mjs` from CC0 recordings and synthesis.
- The two shouts in `SourceArt/Audio/coda` are made by `Tools/audio/shout.py`. „S-a dat apă!” is cut from the Canal 0 news, a Gemini recording of the original game. „Închide, că se duce!” is read by Piper. WORLD turns both into shouts by other people.
- Everything in `SourceArt/Audio/foley` is rendered by `Tools/ref-export/audio-foley.mjs` from the cues above and from synthesis.

Freesound recordings in use, all CC0 1.0: [67041](https://freesound.org/s/67041/), [71738](https://freesound.org/s/71738/), [151624](https://freesound.org/s/151624/), [170744](https://freesound.org/s/170744/), [174819](https://freesound.org/s/174819/), [189895](https://freesound.org/s/189895/), [249636](https://freesound.org/s/249636/), [348243](https://freesound.org/s/348243/), [362069](https://freesound.org/s/362069/), [363092](https://freesound.org/s/363092/), [401551](https://freesound.org/s/401551/), [401552](https://freesound.org/s/401552/), [401555](https://freesound.org/s/401555/), [401556](https://freesound.org/s/401556/), [401557](https://freesound.org/s/401557/), [401558](https://freesound.org/s/401558/), [420356](https://freesound.org/s/420356/), [435656](https://freesound.org/s/435656/), [445783](https://freesound.org/s/445783/), [451962](https://freesound.org/s/451962/), [452572](https://freesound.org/s/452572/), [468080](https://freesound.org/s/468080/), [497561](https://freesound.org/s/497561/), [518459](https://freesound.org/s/518459/), [520998](https://freesound.org/s/520998/), [522129](https://freesound.org/s/522129/), [543559](https://freesound.org/s/543559/), [546827](https://freesound.org/s/546827/), [548384](https://freesound.org/s/548384/), [558146](https://freesound.org/s/558146/), [584878](https://freesound.org/s/584878/), [592388](https://freesound.org/s/592388/), [612677](https://freesound.org/s/612677/), [612680](https://freesound.org/s/612680/), [680686](https://freesound.org/s/680686/), [697758](https://freesound.org/s/697758/), [717907](https://freesound.org/s/717907/), [724095](https://freesound.org/s/724095/), [778603](https://freesound.org/s/778603/), [801435](https://freesound.org/s/801435/), [811952](https://freesound.org/s/811952/), [813116](https://freesound.org/s/813116/), [859009](https://freesound.org/s/859009/), [871628](https://freesound.org/s/871628/), [877216](https://freesound.org/s/877216/).

### ElevenLabs originals, not in this repository

The original game's music, songs, stings and most of its effects were generated with ElevenLabs. Their terms allow use inside a game and restrict the files themselves:

| Provider | Terms | What they say |
| --- | --- | --- |
| ElevenLabs Sound Effects v3 | ElevenCreative Terms, 18 December 2026, Exhibit 4 §2 | Use inside a game is allowed. Output may not be made available "as isolated audio files or samples" |
| Eleven Music v2.5 | Music Terms, 9 October 2026, §4.2 | On self-serve plans, output may not be made available for third parties to "use, license, download, or incorporate into their content" |
| Gemini TTS | Gemini API terms | No bar found. The Google APIs terms and the generative AI use policy were not read |

A repository of WAVs offers them as files, so nothing that is, or is rendered from, an ElevenLabs recording is tracked in Git. That covers 178 cues of the original and 63 composites built on them. Each of those 241 cues has a replacement in `SourceArt/Audio` under the same name. In `cues.json` its `original` block names the withheld recording, its origin and where it goes.

The replacements come from an earlier release of the original, revision `0b3ee63`, which had the same places, songs and actions made from CC0 recordings, CC0 instruments, Piper and synthesis. `Tools/ref-export/audio-public.mjs` cuts or renders them, fills the gaps with new synthesis, and matches each one to the loudness of the recording it stands in for. They are plainer than the originals, the songs most of all.

To use the originals locally, with `GTA_REFERENCE` pointing at a Git checkout of the original game:

1. Run `node --experimental-transform-types Tools/ref-export/audio-cues.mjs`. The recordings land in `Local/Audio/original`, which Git ignores.
2. Run `node --experimental-transform-types Tools/ref-export/audio-foley.mjs` for the composites.
3. Run `Tools/ue py Tools/unreal/build_audio.py`. It prefers `Local/Audio/original`, falls back to the replacement under the same asset name, and prints which set it used. Pass `--public` to force the replacements.

The terms allow the originals inside a game. `Content/` and `Local/` hold them as files, so neither may be published.

Run `Tools/audio/check-public.py` before publishing. It fails when a tracked recording has no cue, comes from a restricted origin, is built from one, or has the same samples as a withheld recording. `Tools/audio/withheld.txt` holds the SHA-256 of each of those.

### Ce Ne Enervează

58 extracts from Recorder Talks were approved for the original game. Use in the remake is **not confirmed**, so the recordings are not in this repository or in a public build. Their captions are in `cues.json`, marked `"local": true`.

To use them locally:

1. Run `node --experimental-transform-types Tools/ref-export/audio-cues.mjs` with `GTA_REFERENCE` pointing at a copy of the original game. The extracts land in `Local/Audio/recorder`, which Git ignores.
2. Run `Tools/ue py Tools/unreal/build_audio.py`. It imports them to `/Game/Audio/Recorder` when the folder exists.

Without them the station is on the dial and plays its music bed. It skips the extracts and shows no captions.

## People

| Asset | Licence | Source |
| --- | --- | --- |
| Bodies, faces, rig, teeth, eyes, lashes, skins, hair and the shapes of the clothes in `SourceArt/People` | CC0 1.0 | [MakeHuman system assets](https://files.makehumancommunity.org/asset_packs/makehuman_system_assets/makehuman_system_assets_cc0.zip) and the community packs suits01, dress01 and hair01 |
| Fitting tool that joins them, used offline | MIT | [Ara 3D Gen](https://github.com/olatunde85/3d-gen/tree/3f58a69b0832b07e298f2ca410179f4080657945), Copyright (c) 2026 Joshua Olatunde and contributors |
| Patches, stripes, packs, caps, kerchiefs, scarves, stubble and cloth weaves | Made for the original game and this project | `Tools/ref-export/people`, `Tools/blender/people` |
| Walk, run and strafing in `Data/people/moves.bin`, and the moves built on them such as sprint, wading, fleeing and walking with a load | Free for games. The motion data may not be resold by itself, converted or not | [CMU Graphics Lab Motion Capture Database](https://mocap.cs.cmu.edu/faqs.php), funded by NSF EIA-0196217, in BVH by cgspeed |
| The rest of the 66 moves listed as `LIBRARY` and as strokes in `Tools/ref-export/people/clips.ts`, such as jumps, falls, sitting, driving, boarding, gestures and swimming | MIT, notice in `Data/ui/notices/people.txt` | Animation library of [Ara 3D Gen](https://github.com/olatunde85/3d-gen/tree/3f58a69b0832b07e298f2ca410179f4080657945), Copyright (c) 2026 Joshua Olatunde and contributors |
| The other 39 moves in `Data/people/moves.bin`: boxing, spanner, stairs, stopping, cover, work and most gestures of the story | Made for this project | `Tools/ref-export/people/moves.ts` |
| Tools, emitters, signal pistol, string bag and broom in `SourceArt/People/Props` | Made for the original game and this project | `Tools/ref-export/people/props.mts` |

To rebuild the people, clone Ara 3D Gen at that revision into `$PEOPLE_STUDIO/src`, run its `npm run setup-assets`, make a Python environment with Pillow and NumPy in `$PEOPLE_STUDIO/venv`, install Blender 5.3 and run `Tools/ref-export/people/export.sh`.
A packaged game leaves them out even when they are imported, because `Config/DefaultGame.ini` never cooks `/Game/Audio/Recorder`. Remove that line once the owner confirms the remake.

## Register of missing recordings

| Line | Where | State |
| --- | --- | --- |
| „S-a dat apă!” and „Închide, că se duce!” | The quiet ending outside Scara B | No actor has recorded them. The game plays the two processed voices described above. A speech recogniser understands both. Nobody has judged the acting. |
| Ilie, Mara and the others beyond the 25 campaign lines | Panels, postgame, 1989 | The original has text only. See `written` in `src/audio/english.ts`. |
| Miliția chatter during a pursuit | Patrol radio | Three recorded calls: `left`, `right`, `chase`. |
| Engines | All 32 registrations | Four petrol, two diesel and two three-cylinder recordings exist. The other voices are built from them and synthesis. No model was recorded for the game. |

## Interface

| Asset | Licence | Source |
| --- | --- | --- |
| Barlow and Barlow Condensed | SIL OFL 1.1 | `@fontsource/barlow` and `@fontsource/barlow-condensed`, as shipped with the original game |
| Courier Prime, Mansalva, Inter | SIL OFL 1.1 | The matching `@fontsource` packages of the original game. Licence texts are in `Data/ui/fonts` |
| Key art, medals, icons, maps and television pictures in `SourceArt/UI/art` | Made for the original game | Baked from the original's own code and artwork by `Tools/ref-export/ui/bake.mjs` |
| Map sheets in `SourceArt/UI/art` | Made for the original game | Drawn from the original's street data by the same script |
| Paper, ration cards, stamps, Bakelite and tape in `SourceArt/UI/art` | Made for this project | Drawn by `SourceArt/UI/art.html` |

## Vehicles

Meshes, cockpits and prints in `SourceArt/Vehicles` are built by `Tools/blender/vehicles` from the shapes, sizes and paint that the original game draws in code. No downloaded model or photograph is involved. Badges, signs and dial faces are drawn by the original's own code through `Tools/ref-export/vehicles.mjs`. Number plates, tyre lettering and cassette labels are drawn by `Tools/ref-export/vehicles-prints.mjs` with fonts installed on the Mac that ran it (DIN Condensed and DIN Alternate). The repository holds the pictures, not the fonts. Published dimensions used for comparison are cited in [parity/cars.md](parity/cars.md).

Car makers' names and badges appear as they do in the original. The project has no licence from their owners.

## World

Geometry, signs, posters, façade paintings and layout come from the original game, exported by `Tools/ref-export/world.sh`. The original drew them in code. Street lamps, bare trees, spruces, boulders, grass and rain are generated by `Tools/ref-export/world/kit.mjs`. No third party is involved in either.

Surface scans in `SourceArt/World/surfaces` (colour, normal, and ambient occlusion with roughness and metalness, 2K) are from [Poly Haven](https://polyhaven.com), CC0 1.0. `Tools/ref-export/world/textures.mjs` downloads them and checks their MD5.

| File prefix | Asset |
| --- | --- |
| `asphalt` | [asphalt_04](https://polyhaven.com/a/asphalt_04) |
| `paving` | [concrete_pavement_02](https://polyhaven.com/a/concrete_pavement_02) |
| `render` | [grey_plaster_03](https://polyhaven.com/a/grey_plaster_03) |
| `concrete` | [concrete_wall_008](https://polyhaven.com/a/concrete_wall_008) |
| `brick` | [red_brick_03](https://polyhaven.com/a/red_brick_03) |
| `metal` | [rusty_painted_metal](https://polyhaven.com/a/rusty_painted_metal) |
| `boards` | [weathered_planks](https://polyhaven.com/a/weathered_planks) |
| `timber` | [wood_table_001](https://polyhaven.com/a/wood_table_001) |
| `mud` | [brown_mud_leaves_01](https://polyhaven.com/a/brown_mud_leaves_01) |
| `grass` | [withered_grass](https://polyhaven.com/a/withered_grass) |
| `sand` | [coast_sand_01](https://polyhaven.com/a/coast_sand_01) |
| `gravel` | [gravel_road](https://polyhaven.com/a/gravel_road) |
| `snow` | [snow_02](https://polyhaven.com/a/snow_02) |
| `rock` | [rock_face_03](https://polyhaven.com/a/rock_face_03) |
| `forest` | [forest_leaves_03](https://polyhaven.com/a/forest_leaves_03) |
| `quay` | [stone_block_wall](https://polyhaven.com/a/stone_block_wall) |
| `bark` | [bark_brown_02](https://polyhaven.com/a/bark_brown_02) |

Scanned things in `SourceArt/World/clutter` (glTF, 1K textures) are also from Poly Haven, CC0 1.0. `Tools/ref-export/world/clutter.mjs` downloads them, checks their MD5 and packs each into one GLB: [water_manhole_cover](https://polyhaven.com/a/water_manhole_cover), [Barrel_01](https://polyhaven.com/a/Barrel_01), [barrel_03](https://polyhaven.com/a/barrel_03), [wooden_crate_01](https://polyhaven.com/a/wooden_crate_01), [wooden_crate_02](https://polyhaven.com/a/wooden_crate_02), [cardboard_box_01](https://polyhaven.com/a/cardboard_box_01), [old_tyre](https://polyhaven.com/a/old_tyre), [metal_trash_can](https://polyhaven.com/a/metal_trash_can), [utility_box_01](https://polyhaven.com/a/utility_box_01), [power_box_01](https://polyhaven.com/a/power_box_01), [covered_car](https://polyhaven.com/a/covered_car), [metal_jerrycan](https://polyhaven.com/a/metal_jerrycan), [can_rusted](https://polyhaven.com/a/can_rusted), [hand_truck](https://polyhaven.com/a/hand_truck), [tree_stump_01](https://polyhaven.com/a/tree_stump_01), [dry_branches_medium_01](https://polyhaven.com/a/dry_branches_medium_01), [boulder_01](https://polyhaven.com/a/boulder_01), [rock_07](https://polyhaven.com/a/rock_07), [rock_09](https://polyhaven.com/a/rock_09), [shrub_04](https://polyhaven.com/a/shrub_04), [wooden_broom](https://polyhaven.com/a/wooden_broom), [wine_bottles_01](https://polyhaven.com/a/wine_bottles_01), [plastic_crate_02](https://polyhaven.com/a/plastic_crate_02), [wooden_ladder](https://polyhaven.com/a/wooden_ladder), [Television_01](https://polyhaven.com/a/Television_01), [electric_stove](https://polyhaven.com/a/electric_stove), [vintage_electric_kettle](https://polyhaven.com/a/vintage_electric_kettle), [vintage_oil_lamp](https://polyhaven.com/a/vintage_oil_lamp), [SchoolChair_01](https://polyhaven.com/a/SchoolChair_01), [ArmChair_01](https://polyhaven.com/a/ArmChair_01), [wall_clock](https://polyhaven.com/a/wall_clock).
