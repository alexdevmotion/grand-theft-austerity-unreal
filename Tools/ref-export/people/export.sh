#!/bin/sh
# Rebuild the cast from its CC0 source. See docs/provenance.md for the one-time studio setup.
# usage: Tools/ref-export/people/export.sh [ids...]
set -eu
here=$(cd "$(dirname "$0")" && pwd); root=$(cd "$here/../../.." && pwd)
studio=${PEOPLE_STUDIO:-$HOME/pers/toolchains/people-studio}
reference=${GTA_REFERENCE:-$HOME/pers/toolchains/gta-reference}
mkdir -p "$studio/src/scripts/people" "$studio/out" "$root/SourceArt/People"
cp "$reference/scripts/people/kit.ts" "$reference/scripts/people/atlas.ts" "$here"/*.ts "$studio/src/scripts/people/"
(cd "$studio/src" && npx tsx scripts/people/build.ts "$studio/out" "$@")
"$studio/venv/bin/python" "$here/textures.py" "$studio/out" "$root/SourceArt/People" "$@"
