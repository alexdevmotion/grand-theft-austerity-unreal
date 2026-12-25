#!/bin/bash
# Pack the large files of this commit for a release: Packages/art-<key>/art.tar. Attach it to a release with the tag art-<key>.
set -euo pipefail
cd "$(dirname "$0")/.."
key=$(Tools/get-art.sh --key); out=$PWD/Packages/art-$key; mkdir -p "$out"
store=$(git lfs env | sed -n 's/^LocalMediaDir=//p')
git lfs ls-files -l | cut -d' ' -f1 | sort -u | sed -E 's|^(..)(..)|\1/\2/\1\2|' > "$out/list"
tar -cf "$out/art.tar" -C "$store" -T "$out/list"; rm "$out/list"
size=$(stat -f %z "$out/art.tar")
[ "$size" -lt 2147483648 ] || { echo "$size bytes: a release file must stay under 2 GiB"; exit 1; }
echo "$out/art.tar"
