#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
python3 tools/skin_catalog.py --check
python3 tools/version.py --check
# Release APKs are always built from scratch, never from the build cache.
./gradlew --no-build-cache :app:packageRelease :photofaces:packageRelease
python3 tools/package_apks.py "${1:-dist}" ${2:+"$2"}
tools/release_assets.sh "${1:-dist}"
