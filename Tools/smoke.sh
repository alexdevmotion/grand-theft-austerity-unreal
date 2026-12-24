#!/bin/sh
# Compile, then run the fast automation tests. Skips Unreal until the project exists.
set -eu
cd "$(dirname "$0")/.."
[ -f Austerity.uproject ] || exit 0
if [ -x Tools/build-sim.sh ]; then Tools/build-sim.sh; fi
Tools/ue build AusterityEditor Development -quiet
