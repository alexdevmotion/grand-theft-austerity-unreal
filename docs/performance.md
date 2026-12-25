# Performance

**Target:** 60 rendered frames per second on a MacBook Pro (Mac16,6, M4 Max, 14-core CPU, 32-core GPU, 36 GB) at 3024x1964 on the built-in display, with 1% lows of at least 60 fps in every segment. Generated frames do not count, and the game does not use any.

**Status: not verified on the display.** The numbers below come from offscreen runs with the screen locked. They show what the CPU and the GPU need for a 3024x1964 frame. They do not include presenting to the panel, so they are not acceptance results.

## Verify it

Unlock the Mac, plug it in, close other apps and run:

    Tools/perf/verify-on-display.sh           about 5 minutes
    Tools/perf/verify-on-display.sh --long    20 minutes, with a warmed-up Mac
    Tools/perf/verify-on-display.sh --long    the 20-minute warmed-up run

It opens the packaged game in full screen at 3024x1964, plays `Tests/perf/benchmark.json`, and says PASS or lists the segments that miss.

## How it is measured

- `Tools/perf/run.sh <route>` starts the packaged Development build and plays a script from `Tests/perf`. Each named segment is recorded after a warm-up, frame by frame.
- Frame time is the wall clock between two game ticks. Game, render and GPU times come from the engine's own counters.
- **1% low** is the frame rate of the average of the slowest 1% of frames. A **hitch** is a frame over 33.3 ms.
- The internal resolution is read from the renderer every frame. It is what is drawn before temporal upscaling to 3024x1964.
- The run takes every engine slot, so no build runs beside it. `machine.csv` records what else is using the CPU. Microsoft Defender is managed on this Mac and scans files while they are written, so its load is listed with each run.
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
- **Occlusion queries off.** The render thread stopped waiting for the GPU. The average stayed the same, the 1% low rose by 2 to 3 fps. `r.HZBOcclusion 2` instead made the frame 3 ms longer.
- **Global illumination, shadows, anti-aliasing, post processing and effects at 1**, on top of the cheap clouds: 29.7 to 23.2 ms at AFI, 16.2 to 13.9 ms at the beach, with hardly any difference in the pictures.
- **Not taken:** cascaded shadow maps (9 ms slower than virtual ones at AFI), `r.Nanite.MaxPixelsPerEdge 2` (no gain), TAAU in place of TSR (about 3 ms, but moving cars break up into speckles), 75 % output resolution (about 4 ms, visibly soft), a frozen sky capture (no gain once the clouds were cheap). `r.Nanite.MinPixelsPerEdgeHW 64` looked faster once at AFI, within the noise there, and has not been compared at the beach yet.

"Mac 60" has these values. Lumen reflections stay on for the wet streets.

## Measurements

<!-- measurements: written by Tools/perf/report.py -->

None yet.

<!-- end of measurements -->
