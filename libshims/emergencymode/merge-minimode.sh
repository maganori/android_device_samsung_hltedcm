#!/bin/bash
# Reproduce the merged minimode.jar (judgment 1-A, 2026-12-23):
# stock vendor minimode.jar dex + emergencymode-stub dex, merged
# with d8 into a single classes.dex. The merged jar replaces
# vendor/samsung/hltedcm/proprietary/mmb/framework/minimode.jar
# so the existing vendor `minimode` module installs it to
# /system/framework/minimode.jar unchanged.
#
# Verified 2026-12-23: method list identical to the proven
# on-device jar (md5 c077a1c4ed83375406a80cf0c852d3d0, 433
# methods); md5 differs because the d8 version/layout differs
# from the one used for the proven jar. The vendor tree carries
# the proven jar; regenerate with this script after stub changes
# and re-verify on device before committing the result.
#
# Usage (from lineage-18.1 root, after `m emergencymode-stub`):
#   device/samsung/hltedcm/libshims/emergencymode/merge-minimode.sh [out.jar]
set -e
ROOT="$(pwd)"
JAVA="$ROOT/prebuilts/jdk/jdk11/linux-x86/bin/java"
R8="$ROOT/prebuilts/r8/r8.jar"
STOCK="$ROOT/vendor/samsung/hltedcm/proprietary/mmb/framework/minimode.jar"
STUB="$ROOT/out/target/product/hltedcm/system/framework/emergencymode-stub.jar"
OUT="${1:-$ROOT/minimode-merged.jar}"
TMP="$(mktemp -d)"; trap 'rm -rf "$TMP"' EXIT
cd "$TMP"
unzip -o -q "$STOCK" classes.dex && mv classes.dex minimode.dex
unzip -o -q "$STUB" classes.dex && mv classes.dex stub.dex
"$JAVA" -cp "$R8" com.android.tools.r8.D8 --output "$OUT" minimode.dex stub.dex
echo "merged: $OUT"
md5sum "$OUT"
