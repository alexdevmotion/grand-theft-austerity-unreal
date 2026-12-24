#!/bin/bash
# Rebuild every generated Unreal asset in Content/ from SourceArt/, Data/ and Tools/unreal/build_*.py.
# Usage: Tools/build-content.sh [area ...]     no arguments builds everything, the world last.
#        --changed skips an area whose script and inputs match the last successful build.
set -euo pipefail
cd "$(dirname "$0")/.."

changed=0; areas=()
for arg in "$@"; do
  case $arg in --changed) changed=1 ;; *) areas+=("$arg") ;; esac
done
if [ ${#areas[@]} -eq 0 ]; then
  for script in Tools/unreal/build_*.py; do
    [ -e "$script" ] || continue
    area=${script##*/build_}; area=${area%.py}
    [ "$area" = world ] || areas+=("$area")
  done
  # The map places what the other areas import.
  [ -e Tools/unreal/build_world.py ] && areas+=(world)
fi

stamps=Saved/ContentStamps; logs=Saved/Logs/content
mkdir -p "$stamps" "$logs"

fingerprint() {
  # File names, sizes and times are enough to notice an edit, and take milliseconds on gigabytes of art.
  { stat -f '%N %z %m' Tools/unreal/*.py
    find SourceArt Data -type f -print0 2>/dev/null | sort -z | xargs -0 stat -f '%N %z %m'
  } | shasum | cut -d' ' -f1
}

failed=()
for area in ${areas[@]+"${areas[@]}"}; do
  script=Tools/unreal/build_$area.py
  [ -e "$script" ] || { echo "[content] no $script"; exit 1; }
  print=$(fingerprint)
  if [ $changed = 1 ] && [ "$(cat "$stamps/$area" 2>/dev/null)" = "$print" ]; then
    echo "[content] $area is up to date"; continue
  fi
  echo "[content] building $area"
  log=$logs/$area.log; start=$SECONDS
  # Most scripts run in the commandlet. One that edits levels says in its header that it needs the editor itself.
  if sed -n 1,12p "$script" | grep -q 'ue run -ExecutePythonScript'; then
    run=(Tools/ue run -ExecutePythonScript="$PWD/$script" -unattended -nullrhi -nosplash -NoSound -stdout -FullStdOutLogOutput)
  else run=(Tools/ue py "$script"); fi
  # The engine can exit 0 after a Python exception, so read the log too.
  if "${run[@]}" > "$log" 2>&1 && ! grep -qE 'LogPython: Error|Traceback \(most recent call last\)' "$log"; then
    echo "$print" > "$stamps/$area"
    echo "[content] $area done in $((SECONDS - start)) s"
  else
    rm -f "$stamps/$area"; failed+=("$area")
    echo "[content] $area FAILED, see $log"
    grep -E 'LogPython: Error|Fatal error|Assertion failed' "$log" | head -20 || true
  fi
done

if [ ! -e Content/Maps/Romania.umap ]; then
  echo "[content] no area built the map, creating the fallback"
  Tools/ue py Tools/unreal/fallback_map.py > "$logs/fallback_map.log" 2>&1 || true
  [ -e Content/Maps/Romania.umap ] || { tail -40 "$logs/fallback_map.log"; echo "[content] the fallback map FAILED"; exit 1; }
fi

[ ${#failed[@]} -eq 0 ] || { echo "[content] failed: ${failed[*]}"; exit 1; }
echo "[content] ready: $(find Content -type f \( -name '*.uasset' -o -name '*.umap' \) | wc -l | tr -d ' ') assets, $(du -sh Content | cut -f1)"
