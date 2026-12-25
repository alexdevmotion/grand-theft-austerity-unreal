#!/bin/sh
# Import the exported world and build /Game/Maps/Romania. Unchanged files are skipped.
#   Tools/build-world.sh [steps] [regions]
# steps:   materials,meshes,props,rides,kit,clutter,level (default: all)
# regions: a pattern for files in SourceArt/World/regions, for example '_-1_0\.' for the AFI district
set -eu
cd "$(dirname "$0")/.."
export WORLD_STEPS="${1:-materials,meshes,props,rides,kit,clutter,level}" WORLD_REGIONS="${2:-.}"
mkdir -p Saved
log="Saved/build-world.log"
# Materials cannot compile without a renderer, so this is a whole editor drawing into nothing.
Tools/ue run -ExecutePythonScript="$PWD/Tools/unreal/build_world.py" -unattended -RenderOffscreen -nosplash -NoSound -stdout -FullStdOutLogOutput > "$log" 2>&1 || true
grep -E "\[austerity\]" "$log" | sed 's/.*\[austerity\] //' | tail -20
if grep -qE "LogPython: Error" "$log"; then grep -E "LogPython: Error" "$log" | sed 's/.*Error: //' | tail -20; exit 1; fi
grep -q "world built" "$log" || { echo "The editor stopped early. See $log"; exit 1; }
