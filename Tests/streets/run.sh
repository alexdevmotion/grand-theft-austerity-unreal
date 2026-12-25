#!/bin/sh
# Street rules without the engine. `run.sh` checks everything, `run.sh sweep` also chases from many places.
set -eu
cd "$(dirname "$0")/../.."
[ -f Source/ThirdParty/AusteritySim/lib/libausterity_sim.a ] || Tools/build-sim.sh
out=Saved/Streets/tests
mkdir -p "$out"
for name in soak country parking incidents beat pursuit; do
  clang++ -std=c++20 -O2 -Wall -Wextra -Wshadow -Wno-missing-field-initializers \
    -ISource/AusterityStreets/Private -ISource/ThirdParty/AusteritySim/include -ITests/streets \
    Source/AusterityStreets/Private/Core/*.cpp "Tests/streets/$name.cpp" \
    Source/ThirdParty/AusteritySim/lib/libausterity_sim.a -o "$out/$name"
done
"$out/soak" .
"$out/country" .
"$out/parking" .
"$out/incidents" .
"$out/beat" .
"$out/pursuit" .
[ "${1:-}" != sweep ] || "$out/pursuit" . sweep
