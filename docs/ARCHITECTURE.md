# Architecture

An Unreal Engine 5.9 project. The rules are written in Blood, everything that touches the engine is C++, and all art is made by scripts.

## Units and axes

The original is in metres, right-handed, +Y up, **-Z forward**, yaw about +Y. Unreal is in centimetres, left-handed, +Z up, **+X forward**.

    UE.X = -ref.z * 100      UE.Y = ref.x * 100      UE.Z = ref.y * 100      UE yaw(deg) = -degrees(ref.yaw)

So original forward becomes +X and original right becomes +Y. The world origin is the same point in both. C++ uses `AusterityAxes::FromRef/ToRef` only. Every JSON file exported from the original stays in **original units and axes**, says so in a top-level `"space": "ref-m-yup-negz"`, and is converted on load. Every GLB is exported in original axes and metres. `Tools/unreal/import_glb.py` owns the rotation so that an imported mesh placed at identity is correct. Nothing else compensates for axes.

Vehicle and character meshes: origin at the ground, centre of the footprint, facing original -Z.

## Modules

| Module (`Source/`) | Responsibility |
| --- | --- |
| `AusterityCore` | Axes, JSON data, events, interfaces, saves, wanted level, objectives, dialogue requests, panels, settings |
| `Austerity` | Game mode, game instance, startup, and the harness that plays the scripts in `Tests/` |
| `AusteritySim` and `Sim/` | The Blood rules behind a C interface, with a thin C++ wrapper |
| `AusterityVehicles` | Physics of the player's and other cars, damage, cameras, doors, cockpits, the handling course and its telemetry |
| `AusterityWorld` | City, coast, mountains, interiors, breakables, streaming, weather, light and water |
| `AusterityPeople` | Bodies, faces, animation, movement on foot, first person, combat, characters and crowds |
| `AusterityStreets` | Traffic, lights, the Miliția, pursuits, roadblocks, helicopter and arrest |
| `AusterityStory` | The campaign, both endings, București ’89, jobs, night events and secrets |
| `AusterityAway` | Metro and trains, the Transfăgărășan and Costinești |
| `AusterityAudio` | Dialogue, radio, engines, foley and the mix |
| `AusterityUI` | Title, HUD, subtitles, map, papers, panels, settings and photo mode |
| `AusterityEditor` | Importers and checks that run in the editor |

Modules depend on `AusterityCore`, and on `AusteritySim` for rules, never on each other. They talk through Core: interfaces, subsystems and events. `Austerity` may depend on all of them.

## Rules live in Blood

Drivetrain, tyre forces, mission state, wanted level, economy, scoring, combat timing and queues are written in Blood in `Sim/` and exported through one versioned C interface, `Source/ThirdParty/AusteritySim/include/austerity_sim.h`. Plain data goes in and out, and the caller owns the memory. C++ holds object lifetimes, reflection, contacts and rendering. [blood-evaluation.md](blood-evaluation.md) records the trial that decided this.

## Assets are generated

The repository holds the sources: GLB, PNG, WAV, JSON, and the scripts that make them. `Content/` is not committed. `Tools/build-content.sh` creates it with one script per area, `Tools/unreal/build_<area>.py`, and each can be run again safely. Data the game reads while it runs is in `Data/<area>/` and ships with the app.

## Paths

Scripts read these variables and fall back to the defaults.

| Variable | What | Default |
| --- | --- | --- |
| `UE_ROOT` | Unreal Engine 5.9 | `/Users/Shared/Epic Games/UE_5.9` |
| `BLOOD_HOME` | Blood 0.0.22 | Downloaded by the build |
| `GTA_REFERENCE` | A checkout of the original game with its packages installed. Only the exporters in `Tools/ref-export` need it, and their results are committed | none |

## Working on it

- Run Unreal, its build tool and the cooker through `Tools/ue`. It queues them so that two copies do not run a Mac out of memory.
- Bind input to action names, never to keys ([controls.md](controls.md)).
- A feature counts when it runs in the game. Record it in [parity](parity.md) with its source, status and the test, trace or capture that proves it.
- List every third-party asset in [provenance.md](provenance.md) with its licence and source.
