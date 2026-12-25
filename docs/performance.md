# Performance

**Target:** 60 rendered frames per second on a MacBook Pro (Mac16,6, M4 Max, 14-core CPU, 32-core GPU, 36 GB) at 3024x1964 on the built-in display, with 1% lows of at least 60 fps in every segment. Generated frames do not count, and the game does not use any.

**Status: not verified on the display.** The numbers below come from offscreen runs with the screen locked. They show what the CPU and the GPU need for a 3024x1964 frame. They do not include presenting to the panel, so they are not acceptance results.

## Verify it

Unlock the Mac, plug it in, close other apps and run:

    Tools/perf/verify-on-display.sh           about 5 minutes
    Tools/perf/verify-on-display.sh --long    the 20-minute run the brief asks for

It opens the packaged game in full screen at 3024x1964, plays `Tests/perf/benchmark.json`, and says PASS or lists the segments that miss.

## How it is measured

- `Tools/perf/run.sh <route>` starts the packaged Development build and plays a script from `Tests/perf`. Each named segment is recorded after a warm-up, frame by frame.
- Frame time is the wall clock between two game ticks. Game, render and GPU times come from the engine's own counters.
- **1% low** is the frame rate of the average of the slowest 1% of frames. A **hitch** is a frame over 33.3 ms.
- The internal resolution is read from the renderer every frame. It is what is drawn before temporal upscaling to 3024x1964.
- The run takes every engine slot, so no build runs beside it. `machine.csv` records what else is using the CPU. Microsoft Defender is managed on this Mac and scans files while they are written, so its load is listed with each run.
- The Mac's free memory, its swap in use and the traffic to and from swap are written next to every frame. When more than 32 MB moves during a segment, the table says "not a result" instead of yes or no.
- `Tests/perf/costs.json` shows what each system costs. It stands in one busy view and switches off one thing at a time. Use it to decide what to tune. It is not a measurement of the game.
- Offscreen runs are uncapped, without VSync, to show the headroom. The on-display run uses the settings a player gets.

## Measurements

<!-- measurements: written by Tools/perf/report.py -->

None yet.

<!-- end of measurements -->
