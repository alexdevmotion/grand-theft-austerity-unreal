#!/bin/sh
# Rebase, build, smoke-test and fast-forward main. One landing at a time.
set -eu
cd "$(dirname "$0")/.."
subject=${1:-}
lock="$HOME/.cache/austerity-locks/land"; mkdir -p "$(dirname "$lock")"
branch=$(git rev-parse --abbrev-ref HEAD)
[ "$branch" != main ] || { echo "Land from your own branch"; exit 1; }
if [ -n "$(git status --porcelain)" ]; then
  [ -n "$subject" ] || { echo 'Uncommitted changes. Pass a commit subject.'; exit 1; }
  git add -A
  git commit -q -m "$subject" -m "Co-Authored-By: Claude Code <noreply@anthropic.com>"
fi
until mkdir "$lock" 2>/dev/null; do
  owner=$(cat "$lock/pid" 2>/dev/null || true)
  if [ -n "$owner" ] && ! kill -0 "$owner" 2>/dev/null; then rm -rf "$lock"; continue; fi
  sleep 3
done
echo $$ > "$lock/pid"
trap 'rm -rf "$lock"' EXIT INT TERM
git rebase main || { git rebase --abort; echo "Rebase conflict: run 'git rebase main', resolve, then land again"; exit 1; }
Tools/smoke.sh
main=$(git worktree list --porcelain | sed -n '1s/^worktree //p')
git -C "$main" merge --ff-only "$branch"
echo "Landed $(git rev-parse --short HEAD) on main"
