# Blood evaluation

Decision: **Blood stays the gameplay language.** No blocker was found in compilation, linking, correctness or speed. A packaged Mac app plays through the rules. Stepping in a debugger is still to be shown, see the end.

## Versions

| | |
| --- | --- |
| Compiler | Blood 0.0.22 (`#609f4152`, store vintage `#97d9c993`), macOS arm64 |
| Archive | `blood-0.0.22-macos-arm64.tar.gz` from the official release, SHA-256 `c25990eff1787df0a1be04a66173f5f46c32d0c9c90766ec3b28a70d6f17d5c4`, equal to the published `SHA256SUMS.txt` |
| Binary | SHA-256 `ebe937efe9b4639d2767c8978a81a69ca41f9a3b7ffab14624a953df24d551c4` |
| Tested on | Apple M4 Max, macOS 27.2.1, Apple clang 21.0.0, Unreal Engine 5.9 |

## Commands

```sh
Tools/build-sim.sh --fetch     # download the pinned compiler if it is missing, check both hashes, build
Tools/build-sim.sh             # build if a source changed. Unreal's build runs this
Tools/build-sim.sh --update    # after a change in abi.blood or exports.blood: rewrite the header too
Tools/build-sim.sh --symbols   # with source lines for lldb and Instruments
Tests/sim/run.sh               # build, then every C test
Tools/ue test Austerity.Sim    # the same library inside the Unreal editor
```

The script turns off Blood's own toolchain switching and network use, and runs:

```sh
blood build . --release --emit staticlib --rt-prefix aus_rt --emit-header X.h -o X.a
```

A build takes about 2 s and gives one static library of 1.2 MB. It needs nothing at run time beyond the system's C library. Built offline, with an empty home folder and from different folders, it comes out byte for byte the same. So does a build with a compiler freshly fetched from the release page. `--symbols` stores the folder's path, so only those builds differ.

## The boundary

`abi.blood` holds the structs and constants, `exports.blood` the functions, and `header.py` writes `austerity_sim.h` from them. The build compares that header with the one the compiler emits and stops if a field, offset or parameter differs.

- `@repr(C)` structs arrive as `const T *` or `T *`, and `[u8]` as pointer and length. The caller owns all memory.
- Step functions allocate nothing and hold no globals. `aus_fleet_load` allocates while it reads JSON, and frees it.
- Each export checks sizes, versions and numbers, works on a copy and writes back only on success.
- The same inputs give the same bytes on any thread, at 24 to 1000 fps through the fixed-step clock, in the C tests and in the editor.

## Traps

A bug inside Blood does not take the game down. The exported call returns 0 and leaves a record for its thread. The next call works as usual.

| Cause | Code | Message |
| --- | --- | --- |
| Integer overflow | 1 | `trap: integer_overflow in austerity_sim:austerity_sim.story_act at story.blood:177` |
| Division by zero | 2 | same form |
| Shift too far | 3 | same form |
| Index out of bounds | 4 | `... index 3 out of bounds for len 3` |
| NULL, or a writable struct passed twice | 9 | `trap: assertion_failed ... (expr -1)`, without a line |

Three things do not trap:

- `f64.to_i32()` saturates and gives 0 for NaN. `1.0 / 0.0` is infinity. The exports refuse numbers that are not finite.
- Endless recursion ends the process with SIGSEGV. The rules contain no recursion. Ten million nested brackets given to `aus_fleet_load` come back as `AUS_ERR_PARSE`.
- A handler must read the record on the thread that made the call.

`Tests/sim/abi.c` makes 100,000 trapped calls in a row, then a good one. A trapped call costs 0.2 µs.

## Cost

From `Tests/sim/cost.c` and `vehicles.c` on a busy machine, mean over 100,000 calls:

| Call | µs |
| --- | --- |
| One car, one 120 Hz step with 4 wheel substeps | 0.9 to 1.2 |
| The same inside the Unreal editor | 0.8 to 1.1 |
| Ring | 0.09 |
| Player's fight | 0.07 |
| One opponent, mountain rally | 0.05 |
| All 48 achievements against the whole game state | 0.07 |
| The whole pack of 36 bears | 2.0 |
| Chess hint, mate in two | about 100, once per question |
| Story, pursuit, pistols, petrol run | 0.04 to 0.05 |
| Load a car from `fleet.json`, drive half a second, drop it | 150 to 160 |

At 60 fps a frame with one simulated car and every city rule running takes under 3 µs, and under 5 µs with the bears of the 16,667 available. Twenty full cars would take about 45 µs.

A build with `--dev` steps a car in about 6 µs. Always link the release build.

## Create, destroy, restart

- 3,100 cars loaded, driven and dropped: the heap did not grow and each result matched its first run.
- 1,000 threads, each with a car of its own: the heap did not grow.
- Every C test but `cost.c` also passes with AddressSanitizer in both the callers and the library (`blood build --asan`). `cost.c` measures the heap, which the sanitizer itself fills.
- The packaged, cooked Mac app runs the same static library. On 25 December it drove a taxi run of 43 lei on the driving model and decided a round of the ring in it.
- The editor started several times with the library linked in. The ABI check in `AusteritySimModule.cpp` logged `Gameplay rules 1.1` each time.

## Is it the same game?

The recorders in `Tests/sim/original/` run the original TypeScript with random buttons and write what it did. The C tests replay that into the library and compare every step: fights, chases, pistols, the ring, the petrol run, the night events, the rally, the concert, every purchase, the bears, the beach games, chess, the metro and the achievements. Longer runs with other seeds, up to 1.2 million rows, matched too.

## What got in the way

None of these is a blocker. Each was reproduced in a package of a few lines.

1. **One namespace, one name.** Two files cannot each have a private `fn clamp`.
   ```
   [load] rejected duplicate_definition: `dup.clamp` is declared in a.blood and b.blood
   ```
2. **No default for structs with arrays.** `@derive(std.Default)` on a struct with `[f64; 6]` fails with `rejected derive_attr: ratios: its type has no Default impl`. `header.py` writes a `zero()` for each struct instead, in `zero.blood`.
3. **Literals do not pass through a binding.** This is refused with `untyped_literal`:
   ```
   let price = match style { 22 => 38, _ => -1 }
   if price > 0 { price } else { 0 }
   ```
   `let price: i32 = match ...` works.
4. **Byte strings are slices.** `const WORD: [u8] = b"PAINE"` works. `const WORD: [u8; 5] = *b"PAINE"` is a syntax error.
5. **No hidden padding in the ABI.** A struct with an odd number of `u32` before an `f64` needs a named filler. The header calls it `reserved_flags`.
6. **macOS 15 at least.** The objects are marked for macOS 15.0. A project that targets 14.0 links with a warning. The game's minimum should be 15.0.
7. **A noisy lint.** `blood lint` advises against `Copy` on every struct over 64 bytes. Plain copies are the point of this ABI, so we ignore it.
8. **The compiler reads stdin.** `blood show` and `blood map` wait for input in a script. Give them `</dev/null`.

## Not shown yet

- **Stepping in lldb.** With `--symbols`, lldb finds `sunday.blood:82` and its inlined caller. Developer Mode is off on this Mac, so lldb stops at an administrator prompt and no breakpoint was hit.
- **Windows or Intel.** The pinned compiler and the script are for Apple Silicon only.
