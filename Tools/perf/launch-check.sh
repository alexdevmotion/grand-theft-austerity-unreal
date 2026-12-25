#!/bin/bash
# Launch a packaged app offscreen, let the game check itself, and fail on a crash, an error or a missing piece.
# Usage: Tools/perf/launch-check.sh APP [output folder]     AUSTERITY_HELD=1 when the caller already holds a lock for it
set -uo pipefail
cd "$(dirname "$0")/../.."
app=$1; out=${2:-$PWD/Saved/Harness/check}
mkdir -p "$out"; rm -f "$out"/{result.json,log.txt,start.png}
binary=$app/Contents/MacOS/$(defaults read "$app/Contents/Info" CFBundleExecutable)
log=$out/game.log; touch "$out/started"

# The time limit starts when the slot is ours, not while other work holds it.
limit='import subprocess, sys
try: sys.exit(subprocess.run(sys.argv[1:], timeout=600).returncode)
except subprocess.TimeoutExpired: print("[launch] still running after 10 minutes"); sys.exit(124)'
slot=(Tools/ue exec); [ -z "${AUSTERITY_HELD:-}" ] || slot=(env)
"${slot[@]}" python3 -c "$limit" "$binary" "/Game/Maps/Romania?Start=title" -NSAppSleepDisabled YES "-userdir=$out/user/" -AusterityCheck -AusterityOut="$out" -RenderOffscreen \
  -ResX=1920 -ResY=1080 -windowed -ForceRes -unattended -nosplash -NoSound -stdout -FullStdOutLogOutput -ForceLogFlush > "$log" 2>&1
code=$?

bad=0
# The newest crash report from this run says where it stopped, even when the log does not.
report=$(find ~/Library/Logs/DiagnosticReports -name 'Austerity-*.ips' -newer "$out/started" 2>/dev/null | sort | tail -1)
[ -z "$report" ] || { echo "[launch] crashed, $report"; python3 -c 'import json,sys
d=json.loads(open(sys.argv[1]).read().split("\n",1)[1])
for f in d["threads"][d["faultingThread"]]["frames"][:14]: print("    ", f.get("symbol","?")[:140])' "$report"; bad=1; }
[ $code = 0 ] || { echo "[launch] exit code $code"; bad=1; }
[ -f "$out/result.json" ] || { echo "[launch] the game never reported back"; bad=1; }
grep -qE '"passed": true' "$out/result.json" 2>/dev/null || { echo "[launch] the check did not pass:"; cat "$out/log.txt" 2>/dev/null; bad=1; }
[ -s "$out/start.png" ] || { echo "[launch] no picture"; bad=1; }
# Known engine chatter goes here, one pattern per line, with the reason.
quiet='LogMetal: Error: .*validation|LogOnline'
problems=$(grep -E 'Fatal|Assertion failed|Ensure condition failed|: Error: |Failed to (load|find)|Missing data file|Failed to compile Material' "$log" | grep -vE "$quiet" | sort | uniq -c | sort -rn)
[ -z "$problems" ] || { echo "[launch] problems in $log:"; echo "$problems" | head -25; }
echo "$problems" | grep -qE 'Fatal|Assertion failed|Missing data file|Failed to find' && bad=1
# A material without the flag its mesh needs is drawn in the engine's grey default material.
flags=$(grep -hoE 'Material .*missing usage flag.*|.*[Mm]issing usage flag.*' "$log" | sed 's/^\[[^]]*\]\[[ 0-9]*\]//' | sort -u)
[ -z "$flags" ] || { echo "[launch] $(echo "$flags" | wc -l | tr -d ' ') materials would be drawn grey:"; echo "$flags" | head -20 | cut -c1-200; bad=1; }
[ $bad = 0 ] && echo "[launch] ok, picture in $out/start.png"
exit $bad
