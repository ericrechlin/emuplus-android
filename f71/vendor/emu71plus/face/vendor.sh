#!/bin/sh
# Bootstrap the exporter from the same Nonpareil commit as its inputs.
set -eu
root=$(CDPATH='' cd -- "$(dirname -- "$0")/.." && pwd)
case "$#:${1-}" in
    1:--check) mode=check; rev=$(cat "$root/face/nonpareil-revision") ;;
    2:--update) mode=update; rev=$2 ;;
    *) echo 'usage: face/vendor.sh --check | --update REV' >&2; exit 2 ;;
esac
case "$rev" in ''|-*) echo 'expected a Nonpareil revision' >&2; exit 2 ;; esac

tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
repo=${NONPAREIL_DIR:-"$root/../nonpareil-native"}
if [ ! -d "$repo" ] && [ -n "${NONPAREIL_REMOTE:-}" ]; then
    repo=$tmp/source
    git init -q --bare "$repo"
    git -C "$repo" remote add origin "$NONPAREIL_REMOTE"
    git -C "$repo" fetch -q --no-tags --depth=1 --filter=blob:none origin "$rev"
    rev=FETCH_HEAD
fi
if [ ! -d "$repo" ]; then
    echo "Set NONPAREIL_DIR to a local checkout or NONPAREIL_REMOTE to a clone URL." >&2
    exit 2
fi
sha=$(git -C "$repo" rev-parse --verify --end-of-options "$rev^{commit}")
git -C "$repo" show "$sha:tools/face-sync" > "$tmp/face-sync"
python3 "$tmp/face-sync" "$mode" emu "$root" "$repo" "$sha"
