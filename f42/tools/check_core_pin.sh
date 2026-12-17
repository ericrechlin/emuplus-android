#!/bin/sh
# Report whether the Emu42+ core commit this app is built from is on the
# Windows repository's default branch. Read-only: it only queries GitHub.
# Usage: tools/check_core_pin.sh [OWNER/REPO]   (needs gh, authenticated; the repository of the Windows
# core can also be given in $EMU42PLUS_CORE_REPO)
set -eu
root=$(CDPATH='' cd -- "$(dirname -- "$0")/.." && pwd)
pin=$(sed -n 's/.*builds the Emu42+ core and face renderer from commit `\([0-9a-f]\{40\}\)`.*/\1/p' "$root/README.md")
[ -n "$pin" ] || { echo 'README.md names no core commit' >&2; exit 2; }
repo=${1:-${EMU42PLUS_CORE_REPO:-}}
[ -n "$repo" ] || { echo 'name the Windows core repository: tools/check_core_pin.sh OWNER/REPO, or set EMU42PLUS_CORE_REPO' >&2; exit 2; }
branch=$(gh api "repos/$repo" --jq .default_branch)
status=$(gh api "repos/$repo/compare/$pin...$branch" --jq '"\(.status) \(.ahead_by) \(.behind_by)"')
echo "core $pin vs $repo $branch: $status"
case "$status" in
    identical*|ahead*) echo 'OK: the pinned core is on the default branch.' ;;
    *) echo "NOT ON $branch: the pinned core exists only on another branch." >&2; exit 1 ;;
esac
