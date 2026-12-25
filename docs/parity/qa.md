# Packaging, performance and tests

"Packaged" means seen in the app that `Tools/package.sh` made, not in the editor. All runs so far were offscreen with the screen locked.

| Feature | Source | Status | Proof |
| --- | --- | --- | --- |
| Native arm64 app from one command | `Tools/package.sh` | playable | Package 9 (the commit that adds this line). arm64, signed, 2.5 GB, all 64 files of `Data/`, every asset the code names, no native shader libraries ([building.md](../building.md)). `Tools/perf/launch-check.sh` passed and its picture shows the title page |
| Fresh clone to a running game | `Tools/bootstrap.sh`, `Tools/get-art.sh` | playable | From the public address without a login, commit 5fbddd2: one command, 1 h 43 min, no error ([times per step](../building.md)). The game built there passed `escape` offscreen at the first try. That build lacked the car in the title's garage, the shapes of distant cars and the night lights of trams and buses, because the areas were built in the wrong order. The new order was tested by building those areas again in the same clone, not by a second clone. The same clone, pulled to 6318ffe, then made a standalone app with `bootstrap.sh --package` in 13 min. Its launch check passed and the app opened on the display |
| 60 fps with 1% lows at 60 on the built-in display | [performance.md](../performance.md) | missing | Not reached offscreen, not measured on the display. The owner can run `Tools/perf/verify-on-display.sh` |
| Frame, CPU, GPU, memory, swap and resolution log | `Source/Austerity`, `Tools/perf` | playable | `Tools/perf/run.sh benchmark` writes `frames.csv`, `machine.csv` and the tables in [performance.md](../performance.md). A segment that was hardly driven or that swapped is marked "not a result" |
| Save recovery and separate slots | `Austerity.Core.SaveRecovery`, `Austerity.Core.SlotIsolation` | partial | Automated tests in the editor. Not tried by hand in a package |
| Scripted runs never touch the player's campaign | `Source/AusterityCore/Private/AusteritySave.cpp` | playable | Packaged runs write to `ScriptProgress/` in their own results folder |
| Scripted play with real key events | `Tests/functional`, `Tools/play.sh` | partial | The table below. Thirteen scripts have passed in the current package |

## Scripts in a package

| Script | Package | Result |
| --- | --- | --- |
| `escape`, `opening`, `occupied-car`, `metro`, `garage-course`, `garage-drives`, `job-press`, `job-power`, `night-again` | 8, 9 | passed on 25 December, last between 10:32 and 10:38 |
| `story:block` | 9 | passed twice, from the bill to the last shout. The script moves Ilie |
| `story:city` | 9 | reached the ending in three runs of three, but failed one check each time: after the stairs to dispatch the card changed one frame after the step. One of them also met three stars where it expected none, while another game ran beside it. The card now changes with the step, and the run passes whole in the editor build. In no package yet |
| `escape-wing` | 8, 9 | passed nine times out of nine, about 3 s from one E at the front wing to the seat. In packages 6 and 7 the first E was lost in five runs of ten: it fell between two searches for something to use, which run every 0.12 s. E and F now search when they are pressed |
| `desk-asleep`, `job-on-foot`, `night-on-foot` | 8, 9 | passed. The free city shows the card, the clock and the marker of jobs and night events. The two desks offer nothing while no outing runs |
| `peco` | 4 | failed for the same reason |
| `tapes` | none | stopped before it finished |
| `ram-street` (4), `coast-holiday`, `coast-water`, `pass-errands`, `pass-bears`, `look-around` | none | no valid run. `ram-street` failed in package 4 because it began on the title page |
