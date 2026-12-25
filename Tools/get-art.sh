#!/bin/bash
# Fetch the large files of this commit: from the release archive if it has them, the rest from Git LFS.
#   ART_URL=<folder or .tar>   take the archive from somewhere else, on disk or on the web
#   ART_URL=lfs               use only Git LFS
set -euo pipefail
cd "$(dirname "$0")/.."
git lfs install --local --skip-smudge > /dev/null
store=$(git lfs env | sed -n 's/^LocalMediaDir=//p')
absent() { git lfs ls-files -l | cut -d' ' -f1 | sort -u | while read -r id; do [ -f "$store/${id:0:2}/${id:2:2}/$id" ] || echo "$id"; done; }
key() { git lfs ls-files -l | cut -d' ' -f1 | sort -u | shasum | cut -c1-12; }
[ "${1:-}" = --key ] && { key; exit 0; }

need=$(absent | wc -l | tr -d ' ')
if [ "$need" != 0 ] && [ "${ART_URL:-}" != lfs ]; then
  url=${ART_URL:-https://github.com/alexdevmotion/grand-theft-austerity-unreal/releases/download/art-$(key)}
  case $url in *.tar) ;; *) url=$url/art.tar ;; esac
  [ -f "$url" ] && url="file://$(cd "$(dirname "$url")" && pwd)/${url##*/}"
  echo "$need large files are missing, looking at $url"
  mkdir -p "$store"
  # Every file is named after its SHA-256, which is checked below.
  if curl -fL --retry 3 --progress-bar "$url" -o "$store/../art.tar.part"; then tar -xf "$store/../art.tar.part" -C "$store"
  else echo "No archive for this commit."; fi
  rm -f "$store/../art.tar.part"
  bad=0
  while read -r id; do
    f=$store/${id:0:2}/${id:2:2}/$id
    [ ! -f "$f" ] || [ "$(shasum -a 256 "$f" | cut -d' ' -f1)" = "$id" ] || { echo "damaged: $id"; rm -f "$f"; bad=$((bad + 1)); }
  done < <(git lfs ls-files -l | cut -d' ' -f1 | sort -u)
  need=$(absent | wc -l | tr -d ' ')
fi
if [ "$need" != 0 ]; then
  echo "Fetching $need large files with Git LFS"
  git -c lfs.fetchexclude= lfs fetch
fi
git -c lfs.fetchexclude= lfs checkout > /dev/null
pointers=$(git lfs ls-files | awk '$2 == "-"' | wc -l | tr -d ' ')
[ "$pointers" = 0 ] || { echo "$pointers files are still LFS pointers"; exit 1; }
echo "All $(git lfs ls-files | wc -l | tr -d ' ') large files are here."
