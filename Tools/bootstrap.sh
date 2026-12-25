#!/bin/bash
# From a fresh clone to a running game. Safe to run again: finished steps are quick.
#
#   Tools/bootstrap.sh              check the tools, build everything, run the quick tests, start the game
#     --check                       only check the tools
#     --package                     also make the packaged app and start that instead
#     --no-run                      build, but do not start the game
set -euo pipefail
cd "$(dirname "$0")/.."
UE_ROOT=${UE_ROOT:-/Users/Shared/Epic Games/UE_5.9}; export UE_ROOT
export BLOOD_HOME=${BLOOD_HOME:-$HOME/pers/toolchains/blood/0.0.22}

check=0; package=0; run=1
for arg in "$@"; do
  case $arg in --check) check=1 ;; --package) package=1 ;; --no-run) run=0 ;; *) echo "unknown option $arg"; exit 2 ;; esac
done

bad=0
ok() { printf '  ok       %s\n' "$*"; }
missing() { printf '  MISSING  %s\n           %s\n' "$1" "$2"; bad=1; }

echo "Tools"
if [ "$(uname -sm)" = "Darwin arm64" ]; then ok "Apple Silicon Mac, macOS $(sw_vers -productVersion)"; else missing "an Apple Silicon Mac" "No other machine is supported yet."; fi
if xcode=$(xcodebuild -version 2>/dev/null); then
  ok "${xcode%%$'\n'*}"
  xcrun --find metal > /dev/null 2>&1 && xcrun metal --version > /dev/null 2>&1 && ok "Metal toolchain" || missing "the Metal toolchain" "Run: xcodebuild -downloadComponent MetalToolchain"
  xcodebuild -checkFirstLaunchStatus > /dev/null 2>&1 || missing "Xcode's first launch" "Run: sudo xcodebuild -runFirstLaunch"
else missing "Xcode 27 or newer" "Install it from the App Store, open it once, then: sudo xcode-select -s /Applications/Xcode.app"; fi
if [ -x "$UE_ROOT/Engine/Binaries/Mac/UnrealEditor.app/Contents/MacOS/UnrealEditor" ]; then
  version=$(python3 -c 'import json,sys; v=json.load(open(sys.argv[1])); print("%d.%d.%d" % (v["MajorVersion"], v["MinorVersion"], v["PatchVersion"]))' "$UE_ROOT/Engine/Build/Build.version")
  case $version in 5.9.*) ok "Unreal Engine $version" ;; *) missing "Unreal Engine 5.9 (found $version)" "Set UE_ROOT to a 5.9 installation." ;; esac
else missing "Unreal Engine 5.9 in $UE_ROOT" "Install 5.9 with the Epic Games Launcher, or set UE_ROOT."; fi
if command -v git-lfs > /dev/null; then ok "$(git lfs version | cut -d' ' -f1)"; else missing "Git LFS" "Run: brew install git-lfs"; fi
command -v python3 > /dev/null && ok "$(python3 --version)" || missing "python3" "It comes with Xcode's command line tools."
if [ -x "$BLOOD_HOME/blood" ]; then ok "Blood in $BLOOD_HOME (build-sim.sh checks its version and SHA-256)"; else ok "Blood 0.0.22 will be downloaded to $BLOOD_HOME"; fi
if command -v blender > /dev/null || [ -x /Applications/Blender.app/Contents/MacOS/Blender ]; then ok "Blender"; else printf '  optional %s\n' "Blender. Without it distant cars are plain boxes. Run: brew install --cask blender"; fi
free=$(df -g . | awk 'NR==2 {print $4}')
if [ "$free" -ge 40 ]; then ok "$free GB free"; else missing "40 GB of free disk space (found $free)" "The derived data and the package need it."; fi
[ $bad = 0 ] || { echo "Install what is missing, then run this again."; exit 1; }
[ $check = 0 ] || exit 0

step() { echo; echo "$(date +%H:%M:%S) $*"; }
step "Large files"
Tools/get-art.sh

step "Gameplay rules (Blood)"
Tools/build-sim.sh --fetch

step "C++"
Tools/ue build AusterityEditor Development | grep -E 'error|Result|Total time' || true
[ -f Binaries/Mac/libUnrealEditor-Austerity.dylib ] || { echo "The editor modules did not build"; exit 1; }

step "Unreal assets and the map, from SourceArt and Data. The first time takes a while."
Tools/build-content.sh --changed

step "Quick tests"
Tools/smoke.sh --all

if [ $package = 1 ]; then step "Package"; Tools/package.sh; app=$(ls -dt Packages/*.app Packages/*/*.app 2>/dev/null | head -1 || true); fi
if [ $run = 1 ]; then
  step "Starting the game"
  if [ $package = 1 ]; then open "$app"; else exec Tools/ue run /Game/Maps/Romania -game -fullscreen; fi
fi
