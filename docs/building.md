# Building

The game builds from a clone with no hand-made steps. Unreal assets are not in the repository. Scripts make them from `SourceArt/` and `Data/`.

## What you need

- An Apple Silicon Mac with 40 GB of free disk space. The reference machine is a MacBook Pro, M4 Max, 36 GB.
- Xcode 27 with the Metal toolchain (`xcodebuild -downloadComponent MetalToolchain`).
- Unreal Engine 5.9. Set `UE_ROOT` if it is not in `/Users/Shared/Epic Games/UE_5.9`.
- Git LFS (`brew install git-lfs`). Without it the art arrives as small text files.
- Blood 0.0.22. The build downloads the pinned release and checks its SHA-256. Set `BLOOD_HOME` to use your own copy.
- Blender, if you want distant cars in their real shape (`brew install --cask blender`). Without it the game draws them as plain boxes.

You need no Apple developer account. The app is signed to run locally.

## From a clone to the game

    git clone https://github.com/alexdevmotion/grand-theft-austerity-unreal.git
    cd grand-theft-austerity-unreal
    Tools/bootstrap.sh

One full run from the public address, without a login, took 1 h 43 min on the reference machine (25 December 2026, commit 5fbddd2):

| Step | Time |
| --- | --- |
| `git clone` | 7 s |
| Check of the tools | 4 s |
| Art, 1544 files from the release archive | 15 min |
| Blood library | 2 s |
| C++ | 11 min |
| Audio | 5 min 19 s |
| Away scenes, test course | 1 min 40 s |
| People | 14 min 30 s |
| Story, streets, interface | 46 s, but see below |
| Vehicles | 3 min 29 s |
| World and map | 50 min |

Your times will differ. Two things made this run slower: up to two games at a time and two package builds ran beside it, and it had a low priority for the second half. One thing made it faster: Unreal's shared cache on this Mac already held data from earlier builds, which a new Mac has to make first. The folder was 10 GB at the end.

That run built streets, story and interface before the world and the vehicles, and so left parts of them out without an error. `Tools/build-content.sh` now starts with the world. In the right order streets takes about 3 minutes, most of it for the distant cars. If your clone is older than this change, delete `Content/Streets`, `Content/Story`, `Content/UI` and the files `streets`, `story` and `ui` in `Saved/ContentStamps`, then run `Tools/bootstrap.sh` again.

`Tools/bootstrap.sh --check` only looks for the tools. `--package` ends with a standalone app and opens it.

After `git pull`, run `Tools/bootstrap.sh` again or at least `Tools/get-art.sh`. A pull changes the text that stands for a large file, not the file. `Tools/ue` puts files in place that are already on the disk and stops if one is missing.

## The parts

| Command | What it does |
| --- | --- |
| `Tools/build-sim.sh` | Builds the Blood gameplay library |
| `Tools/ue build` | Compiles the editor modules |
| `Tools/build-content.sh [area]` | Imports the art and builds the map. `--changed` skips areas whose inputs are the same |
| `Tools/ue run` | Opens the editor |
| `Tools/ue game /Game/Maps/Romania` | Plays without packaging |
| `Tools/smoke.sh` | Compiles and runs the quick tests. `main` moves only after it passes |
| `Tools/ue test Austerity` | Runs every automated test |
| `Tools/package.sh` | Makes the app in `Packages/`, checks its contents and launches it once. `--no-content` skips the import when `Content/` is already built |

`Tools/ue` lets two engine processes run at a time on one Mac. Add `--heavy` to have the machine to yourself.

## The package check

`Tools/package.sh` fails when any of these is true:

- the app is not native arm64, or its signature does not verify
- the Blood library is not linked in
- a file from `Data/` is not in the package, or is still a Git LFS pointer
- the code names an asset that is not in `Content/` (`Tools/named-assets.py`)
- the app contains native shader libraries (`*.metallib`)
- a material misses a usage flag, so the engine would draw it in its grey default material
- the game crashes, reports a missing file, or quits with a problem during a short offscreen launch

It leaves a picture of the first view in `Saved/Harness/check/start.png` and the logs in `Saved/Logs/package/`.

## The game target can fail where the editor compiles

Unreal compiles several source files of a module as one. It groups them differently for the game and for the editor, so names that are private to two files can clash in only one of the two. If `Tools/package.sh` stops with "redefinition" errors after `Tools/ue build` went through, set `bUseUnity = false` in the module's `Build.cs`, as AusterityUI, AusterityStory and AusterityStreets do.

## Shader libraries: an engine bug in 5.9

Keep `bSharedMaterialNativeLibraries=False` in `Config/DefaultGame.ini`. That is also the engine's default. With `True` the app cooks without an error and then stops at "Initializing Engine", before the map loads.

`CreateMetalShader` in the engine's `MetalShaderLibrary.cpp` asks every shader for its function without passing specialization constants. `TMetalBaseShader::GetCompiledFunction` then fails its check on the first shader that has some. The light grid's compute shader is one. Without native libraries the engine makes those shaders later, with their constants.

The files are not at fault: Metal loads every function in them. After changing the setting, cook with `Tools/package.sh --clean`. An incremental cook leaves the old libraries in the app.
