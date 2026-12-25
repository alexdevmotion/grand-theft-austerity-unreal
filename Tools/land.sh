#!/bin/sh
# Check a branch and queue it for the next train. The lead merges every queued branch, builds once and moves main.
#   Tools/land.sh "Subject"            commit if needed, check, queue
#   Tools/land.sh --direct "Subject"   rebase, build, smoke-test and move main yourself, one landing at a time
set -eu
cd "$(dirname "$0")/.."
direct=; if [ "${1:-}" = --direct ]; then direct=1; shift; fi
subject=${1:-}
lock="$HOME/.cache/austerity-locks/land"; mkdir -p "$(dirname "$lock")"
branch=$(git rev-parse --abbrev-ref HEAD)
[ "$branch" != main ] || { echo "Land from your own branch"; exit 1; }
if [ -n "$(git status --porcelain)" ]; then
  [ -n "$subject" ] || { echo 'Uncommitted changes. Pass a commit subject.'; exit 1; }
  # The editor writes generated settings here. Keep only deliberate edits.
  if git diff -- Config | grep -qE '^\+.*(SecurityToken|AndroidFileServer)'; then
    echo "Config contains an editor-generated token. Remove that section and land again."; exit 1
  fi
  git add -A
  git commit -q -m "$subject" -m "Co-Authored-By: Claude Code <noreply@anthropic.com>"
fi
if git diff main... -- . ':!Tools/land.sh' | grep -qE '^\+.*(SecurityToken|BEGIN [A-Z ]*PRIVATE KEY|gh[opsu]_[A-Za-z0-9]{20}|/Users/[a-z])'; then
  echo "This branch adds a token, a key or an absolute home path:"
  git diff main... -- . ':!Tools/land.sh' | grep -nE '^\+.*(SecurityToken|BEGIN [A-Z ]*PRIVATE KEY|gh[opsu]_[A-Za-z0-9]{20}|/Users/[a-z])' | cut -c1-160 | head
  exit 1
fi
if [ -z "$direct" ]; then
  git merge-base --is-ancestor main HEAD || git merge -q --no-edit main || { git merge --abort; echo "Conflict with main: run 'git merge main', resolve, then queue again"; exit 1; }
  git update-ref "refs/queue/$branch" HEAD
  echo "Queued $(git rev-parse --short HEAD) from $branch for the next train. Keep working, nothing to wait for."
  exit 0
fi
until mkdir "$lock" 2>/dev/null; do
  owner=$(cat "$lock/pid" 2>/dev/null || true)
  if [ -n "$owner" ] && ! kill -0 "$owner" 2>/dev/null; then rm -rf "$lock"; continue; fi
  sleep 3
done
echo $$ > "$lock/pid"
trap 'rm -rf "$lock"' EXIT INT TERM
git rebase main || { git rebase --abort; echo "Rebase conflict: run 'git rebase main', resolve, then land again"; exit 1; }
if git diff main... -- . ':!Tools/land.sh' | grep -qE '^\+.*(SecurityToken|BEGIN [A-Z ]*PRIVATE KEY|gh[opsu]_[A-Za-z0-9]{20}|/Users/[a-z])'; then
  echo "This branch adds a token, a key or an absolute home path:"
  git diff main... -- . ':!Tools/land.sh' | grep -nE '^\+.*(SecurityToken|BEGIN [A-Z ]*PRIVATE KEY|gh[opsu]_[A-Za-z0-9]{20}|/Users/[a-z])' | cut -c1-160 | head
  exit 1
fi
AUSTERITY_LANDING=1 Tools/smoke.sh
main=$(git worktree list --porcelain | sed -n '1s/^worktree //p')
git -C "$main" checkout -q -- Config
git -C "$main" merge --ff-only "$branch"
echo "Landed $(git rev-parse --short HEAD) on main"
