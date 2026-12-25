#!/bin/sh
# Import cars, stand them in the showroom and photograph them in the game.
#   Tools/blender/vehicles/look.sh "dacia1300-scarab aro244" "dacia1300-scarab:wet aro244:dry --views=front34,cockpit"
# "-" as the first argument imports nothing. No second argument takes no pictures. Pictures land in Saved/Shots.
cd "$(dirname "$0")/../../.." || exit 1
log=$(mktemp -d)
stand=${2:++ $2}
Tools/ue py Tools/unreal/build_vehicles.py $1 $stand > "$log/import" 2>&1
grep -E "austerity\]|LogPython: Error|error X|\.usf" "$log/import" | grep -v LogInit | cut -c1-250
[ -n "$2" ] || exit 0
Tools/ue game /Game/Vehicles/Showroom/Showroom -RenderOffscreen -ResX=1600 -ResY=900 -ForceRes -NoSound -stdout -FullStdOutLogOutput \
  '-ExecCmds=Austerity.Shots Saved/showroom.json' > "$log/game" 2>&1
grep -E "shot |LogMaterial.*rror|Fatal|Assert" "$log/game" | cut -c1-200 | tail -4
echo "logs in $log"
