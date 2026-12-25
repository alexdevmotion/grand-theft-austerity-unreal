# Packaging, performance and tests

"Packaged" means seen in the app that `Tools/package.sh` made, not in the editor. All runs so far were offscreen with the screen locked.

| Feature | Source | Status | Proof |
| --- | --- | --- | --- |
| Native arm64 app from one command | `Tools/package.sh` | playable | Package 8 (the commit that adds this line). arm64, signed, 2.4 GB, all 64 files of `Data/`, every asset the code names, no native shader libraries ([building.md](../building.md)). `Tools/perf/launch-check.sh` passed and its picture shows the title page |
| Fresh clone to a running game | `Tools/bootstrap.sh`, `Tools/get-art.sh` | partial | From the public address without a login, commit 5fbddd2: clone 7 s, art 15 min at about 3 MB/s, C++ 11 min while other work ran. Its assets, map and game are not finished yet |
| 60 fps with 1% lows at 60 on the built-in display | [performance.md](../performance.md) | missing | Not reached offscreen, not measured on the display. The owner can run `Tools/perf/verify-on-display.sh` |
| Frame, CPU, GPU, memory, swap and resolution log | `Source/Austerity`, `Tools/perf` | playable | `Tools/perf/run.sh benchmark` writes `frames.csv`, `machine.csv` and the tables in [performance.md](../performance.md). A segment that was hardly driven or that swapped is marked "not a result" |
| Save recovery and separate slots | `Austerity.Core.SaveRecovery`, `Austerity.Core.SlotIsolation` | partial | Automated tests in the editor. Not tried by hand in a package |
| Scripted runs never touch the player's campaign | `Source/AusterityCore/Private/AusteritySave.cpp` | playable | Packaged runs write to `ScriptProgress/` in their own results folder |
| Scripted play with real key events | `Tests/functional`, `Tools/play.sh` | partial | The table below. Thirteen scripts have passed in the current package |

## Scripts in a package

| Script | Package | Result |
| --- | --- | --- |
| `escape`, `opening`, `occupied-car`, `metro`, `garage-course`, `garage-drives`, `job-press`, `job-power`, `night-again` | 8 | passed on 25 December, 10:00 to 10:06, with a content build running beside them |
| `escape-wing` | 8 | passed eight times out of eight, about 3 s from one E at the front wing to the seat. In packages 6 and 7 the first E was lost in five runs of ten: it fell between two searches for something to use, which run every 0.12 s. E and F now search when they are pressed |
| `desk-asleep`, `job-on-foot`, `night-on-foot` | 8 | passed. The free city shows the card, the clock and the marker of jobs and night events. The two desks offer nothing while no outing runs |
| `peco` | 4 | failed for the same reason |
| `tapes` | none | stopped before it finished |
| `ram-street` (4), `coast-holiday`, `coast-water`, `pass-errands`, `pass-bears`, `look-around` | none | no valid run. `ram-street` failed in package 4 because it began on the title page |
