#!/usr/bin/env bash
#
# Builds the native layer with ndk-build and embeds the freshly built daemon
# into assets/ before assembling the APK.
#
# Why this exists: ndk-build writes the executable to app/build/..., but AGP
# only packages *.so files. The daemon has to be copied into assets/ by hand,
# and forgetting that step ships the previous (stale) daemon. This script makes
# the copy part of the build.
#
# Usage: ./build-native-assets.sh [debug|release]

set -euo pipefail
cd "$(dirname "$0")"

VARIANT="${1:-debug}"
case "$VARIANT" in
    debug)   SUFFIX="Debug" ;;
    release) SUFFIX="Release" ;;
    *) echo "usage: $0 [debug|release]" >&2; exit 2 ;;
esac

bash ./gradlew ":app:externalNativeBuild${SUFFIX}"

BIN="$(find app/build -type f -name 'sysmon' | head -n 1)"
if [ -z "${BIN}" ]; then
    echo "error: sysmon not produced by ndk-build" >&2
    exit 1
fi

cp -f "${BIN}" app/src/main/assets/sysmon
chmod 644 app/src/main/assets/sysmon
echo "daemon: ${BIN} -> app/src/main/assets/sysmon"

bash ./gradlew ":app:assemble${SUFFIX}"
echo "APK: app/build/outputs/apk/${VARIANT}/"
