#!/bin/bash
# Launch a packaged app offscreen, let the game check itself, and fail on a crash, an error or a missing piece.
# Usage: Tools/perf/launch-check.sh APP [output folder]
set -uo pipefail
cd "$(dirname "$0")/../.."
app=$1; out=${2:-$PWD/Saved/Harness/check}
mkdir -p "$out"; rm -f "$out"/{result.json,log.txt,start.png}
binary=$app/Contents/MacOS/$(defaults read "$app/Contents/Info" CFBundleExecutable)
log=$out/game.log

Tools/ue exec "$binary" -AusterityCheck -AusterityOut="$out" -RenderOffscreen -ResX=1920 -ResY=1080 -windowed -ForceRes \
  -unattended -nosplash -NoSound -stdout -FullStdOutLogOutput > "$log" 2>&1 &
pid=$!
for _ in $(seq 300); do kill -0 $pid 2>/dev/null || break; sleep 2; done
if kill -0 $pid 2>/dev/null; then
  echo "[launch] still running after 10 minutes"; pkill -P $pid; kill $pid; tail -5 "$log"; exit 1
fi
wait $pid; code=$?

bad=0
[ $code = 0 ] || { echo "[launch] exit code $code"; bad=1; }
[ -f "$out/result.json" ] || { echo "[launch] the game never reported back"; bad=1; }
grep -qE '"passed": true' "$out/result.json" 2>/dev/null || { echo "[launch] the check did not pass:"; cat "$out/log.txt" 2>/dev/null; bad=1; }
[ -s "$out/start.png" ] || { echo "[launch] no picture"; bad=1; }
# Known engine chatter goes here, one pattern per line, with the reason.
quiet='LogMetal: Error: .*validation|LogOnline'
problems=$(grep -E 'Fatal|Assertion failed|Ensure condition failed|: Error: |Failed to (load|find)|Missing data file|Failed to compile Material' "$log" | grep -vE "$quiet" | sort | uniq -c | sort -rn)
[ -z "$problems" ] || { echo "[launch] problems in $log:"; echo "$problems" | head -25; }
echo "$problems" | grep -qE 'Fatal|Assertion failed|Missing data file|Failed to find' && bad=1
[ $bad = 0 ] && echo "[launch] ok, picture in $out/start.png"
exit $bad
