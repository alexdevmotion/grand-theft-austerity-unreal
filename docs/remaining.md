# What is left

In the order it matters. [What works](parity.md) has the full tables with the proof for each row. The [register](register.md) lists missing recordings, art, permissions and the changes made on purpose.

## Before anyone calls it finished

1. **Reach 60 frames per second.** No measured segment holds it: averages are 39 to 58 fps, 1% lows 23 to 34 ([performance](performance.md)). The cockpit at night in the rain is the slowest view, about 50 ms a frame at one spot, because of its mirrors. Then prove it on the display with `Tools/perf/verify-on-display.sh`, and with `--long` for 20 minutes.
2. **Play the campaign through without help.** A script with real key presses reached the city ending from the first bill, but it needed eight runs from checkpoint to checkpoint, one shortened drive and twice no police.
3. **Play it by hand.** No person has judged the handling, the difficulty or the timing of the jokes.
4. **Connect a gamepad.** The pad is tested with recorded input only, and nobody has felt the rumble.
5. **Listen to it.** Levels, ducking and speech were measured, not heard.

## Built, and not proven in the city

- **The campaign without help.** The script that played the city ending needed eight runs from checkpoint to checkpoint, one shortened drive, and the police called off after the invoice and before the gate. The block ending has only been played from the gate on.
- **Mist on the windscreen.** At night in the rain, with a cold engine, it is thick and blocky. A better glass is built and not in the game yet.
- **Motorcade, outer circuit, the rally with your own ghost, video copies.** Built and tested by their rules. No run has reached the prize in the packaged game.
- **The rally on the pass.** The scripted driver got stuck before the finish.
- **The paper at the coast** keeps asking for the summer pass after it is bought.
- **Repairs at the car.** Holding the key works, but one slow frame of more than 0.12 seconds cancels it, and no test has seen a repair through to the end.
- **PECO, the video tapes, quick starts.** Their last test scripts were stopped or started on the wrong screen.
- **Traffic for ten minutes.** Red lights, collisions and jams were counted without the engine. In the game it ran for a few minutes at a time.
- The areas' own lists: [story](parity/story.md), [night and jobs](parity/jobs.md), [away](parity/away.md), [interface](parity/ui.md), [people](parity/people.md).

## Missing or a stand-in

- Two actors for „S-a dat apă!” and „Închide, că se duce!”, and recordings for most lines of București ’89 and the four new systems.
- Swimwear for the beach, boxing kit for the ring, a hard hat for the factory.
- Trees, grass and rocks as scans. Today a script grows them, and they look plain up close.
- Windows that wind down, an engine bay, moving needles for fuel and temperature.
- The 58 extracts of *Ce ne enervează*. They need the owner's confirmation that the show's approval covers this remake.

## Technical

- `lldb` finds the lines of the Blood sources, but no breakpoint was hit, because Developer Mode is off on the Mac that built this. `sudo DevToolsSecurity -enable` switches it on.
- The packaged game crashed once in play, in the engine's background update of the culling grid. `r.SceneCulling.Async.Update=0` now runs that update in line. Nobody has played long enough to say that it is cured.
- Apple Silicon only. The pinned Blood compiler and the build script have no Windows or Intel version.
- The app is signed to run locally. It is not notarised, so another Mac shows a warning before the first start.
- The moves are not `UAnimSequence` assets, so Sequencer and Persona cannot open them. [People](parity/people.md) says why.
