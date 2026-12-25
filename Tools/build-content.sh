#!/bin/bash
# Rebuild every generated Unreal asset in Content/ from SourceArt/, Data/ and Tools/unreal/build_*.py.
# Usage: Tools/build-content.sh [area ...]     no arguments builds everything, in an order that works from nothing.
#        --changed skips an area whose script and inputs match the last successful build.
set -euo pipefail
cd "$(dirname "$0")/.."

changed=0; areas=()
for arg in "$@"; do
  case $arg in --changed) changed=1 ;; *) areas+=("$arg") ;; esac
done
if [ ${#areas[@]} -eq 0 ]; then
  # Streets, story and ui use materials of the world, and streets makes its distant cars from the vehicles.
  # Without those they leave parts out and still succeed. World and vehicles need no other area.
  for script in Tools/unreal/build_world.py Tools/unreal/build_vehicles.py Tools/unreal/build_*.py; do
    [ -e "$script" ] || continue
    area=${script##*/build_}; area=${area%.py}
    [[ " ${areas[*]-} " = *" $area "* ]] || areas+=("$area")
  done
fi

stamps=Saved/ContentStamps; logs=Saved/Logs/content
mkdir -p "$stamps" "$logs"

fingerprint() {
  # The area's script, the modules it imports, and the folders of SourceArt/ and Data/ that they name.
  # File names, sizes and times are enough to notice an edit, and take milliseconds on gigabytes of art.
  python3 - "$1" <<'PY'
import hashlib, os, re, sys
area, tools = sys.argv[1], 'Tools/unreal/'
todo, code = [tools + f'build_{area}.py', f'Tools/build-{area}.sh'], []
while todo:
    path = todo.pop()
    if path in code or not os.path.exists(path): continue
    code.append(path)
    todo += [tools + name + '.py' for name in re.findall(r'^\s*(?:from|import) (\w+)', open(path).read(), re.M)]
text = ''.join(open(path).read() for path in code if area in path)
own = [os.path.join(top, d) for top in ('SourceArt', 'Data') if os.path.isdir(top) for d in os.listdir(top) if d.lower() == area]
named = [d for d in {*own, *re.findall(r'(?:SourceArt|Data)/\w+', text)} if os.path.isdir(d)] or ['SourceArt', 'Data']
files = code + [os.path.join(d, f) for top in named for d, _, names in os.walk(top) for f in names]
print(hashlib.sha1('\n'.join(f'{f} {os.stat(f).st_size} {int(os.stat(f).st_mtime)}' for f in sorted(files)).encode()).hexdigest(), *sorted(named))
PY
}

failed=()
for area in ${areas[@]+"${areas[@]}"}; do
  script=Tools/unreal/build_$area.py
  [ -e "$script" ] || { echo "[content] no $script"; exit 1; }
  print=$(fingerprint "$area")
  if [ $changed = 1 ] && [ "$(cat "$stamps/$area" 2>/dev/null)" = "$print" ]; then
    echo "[content] $area is up to date"; continue
  fi
  echo "[content] building $area"
  log=$logs/$area.log; start=$SECONDS
  # An area may bring its own runner, for example because it needs the whole editor.
  if [ -x "Tools/build-$area.sh" ]; then run=("Tools/build-$area.sh"); else run=(Tools/ue py "$script"); fi
  # The engine can exit 0 after a Python exception, so read the log too.
  if "${run[@]}" > "$log" 2>&1 && ! grep -qE 'LogPython: Error|Traceback \(most recent call last\)' "$log"; then
    echo "$print" > "$stamps/$area"
    echo "[content] $area done in $((SECONDS - start)) s"
    # A part that was left out is not an error for the engine, so say it here.
    grep -oE 'no Blender, so .*|UI workshop: skipped, .*' "$log" | sed "s/^/[content] $area: /" || true
  else
    rm -f "$stamps/$area"; failed+=("$area")
    echo "[content] $area FAILED, see $log"
    grep -E 'LogPython: Error|Fatal error|Assertion failed|: Error: ' "$log" | grep -v 'LogInit: Display' | sed 's/^\[[^]]*\]\[[ 0-9]*\]//' | tail -12 || true
  fi
done

if [ ! -e Content/Maps/Romania.umap ]; then
  echo "[content] no area built the map, creating the fallback"
  Tools/ue py Tools/unreal/fallback_map.py > "$logs/fallback_map.log" 2>&1 || true
  [ -e Content/Maps/Romania.umap ] || { tail -40 "$logs/fallback_map.log"; echo "[content] the fallback map FAILED"; exit 1; }
fi

[ ${#failed[@]} -eq 0 ] || { echo "[content] failed: ${failed[*]}"; exit 1; }
echo "[content] ready: $(find Content -type f \( -name '*.uasset' -o -name '*.umap' \) | wc -l | tr -d ' ') assets, $(du -sh Content | cut -f1)"
