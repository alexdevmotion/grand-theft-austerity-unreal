#!/bin/sh
# Measure all 32 vehicles without Unreal and write docs/handling/fleet.md. Takes a few seconds.
set -eu
cd "$(dirname "$0")/../.."
Tools/build-sim.sh > /dev/null
third=Source/ThirdParty/AusteritySim
out=$(mktemp -d); trap 'rm -rf "${out:?}"' EXIT
xcrun clang -std=c11 -O2 -Wall -Wextra -Werror -Wno-unused-function -mmacosx-version-min=15.0 -I "$third/include" \
  Tests/drive/fleet.c "$third/lib/libausterity_sim.a" -o "$out/fleet"
{ echo "Written by \`Tests/drive/fleet.sh\` from the simulation library. Do not edit."; echo; "$out/fleet"; } > docs/handling/fleet.md
