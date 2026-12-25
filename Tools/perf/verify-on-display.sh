#!/bin/bash
# Measure the packaged game on the built-in display, as a player sees it. Takes about 5 minutes.
# Close other apps first, leave the Mac on mains power, and do not touch it while it runs.
#
#   Tools/perf/verify-on-display.sh               the standard route
#   Tools/perf/verify-on-display.sh --long        20 minutes, with a warmed-up Mac
#   Tools/perf/verify-on-display.sh --app PATH    another packaged build
set -euo pipefail
cd "$(dirname "$0")/../.."
route=benchmark; app=()
while [ $# -gt 0 ]; do
  case $1 in --long) route=benchmark-long ;; --app) app=(--app "$2"); shift ;; *) echo "unknown option $1"; exit 2 ;; esac
  shift
done
if python3 Tools/perf/machine.py locked; then echo "The screen is locked. Unlock it first."; exit 1; fi
if ! system_profiler SPDisplaysDataType | grep -q 'Built-in'; then echo "The built-in display is off. Open the lid."; exit 1; fi
if pmset -g batt | grep -q 'Battery Power'; then echo "Note: on battery. Plug in for the acceptance run."; fi
out=$PWD/Saved/Perf/display-$route-$(date +%m%d-%H%M%S)
Tools/perf/run.sh $route --on-display --out "$out" ${app[@]+"${app[@]}"} || true
[ -f "$out/summary.json" ] || exit 1
python3 - "$out/summary.json" <<'PY'
import json, sys
data = json.load(open(sys.argv[1]))
result, segments = data['result'], data['segments']
slow = [name for name, s in segments.items() if s['valid'] and not s['pass']]
void = [name for name, s in segments.items() if not s['valid']]
if (result['width'], result['height']) != (3024, 1964):
    print(f"WARNING: the window was {result['width']}x{result['height']}, not 3024x1964. This run does not count.")
if slow: print(f"NOT YET: 1% low under 60 fps in {', '.join(slow)}.")
if void: print(f"NOT A RESULT, run it again: {', '.join(void)}. The table above says why.")
if not slow and not void: print('PASS: every segment holds 60 fps, 1% lows included.')
PY
echo "Add it to the document with:  python3 Tools/perf/report.py --docs docs/performance.md \"$out\""
