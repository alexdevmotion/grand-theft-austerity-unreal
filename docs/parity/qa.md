# Packaging, performance and tests

| Feature | Source | Status | Proof |
| --- | --- | --- | --- |
| Native arm64 app from one command | `Tools/package.sh` | partial | |
| Fresh clone to a running game | `Tools/bootstrap.sh` | partial | |
| 60 fps with 1% lows at 60 on the built-in display | `docs/performance.md` | missing | Needs the owner: `Tools/perf/verify-on-display.sh` |
| Frame, CPU, GPU, memory and resolution log | `Source/Austerity`, `Tools/perf` | partial | |
| Save recovery and separate slots | `Austerity.Core.SaveRecovery`, `Austerity.Core.SlotIsolation` | partial | |
| Scripted play with real key events | `Tests/functional` | partial | |
