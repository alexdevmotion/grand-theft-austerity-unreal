#!/bin/sh
# Build the vehicle synth without Unreal and render a drive to a WAV, with levels per segment.
#   Tools/audio/render.sh [style] [out.wav] [inside|outside|traffic] [dry|wet]
set -eu
cd "$(dirname "$0")/../.."
mkdir -p Intermediate/audio
clang++ -std=c++20 -O2 -Wall -Wextra -Wshadow Tools/audio/vehicle_render.cpp Source/AusterityAudio/Private/Synth/VehicleSynth.cpp -o Intermediate/audio/render
exec Intermediate/audio/render "$@"
