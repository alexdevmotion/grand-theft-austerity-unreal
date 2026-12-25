#!/bin/sh
# Compile, check the data, then run the quick tests if the code they cover has changed. Every landing runs this.
#   Tools/smoke.sh --all    run the quick tests in any case
set -eu
cd "$(dirname "$0")/.."
[ -f Austerity.uproject ] || exit 0
if git grep -nE '^(<<<<<<<|>>>>>>>) '; then echo "Conflict markers are left in these files"; exit 1; fi
if [ -x Tools/build-sim.sh ]; then Tools/build-sim.sh; fi
python3 - <<'PY'
import json, pathlib, sys
bad = []
for file in [*pathlib.Path('Data').rglob('*.json'), *pathlib.Path('Tests').rglob('*.json')]:
    try: json.loads(file.read_text())
    except ValueError as error: bad.append(f'{file}: {error}')
if bad: sys.exit('\n'.join(bad))
PY
Tools/ue build AusterityEditor Development -quiet
# The editor takes half a minute to start and a landing holds everyone else up, so only pay when it can tell us something.
if [ "${1:-}" = --all ] || ! git diff --quiet main -- Source/Austerity Source/AusterityCore Sim 2>/dev/null; then
  log=Saved/Logs/smoke.log; mkdir -p Saved/Logs
  Tools/ue test Austerity.Core > "$log" 2>&1 || { grep -E 'Error:|Result=\{Fail' "$log" | head -20; echo "Quick tests failed, see $log"; exit 1; }
  passed=$(grep -c 'Result={Success}' "$log" || true)
  [ "$passed" -gt 0 ] || { echo "No quick test ran, see $log"; exit 1; }
  echo "$passed quick tests passed"
fi
