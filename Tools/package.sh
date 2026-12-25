#!/bin/bash
# Package a native arm64 Mac app, check what is inside it, launch it and fail on anything missing.
#
#   Tools/package.sh                 build, cook, stage, sign to run locally, verify, launch
#     --clean                        regenerate all content and cook from nothing (default: only what changed).
#                                    With --no-content it only cooks from nothing
#     --partial                      package even when an area's content fails, and still end with an error
#     --no-editor                    cook with the editor modules that are already built
#     --no-content                   cook the content that is already in Content/
#     --alone                        cook with the whole machine to itself instead of one slot
# COOK_WORKERS=6 sets how many shader compilers run. Each takes up to 1 GB.
#     --shipping                     Shipping instead of Development
#     --out DIR                      where the app goes (default Packages/)
#     --no-launch                    skip the launch test
#     --verify APP                   only check and launch an app that is already packaged
set -euo pipefail
cd "$(dirname "$0")/.."
root=$PWD
UE_ROOT=${UE_ROOT:-/Users/Shared/Epic Games/UE_5.9}

clean=0; partial=0; content=1; editor=1; alone=; broken=; config=Development; out=$root/Packages; launch=1; verify=
while [ $# -gt 0 ]; do
  case $1 in
    --clean) clean=1 ;;
    --partial) partial=1 ;;
    --no-content) content=0 ;;
    --no-editor) editor=0 ;;
    --alone) alone=--heavy ;;
    --shipping) config=Shipping ;;
    --out) out=$2; shift ;;
    --no-launch) launch=0 ;;
    --verify) verify=$2; shift ;;
    *) echo "unknown option $1"; exit 2 ;;
  esac
  shift
done

logs=$root/Saved/Logs/package; mkdir -p "$logs"
fail() { echo "[package] FAILED: $*" >&2; exit 1; }
errors() { sed $'s/\x1b\\[[0-9;]*m//g' "$1" | grep -E "$2" | sort -u | head -30 || true; }
step() { echo "[package] $(date +%H:%M:%S) $*"; }

if [ -z "$verify" ]; then
  # A pointer is a small text file in place of the real one. The game would start and, for example, nobody would move.
  git lfs checkout Data > /dev/null 2>&1 || true
  pointers=$(git lfs ls-files 2>/dev/null | awk '$2 == "-" && $3 ~ /^Data\// {print $3}')
  [ -z "$pointers" ] || fail "still Git LFS pointers, run Tools/get-art.sh: $pointers"
  if [ -x Tools/build-sim.sh ]; then step "Blood library"; Tools/build-sim.sh > "$logs/sim.log" 2>&1 || { tail -30 "$logs/sim.log"; fail "Tools/build-sim.sh"; }; fi
  if [ $editor = 1 ]; then
    # The editor cooks, so its modules must match the source.
    step "editor modules"
    Tools/ue build AusterityEditor Development > "$logs/editor.log" 2>&1 || { errors "$logs/editor.log" 'error:|Error:|will cause problems|will not be staged'; fail "editor build, see $logs/editor.log"; }
  fi
  if [ $content = 1 ]; then
    step "content"
    only=(--changed); [ $clean = 1 ] && only=()
    Tools/build-content.sh ${only[@]+"${only[@]}"} || { broken=content; [ $partial = 1 ] || fail content; }
  fi
  [ -e Content/Maps/Romania.umap ] || fail "no map, run Tools/build-content.sh"
  # The code finds some assets by name, and nothing complains when one was never built: the mirrors were only dark.
  absent=$(python3 Tools/named-assets.py) || fail "the code names assets that are not in Content/, run Tools/build-content.sh: $absent"

  step "compile $config"
  Tools/ue build Austerity $config > "$logs/game.log" 2>&1 || { errors "$logs/game.log" 'error:|Error:|Undefined symbols|referenced from|will cause problems|will not be staged'; fail "game build, see $logs/game.log"; }
  step "cook, stage and sign"
  iterate=(-iterate); [ $clean = 1 ] && iterate=(-clean)
  idle=$(( $(sysctl -n hw.ncpu) - ${COOK_WORKERS:-6} )); [ $idle -gt 0 ] || idle=1
  mkdir -p "$out"
  Tools/ue $alone exec "$UE_ROOT/Engine/Build/BatchFiles/RunUAT.sh" BuildCookRun -project="$root/Austerity.uproject" -platform=Mac \
    -clientconfig=$config -nop4 -utf8output -unattended -skipbuild -cook -stage -pak -iostore -package -archive -archivedirectory="$out" \
    -AdditionalCookerOptions="-ini:Engine:[DevOptions.Shaders]:ShaderCompilerCoreCountThreshold=999,[DevOptions.Shaders]:NumUnusedShaderCompilingThreads=$idle" \
    "${iterate[@]}" > "$logs/uat.log" 2>&1 || {
      errors "$logs/uat.log" 'Error:|error:|BUILD FAILED|ERROR:'; fail "BuildCookRun, see $logs/uat.log"; }
  # Staging makes the build tool rewrite the include lists of the shared headers in another way, and the next compile would start from nothing. Put them back.
  find Intermediate/Build/Mac -name '*.gch.rsp' -newer "$logs/game.log" | while read -r list; do
    if [ -f "$list.old" ] && [ -f "${list%.rsp}" ]; then cp "$list.old" "$list"; touch -r "${list%.rsp}" "$list"; fi
  done
  # A cook can succeed while saying that something is missing.
  grep -E 'LogCook: (Error|Warning)|LogMaterial: .*(Failed to compile|error)|LogLinker: Warning.*(Failed|Can.t find)|LogInit: Error' "$logs/uat.log" | sort -u > "$logs/cook-problems.txt" || true
  [ -s "$logs/cook-problems.txt" ] && { echo "[package] cook warnings ($(wc -l < "$logs/cook-problems.txt" | tr -d ' ')), first 10:"; head -10 "$logs/cook-problems.txt"; }
  app=$(find "$out" -maxdepth 3 -name '*.app' -type d -newer "$logs/game.log" | head -1)
  [ -n "$app" ] || app=$(find "$out" -maxdepth 3 -name '*.app' -type d | head -1)
else
  app=$verify
fi
[ -d "$app" ] || fail "no app in ${verify:-$out}"
app=$(cd "$app" && pwd)

step "check $app"
name=$(defaults read "$app/Contents/Info" CFBundleExecutable)
binary=$app/Contents/MacOS/$name
[ "$(lipo -archs "$binary")" = arm64 ] || fail "$binary is not arm64 only: $(lipo -archs "$binary")"
codesign --verify --deep --strict "$app" 2> "$logs/codesign.txt" || { cat "$logs/codesign.txt"; fail "signature"; }
if [ -f Source/ThirdParty/AusteritySim/include/austerity_sim.h ]; then
  # Shipping strips symbols, so ask the game itself there (the launch test does).
  [ $config = Shipping ] || [ "$(nm "$binary" 2>/dev/null | grep -cE ' T _aus_abi_version')" = 1 ] || fail "the Blood library is not linked into $name"
fi
stage=$app/Contents/UE
[ -d "$stage" ] || fail "no staged content in $app"
# Native shader libraries crash 5.9 at start, and an incremental cook leaves old ones behind. See docs/building.md.
[ -z "$(find "$stage" -name '*.metallib')" ] || fail "native shader libraries in the app, cook again with --clean"
paks=$(find "$stage" -name '*.pak' -o -name '*.utoc' | wc -l | tr -d ' ')
[ "$paks" -gt 0 ] || fail "no pak or IoStore container"
: > "$logs/pak-list.txt"
find "$stage" -name '*.pak' -o -name '*.utoc' | while read -r pak; do
  "$UE_ROOT/Engine/Binaries/Mac/UnrealPak" "$pak" -List >> "$logs/pak-list.txt" 2>&1 || true
done
missing=0
while read -r file; do
  grep -qF "$file\"" "$logs/pak-list.txt" || [ -e "$stage/Austerity/$file" ] || { echo "[package] not staged: $file"; missing=$((missing + 1)); }
done < <(find Data -type f ! -name '.*')
[ $missing = 0 ] || fail "$missing files from Data/ are missing from the package"
absent=$(python3 Tools/named-assets.py "$logs/pak-list.txt") || fail "the code names assets that the cook left out: $absent"
step "contents are complete: arm64, signed, $(find Data -type f ! -name '.*' | wc -l | tr -d ' ') data files, $(du -sh "$app" | cut -f1)"

if [ $launch = 1 ]; then Tools/perf/launch-check.sh "$app" || fail "launch"; fi
[ -z "$broken" ] || fail "$app runs, but some $broken did not build"
step "ready: $app"
