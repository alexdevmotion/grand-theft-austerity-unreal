#!/bin/sh
# Play written scenes in the real game without speakers, record every bus and measure them.
#   Tools/audio/proof.sh mix drive pursuit stairs payoff street weather radio foley
#   MAP=/Game/Maps/Romania PLAY=drive LENGTH=60 Tools/audio/proof.sh listen
#   APP=Packages/Mac/Austerity.app Tools/audio/proof.sh payoff
# The second form records the real map while a script from Tests/functional plays it. The third records the packaged game.
set -e
# 30 a second: the offline renderer mixes a thirtieth of a second per frame whatever the frame rate is.
cd "$(dirname "$0")/../.."
[ $# -gt 0 ] || set -- mix drive stairs payoff
takes=$(echo "$*" | tr ' ' '+')
for take in "$@"; do rm -rf "Saved/Audio/$take"; done
if [ -n "${APP:-}" ]; then set -- "$APP/Contents/MacOS/Austerity" "${MAP:-/Engine/Maps/Entry}" "-userdir=$PWD/"; else set -- Tools/ue game "${MAP:-/Engine/Maps/Entry}"; fi
"$@" "-AudioProof=$takes" "-AudioSeconds=${LENGTH:-60}" ${PLAY:+"-AusterityPlay=$PWD/Tests/functional/$PLAY.json"} \
  -DeterministicAudio -UseFixedTimeStep -FPS=30 -nullrhi -stdout -FullStdOutLogOutput \
  "-ini:Engine:[Audio]:UnfocusedVolumeMultiplier=1.0" > Saved/Audio-proof.log 2>&1 || true
grep -E "\[proof\]|Audio: |LogAusterity: (Warning|Error)|LogAudio.*(Error|Warning)|Fatal|Assertion" Saved/Audio-proof.log | grep -v "station" || true
for take in $(echo "$takes" | tr '+' ' '); do node Tools/audio/measure.mjs "Saved/Audio/$take"; done
