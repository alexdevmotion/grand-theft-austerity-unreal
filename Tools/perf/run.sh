#!/bin/bash
# Measure one route in the packaged game and summarise it.
#
#   Tools/perf/run.sh ROUTE [options]     ROUTE is a file name in Tests/perf without .json
#     --app APP        the packaged game (default: newest in Packages/)
#     --out DIR        default Saved/Perf/<route>-<time>
#     --on-display     a real full-screen window on the built-in display. Default is offscreen.
#     --uncapped       no VSync and no frame limit, to see the headroom. Default for offscreen runs.
#     --size WxH       default 3024x1964
#     --exec "a,b"     extra console commands, for comparing settings
#     --editor         run from the editor build instead. Not a measurement, only to try a route.
#     --busy           do not take both engine slots, so other work may disturb the numbers
#     --held           the caller already holds every slot, for several runs in a row
set -euo pipefail
cd "$(dirname "$0")/../.."
route=$1; shift
app=; out=; display=0; uncapped=0; size=3024x1964; extra=; editor=0; heavy=--heavy; held=0
while [ $# -gt 0 ]; do
  case $1 in
    --app) app=$2; shift ;; --out) out=$2; shift ;; --on-display) display=1 ;; --uncapped) uncapped=1 ;;
    --size) size=$2; shift ;; --exec) extra=$2; shift ;; --editor) editor=1 ;; --busy) heavy= ;; --held) held=1 ;;
    *) echo "unknown option $1"; exit 2 ;;
  esac
  shift
done
script=$PWD/Tests/perf/$route.json
[ -f "$script" ] || { echo "no route $script"; ls Tests/perf; exit 1; }
out=${out:-$PWD/Saved/Perf/$route-$(date +%m%d-%H%M%S)}
mkdir -p "$out"

if [ $editor = 0 ]; then
  [ -n "$app" ] || app=$(ls -dt Packages/*.app Packages/*/*.app 2>/dev/null | head -1 || true)
  [ -d "$app" ] || { echo "no packaged game, run Tools/package.sh first"; exit 1; }
  app=$(cd "$app" && pwd)
  run=("$app/Contents/MacOS/$(defaults read "$app/Contents/Info" CFBundleExecutable)" "/Game/Maps/Romania?Start=story" "-userdir=$PWD/Saved/Perf/user/")
else
  run=("${UE_ROOT:-/Users/Shared/Epic Games/UE_5.9}/Engine/Binaries/Mac/UnrealEditor.app/Contents/MacOS/UnrealEditor" "$PWD/Austerity.uproject" "/Game/Maps/Romania?Start=story" -game)
fi
# macOS slows down an app without a window on the screen. Cocoa reads the last argument.
args=(-NSAppSleepDisabled YES -AusterityPerf="$script" -AusterityOut="$out" -ResX=${size%x*} -ResY=${size#*x} -nosplash -unattended -NoVerifyGC)
if [ $display = 1 ]; then
  python3 Tools/perf/machine.py locked && { echo "The screen is locked. Unlock it, then run this again."; exit 1; }
  args+=(-fullscreen)
  # Keep the display awake for the length of the run.
  run=(caffeinate -d -i "${run[@]}")
else
  args+=(-RenderOffscreen -windowed -ForceRes); uncapped=1
fi
commands=$extra
[ $uncapped = 0 ] || commands="t.MaxFPS 0,r.VSync 0${commands:+,$commands}"
[ -z "$commands" ] || args+=(-ExecCmds="$commands")

python3 Tools/perf/machine.py describe "$out/machine.json"
echo "[perf] $route -> $out"
# The sampler starts inside the lock, so waiting for a slot is not sampled.
status=0
lock=(Tools/ue $heavy exec); [ $held = 0 ] || lock=()
${lock[@]+"${lock[@]}"} /bin/bash -c 'python3 Tools/perf/machine.py sample "$0/machine.csv" & s=$!; "$@"; c=$?; kill $s; exit $c' "$out" "${run[@]}" "${args[@]}" \
  > "$out/game.log" 2>&1 || status=$?
[ $status = 0 ] || { echo "[perf] exit code $status"; grep -E '\[harness\]|Fatal|Assertion' "$out/game.log" | tail -15; }
[ -f "$out/frames.csv" ] || { echo "[perf] no frames were recorded, see $out/game.log"; exit 1; }
python3 Tools/perf/report.py "$out"
# A packaged game always exits with 0, so ask the result.
python3 - "$out/result.json" <<'PY' || status=1
import json, sys
failures = json.load(open(sys.argv[1]))['failures']
for f in failures: print('[perf] FAILED', f)
sys.exit(1 if failures else 0)
PY
exit $status
