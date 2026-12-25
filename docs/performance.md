# Performance

**Target:** 60 rendered frames per second on a MacBook Pro (Mac16,6, M4 Max, 14-core CPU, 32-core GPU, 36 GB) at 3024x1964 on the built-in display, with 1% lows of at least 60 fps in every segment. Generated frames do not count, and the game does not use any.

**Status: the target is not met, and nothing is verified on the display yet.** In the latest offscreen run no segment held 60 fps in its 1% lows. The five segments that played as written averaged 39 to 58 fps with 1% lows of 23 to 34 fps. The other three did not play as written and have no valid result.

The numbers below come from offscreen runs with the screen locked. They show what the CPU and the GPU need for a 3024x1964 frame. They do not include presenting to the panel, so they are not acceptance results.

## Verify it

Unlock the Mac, plug it in, close other apps and run:

    Tools/perf/verify-on-display.sh           about 5 minutes
    Tools/perf/verify-on-display.sh --long    20 minutes, with a warmed-up Mac

It opens the packaged game in full screen at 3024x1964, plays `Tests/perf/benchmark.json`, and says PASS or lists the segments that miss.

## How it is measured

- `Tools/perf/run.sh <route>` starts the packaged Development build and plays a script from `Tests/perf`. Each named segment is recorded after a warm-up, frame by frame.
- Frame time is the wall clock between two game ticks. Game, render and GPU times come from the engine's own counters.
- **1% low** is the frame rate of the average of the slowest 1% of frames. A **hitch** is a frame over 33.3 ms.
- The internal resolution is read from the renderer every frame. It is what is drawn before temporal upscaling to 3024x1964.
- The run takes every engine slot, so no build runs beside it. `machine.csv` records what else is using the CPU. Microsoft Defender is managed on this Mac and scans files while they are written, so its load is listed with each run.
- **Driven** compares the metres covered with what the route asks for in that time. Under a third, the table says "not a result". The script's own PASSED only means that its steps ran. This rule came after the run of 25 December 2026, 07:55, whose script passed although three segments hardly moved. Every distance is in the table, so you can judge with another limit.
- The Mac's free memory, its swap in use and the traffic to and from swap are written next to every frame. When more than 32 MB moves during a segment, the table says "not a result" instead of yes or no.
- `Tests/perf/costs.json` shows what each system costs. It stands in one busy view and switches off one thing at a time. Use it to decide what to tune. It is not a measurement of the game.
- `Tests/perf/presets.json`, `savings.json`, `savings_more.json` and `triangles.json` compare settings in two views, each segment with a picture next to it.
- macOS reports the GPU as fully busy during these runs even where the engine's GPU time is several milliseconds below the frame time. Rank settings by frame time, not by GPU time.
- The locked screen keeps drawing its animated wallpaper meanwhile. macOS showed 11 to 14 % GPU use for it between runs, at idle clock speeds.
- Offscreen runs are uncapped, without VSync, to show the headroom. The on-display run uses the settings a player gets.

## How "Mac 60" was tuned

Two views in the packaged game, offscreen at 3024x1964 with 55 % internal resolution, 25 December 2026: the AFI corner at wet dusk (43 local lights, traffic, puddles) and the beach by day (mostly sky). Traffic at AFI is random, and the same settings came out at 24.8 and 30.6 ms in two runs, so only differences above about 5 ms mean something there. The beach repeats within about 1 ms.

First the quality groups alone. Each letter is on top of the one before, except H.

| | Settings | AFI ms | fps | beach ms | fps |
| --- | --- | --: | --: | --: | --: |
| A | every group at 2 (3 for textures and shading), scale 55 | 35.2 | 27.4 | 28.0 | 34.3 |
| B | A with global illumination 1 | 32.9 | 29.3 | 28.6 | 33.9 |
| C | and reflections 1 | 31.8 | 30.3 | 26.9 | 35.7 |
| D | and shadows 1, with volumetric fog and light distance put back | 29.6 | 31.9 | 27.1 | 35.4 |
| E | and anti-aliasing, post processing, effects 1 | 28.0 | 34.4 | 25.6 | 37.8 |
| F | and scale 50 | 27.0 | 35.5 | 23.5 | 40.8 |
| G | and global illumination 0 | 24.5 | 38.5 | 22.3 | 43.0 |
| H | A with scale 45 | 30.3 | 31.4 | 23.8 | 40.0 |

None of them came near 60, because most of the frame was a fixed cost. These single settings found it:

- **Clouds.** 38 steps towards the view and 3 towards the light, 14 and 2 in the sky capture, no cloud shadow map, and the capture at a quarter of its resolution: the beach went from 28 ms to 16.2 ms. The edges of the clouds got rougher.
- **Occlusion queries off.** The render thread stopped waiting for the GPU. The average stayed the same, the 1% low rose by 2 to 3 fps. `r.HZBOcclusion 2` instead made the frame 3 ms longer. Queries that are read one, two or three frames late gained nothing over no queries (station 14.4 to 15.8 ms against 15.1, beach 14.9 to 15.6 against 14.6 and 15.0), so they stay off.
- **Global illumination, shadows, anti-aliasing, post processing and effects at 1**, on top of the cheap clouds: 29.7 to 23.2 ms at AFI, 16.2 to 13.9 ms at the beach, with hardly any difference in the pictures.
- **Not taken:** cascaded shadow maps (9 ms slower than virtual ones at AFI), `r.Nanite.MaxPixelsPerEdge 2` (no gain), TAAU in place of TSR (about 3 ms, but moving cars break up into speckles), 75 % output resolution (about 4 ms, visibly soft), a frozen sky capture (no gain once the clouds were cheap). `r.Nanite.MinPixelsPerEdgeHW 64` (no gain when measured again, 21.1 ms with and without it).

Street lamps, measured on foot at the AFI corner at wet dusk with the package of commit 2acb9e5 and "Mac 60". The unchanged settings came out at 21.5, 21.1, 21.3 and 21.1 ms, so this view repeats within about 0.4 ms:

| | Frame ms, each run | Verdict |
| --- | --- | --- |
| one lamp with shadows instead of three | 20.1, 20.1 | about 1.1 ms faster, no difference seen in the dusk picture. Not adopted yet: it has not been looked at by night, when lamp shadows show most |
| no lamp with shadows | 18.5 | about 2.7 ms faster, one run, no picture |
| no spot lights at all | 17.7, 18.1 | shows what they cost, not an option |
| coarser shadows for local lights (bias 2 and 3) | 20.6, 21.2 | no clear gain |

"Mac 60" has these values. Lumen reflections stay on for the wet streets.

## Measurements

The run below used the package of commit 2acb9e5 with the "Mac 60" preset, offscreen, on a locked Mac that still drew its animated wallpaper, with no build running. What happened in it:

- **Dense traffic** and **five star chase** drove, slowed by queues and by police cars. The chase reached 67 km/h of the 90 it asks for.
- **Night rain cockpit** stood behind an obstacle for 18 of its 30 seconds. Its 22 fps is the cockpit view with working mirrors at one spot. It is the slowest view measured so far.
- **Destruction** rolled backwards into the water and was towed out. The script had moved the car while it was still rolling, and a moved car keeps its speed. It did not drive through the street furniture.
- **High speed streaming** started rolling the wrong way for the same reason, drove 51 m and ended in an arrest. Streaming at speed is therefore not measured at all.
- The route now lets the car stand before every move and clears the stars. `Tests/perf/driven.json` repeats just these three segments.
- Not run: the 20-minute warmed-up run, and a comparison of the three presets.

<!-- measurements: written by Tools/perf/report.py -->

### benchmark · 2026-12-25 07:55 · offscreen, not on the display

packaged Development build, output 3024x1964, power: mains (automatic mode), screen locked.

Other load during the run, in percent of one core (this Mac has 14): Defender 77, builds 0, everything else 89. Load average 12. Lowest free memory 64%, swap up to 7719 MB.

| Segment | Driven | Average | Median | 1% low | Worst frame | Hitches | Game | Render | GPU | Internal resolution | Memory | Mac free | Mac swap | 60 fps |
| --- | --: | --: | --: | --: | --: | --: | --: | --: | --: | --- | --: | --: | --: | --- |
| dense traffic | 316 of 472 m | 44.7 | 45.7 | **23.4** | 52.4 ms | 35 | 5.4 ms | 19.62 ms | 18.11 ms | 1663x1080 to 1663x1080 | 9.3 GB | 15.7 GB | 7.5 GB, 4 MB moved | NO |
| night rain cockpit | 87 of 519 m | 21.8 | 19.9 | **17.4** | 59.3 ms | 564 | 5.37 ms | 34.18 ms | 28.91 ms | 1663x1080 to 1663x1080 | 9.4 GB | 15.4 GB | 7.5 GB, 9 MB moved | not a result |
| five star chase | 258 of 650 m | 38.9 | 39.5 | **26.4** | 39.6 ms | 36 | 5.57 ms | 18.42 ms | 21.67 ms | 1663x1080 to 1663x1080 | 9.9 GB | 15.1 GB | 7.5 GB, 3 MB moved | NO |
| destruction | 0 of 104 m | 48.4 | 49.2 | **30.3** | 38.2 ms | 4 | 5.11 ms | 17.45 ms | 13.98 ms | 1663x1080 to 1663x1080 | 9.9 GB | 15.1 GB | 7.5 GB, 1 MB moved | not a result |
| high speed streaming | 51 of 1228 m | 43.9 | 44.3 | **22.8** | 71.8 ms | 19 | 4.91 ms | 18.63 ms | 17.03 ms | 1663x1080 to 1663x1080 | 9.9 GB | 15.0 GB | 7.5 GB, 57 MB moved | not a result |
| station crowd | camera | 55.5 | 56.9 | **29.2** | 50.3 ms | 2 | 4.32 ms | 15.84 ms | 13.39 ms | 1663x1080 to 1663x1080 | 9.7 GB | 15.1 GB | 7.5 GB, 1 MB moved | NO |
| beach | camera | 56.6 | 58.5 | **32.4** | 32.9 ms | 0 | 3.67 ms | 15.23 ms | 13.09 ms | 1663x1080 to 1663x1080 | 9.7 GB | 15.0 GB | 7.5 GB, 1 MB moved | NO |
| hairpins | camera | 57.9 | 58.7 | **34.2** | 38.3 ms | 2 | 4.72 ms | 13.66 ms | 15.74 ms | 1663x1080 to 1663x1080 | 9.8 GB | 14.9 GB | 7.5 GB, 11 MB moved | NO |

Not a result, because the car covered less than a third of the distance the route asks for: night rain cockpit, destruction, high speed streaming. The frame times are what the game needed where the car stood, not what the name of the segment promises.

Not a result, because the Mac moved more than 32 MB to or from swap: high speed streaming.

![Frame time by segment](performance/benchmark-app4.svg)

<!-- end of measurements -->
