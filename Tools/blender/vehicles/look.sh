#!/bin/sh
# Import cars, stand them in the showroom and photograph them in the game, all in one editor slot.
#   Tools/blender/vehicles/look.sh "dacia1300-scarab aro244" "dacia1300-scarab:wet aro244:dry --views=front34,cockpit"
# "-" as the first argument imports nothing. No second argument takes no pictures. Pictures land in Saved/Shots, logs in Saved/look.
cd "$(dirname "$0")/../../.." || exit 1
if [ "$1" != --inside ]; then exec Tools/ue exec Tools/blender/vehicles/look.sh --inside "$@"; fi
shift
bin="${UE_ROOT:-/Users/Shared/Epic Games/UE_5.9}/Engine/Binaries/Mac"
project=$PWD/Austerity.uproject
quiet="-unattended -nosplash -NoSound -stdout -FullStdOutLogOutput"
log=Saved/look; mkdir -p $log
stand=${2:++ $2}
"$bin/UnrealEditor-Cmd" "$project" -run=pythonscript "-script=$PWD/Tools/unreal/build_vehicles.py $1 $stand" -AllowCommandletRendering -nop4 $quiet > $log/import.log 2>&1
grep -E "austerity\]|LogPython: Error|error X|\.usf" $log/import.log | grep -v LogInit | cut -c1-250
[ -n "$2" ] || exit 0
"$bin/UnrealEditor.app/Contents/MacOS/UnrealEditor" "$project" -game /Game/Vehicles/Showroom/Showroom -RenderOffscreen -ResX=1600 -ResY=900 -ForceRes $quiet \
  '-ExecCmds=Austerity.Shots Saved/showroom.json' -NSAppSleepDisabled YES > $log/game.log 2>&1
grep -E "shot |LogMaterial.*rror|Fatal|Assert" $log/game.log | cut -c1-200 | tail -4
