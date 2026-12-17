#!/bin/sh
# Add the non-APK release assets to DIST and checksum everything in it:
# SOURCE-COMMIT, ROM-MANIFEST.txt, the source ZIP of HEAD, and SHA256SUMS.
# Usage: tools/release_assets.sh DIST   (run by tools/build-release.sh)
set -eu
cd "$(dirname "$0")/.."
dist=${1:?Pass the output directory}
if [ -n "$(git status --porcelain --untracked-files=no)" ]; then
    echo 'Commit or stash local changes first: the source ZIP is built from HEAD.' >&2
    exit 1
fi
version=$(python3 tools/version.py name)
mkdir -p "$dist"
git rev-parse HEAD > "$dist/SOURCE-COMMIT"
cp ROM-MANIFEST.txt "$dist/ROM-MANIFEST.txt"
git archive --format=zip --prefix="emu48plus-$version-source/" -o "$dist/emu48plus-$version-source.zip" HEAD
rm -f "$dist/SHA256SUMS"
(cd "$dist" && find . -maxdepth 1 -type f ! -name SHA256SUMS | sed 's|^\./||' | LC_ALL=C sort |
    xargs sha256sum > SHA256SUMS)
echo "Release assets for $version in $dist:"
cat "$dist/SHA256SUMS"
