#!/bin/sh
# Clone built binaries and generated content from the main checkout (APFS copy-on-write).
set -eu
cd "$(dirname "$0")/.."
main=$(git worktree list --porcelain | sed -n '1s/^worktree //p')
[ "$main" != "$PWD" ] || { echo "This is the main checkout"; exit 0; }
for dir in Binaries Intermediate Content DerivedDataCache Source/ThirdParty/AusteritySim/lib; do
  [ -d "$main/$dir" ] || continue
  rm -rf "$dir"; mkdir -p "$(dirname "$dir")"; cp -cR "$main/$dir" "$dir"
done
echo "Warmed from $main"
