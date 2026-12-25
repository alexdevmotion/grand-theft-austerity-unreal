# Packaging, performance and tests

"Packaged" means seen in the app that `Tools/package.sh` made, not in the editor. All runs so far were offscreen with the screen locked.

| Feature | Source | Status | Proof |
| --- | --- | --- | --- |
| Native arm64 app from one command | `Tools/package.sh` | playable | Package 3 (1e2c8f0). arm64, signed, all files of `Data/`, no Git LFS pointers, no native shader libraries ([building.md](../building.md)). `Tools/perf/launch-check.sh` started it: passed, no crash, no grey materials, title in 30 s with a second game running |
| Fresh clone to a running game | `Tools/bootstrap.sh`, `Tools/get-art.sh` | partial | |
| 60 fps with 1% lows at 60 on the built-in display | [performance.md](../performance.md) | missing | Not reached offscreen, not measured on the display. The owner can run `Tools/perf/verify-on-display.sh` |
| Frame, CPU, GPU, memory, swap and resolution log | `Source/Austerity`, `Tools/perf` | playable | `Tools/perf/run.sh benchmark` writes `frames.csv`, `machine.csv` and the table in [performance.md](../performance.md) |
| Save recovery and separate slots | `Austerity.Core.SaveRecovery`, `Austerity.Core.SlotIsolation` | partial | |
| Scripted runs never touch the player's campaign | `Source/AusterityCore/Private/AusteritySave.cpp` | partial | |
| Scripted play with real key events | `Tests/functional`, `Tools/play.sh` | partial | |
