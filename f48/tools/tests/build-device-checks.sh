#!/bin/sh
# Pass --compile-only to check the runner without a signing key.
set -eu
cd "$(dirname "$0")"
bt="$ANDROID_HOME/build-tools/35.0.0"
platform="$ANDROID_HOME/platforms/android-35/android.jar"
out=${1:?Pass an output APK path}
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
mkdir "$tmp/classes" "$tmp/dex"
javac --release 8 -classpath "$platform" -d "$tmp/classes" DeviceChecks.java
[ "$out" = --compile-only ] && exit 0
(cd "$tmp/classes" && jar cf "$tmp/classes.jar" .)
"$bt/d8" --min-api 23 --lib "$platform" --output "$tmp/dex" "$tmp/classes.jar"
"$bt/aapt" package -f -M AndroidManifest.xml -I "$platform" -F "$tmp/test.apk"
(cd "$tmp/dex" && zip -q "$tmp/test.apk" classes.dex)
"$bt/zipalign" -f 4 "$tmp/test.apk" "$tmp/aligned.apk"
"$bt/apksigner" sign --ks "$HPPLUS_KEYSTORE" --ks-key-alias hpplus --ks-pass env:HPPLUS_PASSWORD \
    --key-pass env:HPPLUS_PASSWORD --v4-signing-enabled false --out "$out" "$tmp/aligned.apk"
