#!/bin/bash
# Play the functional scripts in the packaged game, offscreen, one after the other, and write a table of the results.
#
#   Tools/play.sh [options] [name ...]     names are files in Tests/functional without .json (default: all of them)
#                                          story:city and story:block play the campaign to that ending
#     --app APP     the packaged game (default: newest in Packages/)
#     --out DIR     default Saved/Play
#     --size WxH    default 1280x720
#     --held        the caller already holds a lock for it, do not wait for a slot
#     --again       only the ones that have not passed with this build of the app
set -uo pipefail
cd "$(dirname "$0")/.."
app=; out=$PWD/Saved/Play; size=1280x720; again=0; slot=(Tools/ue exec); names=()
while [ $# -gt 0 ]; do
  case $1 in
    --app) app=$2; shift ;; --out) out=$2; shift ;; --size) size=$2; shift ;; --again) again=1 ;; --held) slot=(env) ;;
    -*) echo "unknown option $1"; exit 2 ;;
    *) names+=("$1") ;;
  esac
  shift
done
[ -n "$app" ] || app=$(ls -dt Packages/*.app Packages/*/*.app 2>/dev/null | head -1 || true)
[ -d "$app" ] || { echo "no packaged game, run Tools/package.sh first"; exit 1; }
app=$(cd "$app" && pwd)
binary=$app/Contents/MacOS/$(defaults read "$app/Contents/Info" CFBundleExecutable)
if [ ${#names[@]} -eq 0 ]; then
  for f in Tests/functional/*.json; do f=${f##*/}; names+=("${f%.json}"); done
  names+=(story:city story:block)
fi
mkdir -p "$out"
build=$(stat -f '%m' "$binary")

# A script has its own time limit. This one is for a game that hangs, and starts when the slot is ours.
guard='import subprocess, sys
try: sys.exit(subprocess.run(sys.argv[2:], timeout=int(sys.argv[1])).returncode)
except subprocess.TimeoutExpired: sys.exit(124)'

failed=0
for name in "${names[@]}"; do
  dir=$out/${name/:/-}
  if [ $again = 1 ] && [ "$(cat "$dir/passed" 2>/dev/null)" = "$build" ]; then continue; fi
  mkdir -p "$dir"; rm -f "$dir"/{passed,result.json,log.txt,frames.csv,trace.jsonl,*.png}
  # Settings, photos and saves go beside the results. The player's own are in ~/Library/Application Support/Epic/Austerity.
  common=(-NSAppSleepDisabled YES "-userdir=$dir/user/" -unattended -nosplash -NoSound -RenderOffscreen -windowed -ForceRes "-ResX=${size%x*}" "-ResY=${size#*x}" -stdout -FullStdOutLogOutput -ForceLogFlush)
  case $name in
    story:*) args=("/Game/Maps/Romania?Start=story" "${common[@]}" "-AusterityPlaythrough=${name#story:}" -AusterityReload "-abslog=$dir/unreal.log"); seconds=3600 ;;
    *) script=$PWD/Tests/functional/$name.json
       [ -f "$script" ] || { echo "no script $script"; failed=1; continue; }
       # Without a start the packaged game opens on its title screen, and the first E there begins a new story.
       begin=$(python3 -c 'import json,sys; print(json.load(open(sys.argv[1])).get("start", "story"))' "$script")
       args=("/Game/Maps/Romania?Start=$begin" "${common[@]}" "-AusterityPlay=$script" "-AusterityOut=$dir" "-abslog=$dir/unreal.log")
       # The opening is off in unattended runs unless it is asked for.
       [ "$name" = opening ] && args+=(-UiOpening -UiCard)
       seconds=$(python3 -c 'import json,sys; print(int(json.load(open(sys.argv[1])).get("limit", 900)) + 420)' "$script") ;;
  esac
  start=$SECONDS; code=0
  "${slot[@]}" python3 -c "$guard" "$seconds" "$binary" "${args[@]}" > "$dir/game.log" 2>&1 || code=$?
  # A packaged game always exits with 0, so ask the result.
  case $name in
    story:*) grep -q 'Playthrough PASSED' "$dir/unreal.log" 2>/dev/null || code=1 ;;
    *) grep -q '"passed": true' "$dir/result.json" 2>/dev/null || code=1 ;;
  esac
  if [ $code = 0 ]; then echo "$build" > "$dir/passed"; word=pass; else word=FAIL; failed=1; fi
  why=$(grep -hE 'Fatal error|Assertion failed|Playthrough: |FAILED' "$dir/log.txt" "$dir/unreal.log" 2>/dev/null | sed -E 's/^\[[^]]*\]\[[ 0-9]*\]//' | awk '!s[$0]++' | head -3 | cut -c1-200)
  printf '%-4s %-20s %4d s  exit %-3s %s\n' $word "$name" $((SECONDS - start)) $code "$([ $word = pass ] || echo "$why" | tr '\n' ' ')" | tee "$dir/line"
done

for f in "$out"/*/line; do [ -f "$f" ] && cat "$f"; done | sort > "$out/results.txt"
echo "[play] $(grep -c '^pass' "$out/results.txt") passed, $(grep -c '^FAIL' "$out/results.txt") failed, table in $out/results.txt"
exit $failed
