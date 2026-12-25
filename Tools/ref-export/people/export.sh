#!/bin/sh
# Rebuild the cast and its moves from their CC0 and permissively licensed sources. docs/provenance.md has the one-time
# studio setup.
# usage: Tools/ref-export/people/export.sh [ids...]     (--moves bakes Data/people/moves.bin instead)
set -eu
here=$(cd "$(dirname "$0")" && pwd); root=$(cd "$here/../../.." && pwd)
studio=${PEOPLE_STUDIO:-$HOME/pers/toolchains/people-studio}
reference=${GTA_REFERENCE:-$HOME/pers/toolchains/gta-reference}
python="$studio/venv/bin/python"
art="$root/SourceArt/People"
mkdir -p "$studio/src/scripts/people" "$studio/out" "$art"
cp "$reference/scripts/people/kit.ts" "$reference/scripts/people/atlas.ts" "$here"/*.ts "$studio/src/scripts/people/"
if [ "${1:-}" = --moves ]; then
  cd "$studio/src" && exec npx tsx scripts/people/clips.ts "$root/Data/people/moves.bin"
fi
(cd "$studio/src" && npx tsx scripts/people/build.ts "$studio/out" "$@")
[ $# -gt 0 ] || set -- $(cd "$studio/out" && ls ./*.raw.glb | sed 's|./||; s|.raw.glb||')
"$python" "$here/textures.py" "$studio/out" "$art" "$@"
for id in "$@"; do
  blender -b --python-exit-code 1 --python "$root/Tools/blender/people/finish.py" -- "$studio/out" "$art" "$id" | grep -E "FINISHED|Error|line [0-9]+"
done
"$python" "$here/textures.py" "$studio/out" "$art" --mask "$@"
for id in "$@"; do
  case " vera doru anton ana ema commuter worker tata veta mioara militian " in *" $id "*)
    blender -b --python-exit-code 1 --python "$root/Tools/blender/people/crowd.py" -- "$studio/out" "$art" "$id" | grep -E "CROWD|Error|line [0-9]+" ;;
  esac
done
(cd "$reference" && npx tsx "$here/props.mts" "$reference" "$art/Props")
(cd "$reference" && npx tsx "$here/balconies.mts" "$reference" "$root/Data/people/balconies.json")
"$python" "$here/cast.py" "$studio/out" "$root/Data/people/cast.json"
