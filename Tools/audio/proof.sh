#!/bin/sh
# Play written scenes in the real game without speakers, record every bus and measure them.
#   Tools/audio/proof.sh mix drive pursuit stairs payoff street weather radio foley
#   MAP=/Game/Maps/Romania PLAY=drive LENGTH=60 Tools/audio/proof.sh listen
# The second form records the real map while a script from Tests/functional plays it.
set -e
# 30 a second: the offline renderer mixes a thirtieth of a second per frame whatever the frame rate is.
cd "$(dirname "$0")/../.."
[ $# -gt 0 ] || set -- mix drive stairs payoff
takes=$(echo "$*" | tr ' ' '+')
for take in "$@"; do rm -rf "Saved/Audio/$take"; done
Tools/ue game "${MAP:-/Engine/Maps/Entry}" "-AudioProof=$takes" "-AudioSeconds=${LENGTH:-60}" ${PLAY:+"-AusterityPlay=$PLAY"} \
  -DeterministicAudio -UseFixedTimeStep -FPS=30 -nullrhi -stdout -FullStdOutLogOutput \
  "-ini:Engine:[Audio]:UnfocusedVolumeMultiplier=1.0" > Saved/Audio-proof.log 2>&1 || true
grep -E "\[proof\]|Audio: |LogAusterity: (Warning|Error)|LogAudio.*(Error|Warning)|Fatal|Assertion" Saved/Audio-proof.log | grep -v "station" || true
for take in "$@"; do node Tools/audio/measure.mjs "Saved/Audio/$take"; done
