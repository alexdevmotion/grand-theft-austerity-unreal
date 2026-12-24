#!/bin/sh
# Build the Blood library, then run its tests from C. Tests/sim/run.sh --update rewrites the golden traces.
set -eu
cd "$(dirname "$0")/../.."
Tools/build-sim.sh
third=Source/ThirdParty/AusteritySim
out=$(mktemp -d); trap 'rm -rf "$out"' EXIT
failed=0
for source in Tests/sim/*.c; do
  name=$(basename "$source" .c)
  xcrun clang -std=c11 -O2 -Wall -Wextra -Werror -mmacosx-version-min=15.0 -I "$third/include" \
    "$source" "$third/lib/libausterity_sim.a" -o "$out/$name"
  "$out/$name" "$@" || failed=1
done
exit $failed
