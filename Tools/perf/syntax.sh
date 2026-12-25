#!/bin/bash
# Check one C++ file in seconds without waiting for an engine slot. Needs one earlier build of the file.
# Usage: Tools/perf/syntax.sh Source/Austerity/Private/AusterityHarness.cpp
set -euo pipefail
cd "$(dirname "$0")/../.."
rsp=$(find Intermediate/Build/Mac -name "$(basename "$1").o.rsp" -print0 | xargs -0 ls -t 2>/dev/null | head -1)
[ -n "$rsp" ] || { echo "no response file for $1, build it once first"; exit 1; }
cd "${UE_ROOT:-/Users/Shared/Epic Games/UE_5.9}/Engine/Source"
xcrun clang++ @"$OLDPWD/$rsp" -fsyntax-only -Wno-unused-command-line-argument -o /dev/null
