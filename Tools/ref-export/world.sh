#!/bin/sh
# Export the original's world: data first, then geometry. Pass "data" or "scene" for one half.
set -eu
cd "$(dirname "$0")/world"
run="node --disable-warning=ExperimentalWarning --experimental-transform-types"
if [ "${1:-data}" != scene ]; then
  $run anchors.mjs
  $run roads.mjs
  node scene.mjs data
fi
if [ "${1:-scene}" != data ]; then
  node textures.mjs
  node scene.mjs all
  $run terrain.mjs
  $run mountains.mjs
  $run kit.mjs
  node cover.mjs
  $run clutter.mjs
  $run dress.mjs
  node pack.mjs
fi
