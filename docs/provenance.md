# Provenance

Every third-party or generated asset, with its licence and source. Each area owns a section.

## Audio

`Data/audio/cues.json` carries `licence` and `source` for each of the 528 cues. This is the summary. The files are cut from the banks of the original game at revision `d50079d` by `Tools/ref-export/audio-cues.mjs`. The original's own credits are its `public/audio/NOTICES.txt`.

| Recordings | Licence | Source |
| --- | --- | --- |
| 216 Romanian lines, the shortwave bulletin and the voices in the family photograph | Made for the original game | Google Gemini 3.8 Flash, 3.8 Flash Lite, 3.1 Flash Preview and 2.5 Flash Preview TTS |
| Music, songs and stings | Made for the original game | ElevenLabs Music v2.5 |
| Street, weather, action, transport and household effects | Made for the original game | ElevenLabs Sound Effects v3 |
| *Cântecul tricolorului* | CC0 instruments, new arrangement | Melody by Ciprian Porumbescu, 1880, public domain. Notes from the Versilian libraries |
| Engines, till, paper, glass, animals and crowd | CC0 1.0 | Freesound recordings listed below |
| Instrument notes behind the character motifs | CC0 1.0 | [VSCO 2 Community Edition](https://github.com/sgossner/VSCO-2-CE), [Versilian Community Sample Library](https://github.com/sgossner/VCSL) |
| Turbo whistle, pulse layers of the Lăstun, the Trabant and the six performance cars | Made for the original game | Synthesis, over CC0 intake recordings |
| `Data/audio/vehicle-bank.bin` | As the recordings in it: CC0 1.0 and synthesis | Engine takes and starters cut by `Tools/ref-export/audio-vehicles.mjs` from the original's engine bank |
| Everything in `SourceArt/Audio/foley` | Made for this project | Rendered by `Tools/ref-export/audio-foley.mjs` from the cues above and from synthesis |

Freesound recordings in use, all CC0 1.0: [67041](https://freesound.org/s/67041/), [170744](https://freesound.org/s/170744/), [189895](https://freesound.org/s/189895/), [362069](https://freesound.org/s/362069/), [401551](https://freesound.org/s/401551/), [401552](https://freesound.org/s/401552/), [401555](https://freesound.org/s/401555/), [401556](https://freesound.org/s/401556/), [435656](https://freesound.org/s/435656/), [445783](https://freesound.org/s/445783/), [452572](https://freesound.org/s/452572/), [468080](https://freesound.org/s/468080/), [520998](https://freesound.org/s/520998/), [543559](https://freesound.org/s/543559/), [558146](https://freesound.org/s/558146/), [584878](https://freesound.org/s/584878/), [612677](https://freesound.org/s/612677/), [612680](https://freesound.org/s/612680/), [680686](https://freesound.org/s/680686/), [811952](https://freesound.org/s/811952/), [813116](https://freesound.org/s/813116/), [859009](https://freesound.org/s/859009/).

The generated recordings are already public in the original repository. Nobody has checked the providers' terms for offering them as standalone files, which is what a repository of WAVs does. The owner should confirm that before the first release.

### Ce Ne Enervează

58 extracts from Recorder Talks were approved for the original game. Use in the remake is **not confirmed**, so the recordings are not in this repository or in a public build. Their captions are in `cues.json`, marked `"local": true`.

To use them locally:

1. Run `node --experimental-transform-types Tools/ref-export/audio-cues.mjs` with `GTA_REFERENCE` pointing at a copy of the original game. The extracts land in `Local/Audio/recorder`, which Git ignores.
2. Run `Tools/ue py Tools/unreal/build_audio.py`. It imports them to `/Game/Audio/Recorder` when the folder exists.

Without them the station is on the dial and plays its music bed. It skips the extracts and shows no captions.

## Register of missing recordings

| Line | Where | State |
| --- | --- | --- |
| „S-a dat apă!” | The quiet ending outside Scara B | No recording exists. The closest is `storyFree`, Mama's „A venit, mamă! Închid, că se duce.”, which is a telephone line with a different meaning. The game shows the caption. |
| „Închide, că se duce!” | The answer from the stairwell | No recording exists. The game shows the caption. |
| Ilie, Mara and the others beyond the 25 campaign lines | Panels, postgame, 1989 | The original has text only. See `written` in `src/audio/english.ts`. |
| Miliția chatter during a pursuit | Patrol radio | Three recorded calls: `left`, `right`, `chase`. |
| Engines | All 31 vehicles | Four petrol, two diesel and two three-cylinder recordings exist. The other voices are built from them and synthesis. No model was recorded for the game. |

## Interface

| Asset | Licence | Source |
| --- | --- | --- |
| Barlow and Barlow Condensed | SIL OFL 1.1 | `@fontsource/barlow` and `@fontsource/barlow-condensed`, as shipped with the original game |
| Courier Prime, Mansalva, Inter | SIL OFL 1.1 | The matching `@fontsource` packages of the original game. Licence texts are in `Data/ui/fonts` |
| Key art, medals, icons, vehicle prints and television pictures in `SourceArt/UI/art` | Made for the original game | Baked from the original's own code and artwork by `Tools/ref-export/ui/bake.mjs` |
| Map sheets in `SourceArt/UI/art` | Made for the original game | Drawn from the original's street data by the same script |
| Paper, ration cards, stamps, Bakelite and tape in `SourceArt/UI/art` | Made for this project | Drawn by `SourceArt/UI/art.html` |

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
