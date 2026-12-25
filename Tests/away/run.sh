#!/bin/sh
# The rules of travel and of life outside the capital, without the engine.
set -eu
cd "$(dirname "$0")/../.."
out=Saved/Away/tests
mkdir -p "$out"
for name in ${*:-$(basename -s .cpp Tests/away/*.cpp)}; do
  clang++ -std=c++20 -O2 -Wall -Wextra -Wshadow -Wno-missing-field-initializers \
    -ISource/AusterityAway/Private -ITests/away Source/AusterityAway/Private/Core/*.cpp "Tests/away/$name.cpp" -o "$out/$name"
  "$out/$name" .
done
