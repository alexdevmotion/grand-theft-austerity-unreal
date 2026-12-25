# Architecture and working agreement

Grand Theft Austerity • S-a dat apă! — Unreal Engine 5.9 remake. Read `docs/BRIEF.md` for the full brief. It is the specification.

## Paths

| What | Where |
| --- | --- |
| Original game, read only, never write here | `$GTA_ORIGINAL`, default `~/pers/austerity-after-hours` |
| Working copy of the original for exporters (`node_modules` present, Node 24) | `$GTA_REFERENCE`, default `~/pers/toolchains/gta-reference` |
| Unreal Engine 5.9.0 | `$UE_ROOT`, default `/Users/Shared/Epic Games/UE_5.9` |
| Blood 0.0.22 | `$BLOOD_HOME`, default `~/pers/toolchains/blood/0.0.22`, compiler source and docs in `../src` |
| Blender 5.3 | `/opt/homebrew/bin/blender` (run with `--background --python-exit-code 1`) |

No absolute home paths in committed files. Scripts read the variables above and fall back to `$HOME`-relative defaults.

## Units and axes

The original is in metres, right-handed, +Y up, **-Z forward**, yaw about +Y. Unreal is in centimetres, left-handed, +Z up, **+X forward**.

    UE.X = -ref.z * 100      UE.Y = ref.x * 100      UE.Z = ref.y * 100      UE yaw(deg) = -degrees(ref.yaw)

So original forward becomes +X and original right becomes +Y. The world origin is the same point in both. C++ uses `AusterityAxes::FromRef/ToRef` only. Every JSON file exported from the original stays in **original units and axes**, says so in a top-level `"space": "ref-m-yup-negz"`, and is converted on load. Every GLB is exported in original axes and metres. `Tools/unreal/import_glb.py` owns the rotation so that an imported mesh placed at identity is correct. Nobody else compensates for axes.

Vehicle and character meshes: origin at the ground, centre of the footprint, facing original -Z.

## Modules and owners

Each area has one owner. Only the owner edits its folders. To change someone else's area, or `AusterityCore`, make the smallest additive change and say so in the commit body.

| Module (`Source/`) | Owner | Responsibility |
| --- | --- | --- |
| `AusterityCore` | lead | Axes, JSON data, events, interfaces, saves, wanted level, objectives, dialogue requests, panels, settings |
| `Austerity` | lead | Game mode, game instance, startup flow, wiring |
| `AusteritySim` + `Sim/` | sim | Blood gameplay rules behind a C ABI, and the thin C++ wrapper |
| `AusterityVehicles` | drive | Player and AI vehicle physics, damage, cameras, doors, cockpit behaviour, handling course, telemetry |
| `SourceArt/Vehicles`, `Content/Vehicles` | cars | Fleet meshes, materials, cockpits, liveries |
| `AusterityWorld`, `Content/World`, `Content/Maps` | world | City, coast, mountains, interiors, breakables, streaming, weather, light, water |
| `AusterityPeople`, `Content/People` | people | Bodies, faces, animation, on-foot movement, first person, combat, NPCs and crowds |
| `AusterityStreets` | streets | Traffic, lights, Miliția, pursuit, roadblocks, helicopter, arrest |
| `AusterityStory` | story | Campaign acts, minigame logic, endings, 1989 life, jobs, secrets |
| `AusterityAudio`, `Content/Audio` | audio | Banks, dialogue, radio, engines, foley, mix |
| `AusterityUI`, `Content/UI` | ui | Title, HUD, subtitles, map, papers, panels, settings, photo mode |
| `Tools/`, `Tests/`, packaging | lead / qa | Build, import, test and performance harness |

Modules depend on `AusterityCore` (and `AusteritySim` for rules), never on each other. Cross-module talk goes through Core: interfaces, subsystems and events. `Austerity` may depend on all of them.

## Rules live in Blood

Gameplay rules and simulation (drivetrain, tyre forces, mission state, wanted level, economy, minigame scoring, combat timing, queue logic) are written in Blood in `Sim/` and exported through one versioned C ABI in `Source/ThirdParty/AusteritySim/include/austerity_sim.h`. Plain data in, plain data out, caller-owned memory, no Unreal types. C++ holds object lifetimes, reflection, Chaos contacts, rendering and glue. If Blood hits a proven blocker, `docs/blood-evaluation.md` records it and the same header gets a C++ implementation. Callers never change.

## Assets are generated

Source assets are committed: GLB, PNG, WAV, JSON, `.blend` where hand-edited, and the scripts that make them. Unreal assets in `Content/` are **created by scripts** (`Tools/unreal/*.py`, run in the editor's Python commandlet) so they can be rebuilt from a clean clone and never conflict in Git. While we work, `Content/` is not committed. Each module has one idempotent entry point, `Tools/unreal/build_<area>.py`, and `Tools/build-content.sh` runs them all. Runtime JSON lives in `Data/<area>/` and is staged with the game.

Use Nanite for opaque static meshes, instancing for repeats, one master material per surface family with instances, power-of-two textures. Everything is budgeted for 60 fps at 3024×1964 output on an M4 Max.

## Working in parallel on one Mac

36 GB of memory is the tightest resource.

- `Tools/ue <command>` is the only way to run Unreal, UnrealBuildTool or the cooker. It queues on machine-wide locks: one lane for compiles, one for landings, three slots for editors and games. `Tools/ue build`, `Tools/ue py <script.py>`, `Tools/ue run [args]`, `Tools/ue test <filter>`, `Tools/ue cook`. Add `--heavy` for a full cook or package, which takes everything.
- Close every editor, browser and server you open. Run browsers headless, one per agent, on your own port.
- Work in your own worktree and branch. Warm it with `Tools/warm.sh`, which clones the built binaries and generated content from the main checkout without using extra disk space.
- Land small and often with `Tools/land.sh "<commit subject>"`. It takes the merge lock, rebases on `main`, compiles, runs the smoke test and fast-forwards `main`. If it fails, fix it on your branch and run it again. Never push to `main` another way. Never force-push. Never leave `main` broken.
- Commit messages: a plain imperative subject, a body that says why when it isn't obvious, and the trailer `Co-Authored-By: Claude Code <noreply@anthropic.com>`.

## Proof

A feature counts when it runs in the game. Record it in `docs/parity.md` with its owner, source, status (`missing`, `partial`, `playable`, `verified`) and the test, trace or capture that proves it. Say plainly what is missing. Never mark something done because the code compiles. Screenshots come from `Tools/ue shot` or the running build, and you look at them before you claim anything about the picture.

## Public repository

This repository is public. No credentials, signing material, personal details, absolute home paths, or assets without redistribution rights. `docs/provenance.md` lists every third-party asset with licence and source. The 58 *Ce Ne Enervează* extracts were approved for the original game. Keep them in `Local/` (ignored by Git) with a documented import path until the owner confirms the remake.
