#!/bin/sh
# Build the Blood gameplay library into Source/ThirdParty/AusteritySim/lib.
#   Tools/build-sim.sh            build if anything changed
#   Tools/build-sim.sh --force    build even if nothing changed
#   Tools/build-sim.sh --symbols  build with source lines for lldb and Instruments. These hold the
#                                 path of the checkout, so the file differs from place to place
#   Tools/build-sim.sh --update   also rewrite austerity_sim.h from Sim/abi.blood and Sim/exports.blood
#   Tools/build-sim.sh --fetch    first download the pinned compiler into $BLOOD_HOME if it is missing
set -eu
cd "$(dirname "$0")/.."

version=0.0.22
compiler_sha=ebe937efe9b4639d2767c8978a81a69ca41f9a3b7ffab14624a953df24d551c4
archive=blood-$version-macos-arm64.tar.gz
archive_sha=c25990eff1787df0a1be04a66173f5f46c32d0c9c90766ec3b28a70d6f17d5c4
url=https://github.com/anomalyco/blood/releases/download/v$version/$archive
BLOOD_HOME=${BLOOD_HOME:-$HOME/pers/toolchains/blood/$version}
third=Source/ThirdParty/AusteritySim
header=$third/include/austerity_sim.h
lib=$third/lib

force= update= fetch= symbols=
for arg; do
  case $arg in
    --force) force=1 ;; --update) update=1 force=1 ;; --fetch) fetch=1 ;; --symbols) symbols=--symbols force=1 ;;
    *) echo "unknown option $arg" >&2; exit 2 ;;
  esac
done
sha() { shasum -a 256 "$1" | cut -d' ' -f1; }

if [ ! -x "$BLOOD_HOME/blood" ]; then
  if [ -z "$fetch" ]; then
    echo "Blood $version is not in $BLOOD_HOME. Set BLOOD_HOME or run Tools/build-sim.sh --fetch" >&2
    exit 1
  fi
  [ "$(uname -sm)" = "Darwin arm64" ] || { echo "The pinned compiler is for Apple Silicon" >&2; exit 1; }
  tmp=$(mktemp -d); trap 'rm -rf "$tmp"' EXIT
  curl -fL --retry 3 "$url" -o "$tmp/$archive"
  [ "$(sha "$tmp/$archive")" = "$archive_sha" ] || { echo "$archive has the wrong SHA-256" >&2; exit 1; }
  mkdir -p "$BLOOD_HOME"
  tar -xzf "$tmp/$archive" -C "$BLOOD_HOME"
fi

stamp=$( { cat Sim/*.blood Sim/header.py "$header" Tools/build-sim.sh 2>/dev/null; echo "$compiler_sha"; } | shasum -a 256 | cut -d' ' -f1)
if [ -z "$force" ] && [ -f "$lib/libausterity_sim.a" ] && [ "$(cat "$lib/stamp" 2>/dev/null)" = "$stamp" ]; then exit 0; fi

[ "$(sha "$BLOOD_HOME/blood")" = "$compiler_sha" ] || { echo "$BLOOD_HOME/blood is not the pinned $version build" >&2; exit 1; }
case "$("$BLOOD_HOME/blood" --version)" in
  "blood $version "*) ;;
  *) echo "Expected blood $version" >&2; exit 1 ;;
esac

# Never swap or download a compiler behind our back.
export BLOOD_TOOLCHAIN_AUTO=0 BLOOD_OFFLINE=1
[ -z "$update" ] || python3 Sim/header.py "$header" Sim/zero.blood
mkdir -p "$lib"
tmpdir=$(mktemp -d "$lib/build.XXXXXX"); trap 'rm -rf "$tmpdir" "${tmp:-}"' EXIT
(cd Sim && "$BLOOD_HOME/blood" build . --release $symbols --emit staticlib --rt-prefix aus_rt \
  --emit-header "../$tmpdir/generated.h" -o "../$tmpdir/libausterity_sim.a")
python3 Sim/header.py --check "$header" Sim/zero.blood "$tmpdir/generated.h"
mv -f "$tmpdir/libausterity_sim.a" "$lib/libausterity_sim.a"
{ cat Sim/*.blood Sim/header.py "$header" Tools/build-sim.sh; echo "$compiler_sha"; } | shasum -a 256 | cut -d' ' -f1 > "$lib/stamp"
echo "Built $lib/libausterity_sim.a"
