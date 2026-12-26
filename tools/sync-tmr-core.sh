#!/usr/bin/env bash
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"
BASE=6ab955cecf1ac36709c8307cc3d393f103472899
REF=refs/remotes/upstream/tmr-v3
LOCK=.tmr-upstream
fail() { echo "ERROR: $*" >&2; exit 1; }
clean() { [[ -z "$(git status --porcelain)" ]] || fail "Working tree must be clean"; }
fetch_upstream() {
  git fetch upstream "+refs/heads/feature/multiplatform-uvk6-v3:$REF"
}
same_core() {
  [[ "$(git rev-parse "$1:triple")" == "$(git rev-parse "$2:triple")" ]]
}
verify() {
  sh triple/host-test.sh
  local d
  d=$(mktemp -d)
  (
    trap 'rm -rf "$d"' EXIT
    cc -std=c11 -Wall -Wextra -Werror platforms/radtel-tr880g/navigation.c platforms/radtel-tr880g/survival.c platforms/radtel-tr880g/nav_test.c -lm -o "$d/nav-test"
    "$d/nav-test"
    python3 platforms/radtel-tr880g/ui-layout.py
    python3 platforms/radtel-tr880g/build.py
    python3 platforms/radtel-tr880g/diagnostics/build_target.py
  )
}
case "${1:-sync}" in
  init)
    clean
    [[ ! -e "$LOCK" ]] || fail "Already initialized"
    [[ "$(git branch --show-current)" == develop ]] || fail "Initialize on develop"
    fetch_upstream
    git merge-base --is-ancestor "$BASE" "$REF" || fail "Unexpected upstream history"
    git merge-base --is-ancestor "$BASE" HEAD || fail "Fork must preserve original history"
    same_core "$BASE" HEAD || fail "Initial triple/ must match baseline"
    git subtree split --prefix=triple --rejoin HEAD
    same_core "$BASE" HEAD || fail "Initial subtree mismatch"
    printf '%s\n' "$BASE" > "$LOCK"
    git add "$LOCK"
    git commit -m "Track initial TMR core source revision"
    ;;
  sync)
    clean
    [[ "$(git branch --show-current)" == develop ]] || fail "Start synchronization from develop"
    [[ -f "$LOCK" ]] || fail "Run init first"
    old=$(cat "$LOCK")
    [[ "$old" =~ ^[0-9a-f]{40}$ ]] || fail "Invalid source revision"
    fetch_upstream
    new=$(git rev-parse "$REF")
    git merge-base --is-ancestor "$old" "$new" || fail "Upstream history rewritten; manual review required"
    same_core "$old" HEAD || fail "Local core differs from imported upstream; resolve in source project first"
    [[ "$old" != "$new" ]] || { echo "Already synchronized"; exit 0; }
    echo "Upstream commits:"
    git log --oneline "$old..$new"
    echo "Changes outside triple/ (NOT imported; review dependencies):"
    git diff --name-status "$old" "$new" -- . ':(exclude)triple'
    split=$(git subtree split --prefix=triple "$new")
    before=$(git rev-parse HEAD)
    git switch -c "sync/tmr-${new:0:12}"
    git subtree merge --prefix=triple "$split"
    same_core "$new" HEAD || fail "Imported core differs from upstream"
    git diff --quiet "$before" HEAD -- . ':(exclude)triple' || fail "Unexpected change outside triple/"
    printf '%s\n' "$new" > "$LOCK"
    git add "$LOCK"
    git commit -m "Record TMR upstream $new"
    git diff --stat "$before" HEAD
    verify
    echo "Local checks passed. Review external dependencies, run full CI, then merge PR into develop. No push or release performed."
    ;;
  verify)
    verify
    ;;
  *) fail "Usage: bash tools/sync-tmr-core.sh [init|sync|verify]" ;;
esac
