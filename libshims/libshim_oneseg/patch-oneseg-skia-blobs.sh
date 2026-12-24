#!/bin/bash
# Restore stock Skia for the oneseg/mmb blobs (data broadcast).
#
# The nine blobs below originally linked libskia.so; their DT_NEEDED
# was patched to the no-op stub libshim_oneseg_skia.so when Android 11
# dropped the shared libskia. The stock libskia_LRX21V.so is present
# in the vendor tree, so point them at it instead. The stub library
# still loads via TARGET_LD_SHIM_LIBS (BoardConfig.mk) for its
# interpositions (OmxWrap, AribConvert, CaptureConvert, PathRedirect,
# GraphicsJNI::getNativeCanvas canvas vtable patch); it no longer
# defines Sk* symbols, so it cannot shadow the real Skia.
#
# The shim is ALSO added as a direct DT_NEEDED of each blob: relying
# on LD_SHIM alone left SDtvService without the shim until a full
# build regenerated the linker config, which dropped the OmxWrap
# timestamp fix (fix23b) and froze live video (2026-12-24).
#
# libskia_LRX21V.so itself imports icu_58 symbols that no longer
# exist; its libicui18n.so/libicuuc.so DT_NEEDED entries are pointed
# at libshim_oneseg_icu58.so, which implements that surface.
#
# Idempotent. Usage from lineage-18.1 root:
#   device/samsung/hltedcm/libshims/libshim_oneseg/patch-oneseg-skia-blobs.sh
set -e
ROOT="$(pwd)"
VENDOR="$ROOT/vendor/samsung/hltedcm/proprietary"
PATCHELF="$(command -v patchelf || echo "$ROOT/prebuilts/build-tools/linux-x86/bin/patchelf")"

BLOBS="
oneseg/lib/libBMLJNI.so
oneseg/lib/libSDtvService.so
oneseg/lib/libSDtvStack.so
oneseg/lib/libbroadcastForOneSeg_jni.so
mmb/lib/libMmbStBmlMw.so
mmb/lib/libMmbStBmlMwPorting.so
mmb/lib/libMmbStCtlMwPorting.so
mmb/lib/libMmbMfMp4FwMw.so
mmb/lib/libmmbfcmp4mw_jni.so
"

for rel in $BLOBS; do
    f="$VENDOR/$rel"
    if readelf -d "$f" 2>/dev/null | grep -q "libshim_oneseg_skia.so" && ! readelf -d "$f" 2>/dev/null | grep -q "libskia_LRX21V.so"; then
        "$PATCHELF" --replace-needed libshim_oneseg_skia.so \
            libskia_LRX21V.so "$f"
        echo "patched: $rel"
    else
        echo "already patched: $rel"
    fi
    if ! readelf -d "$f" 2>/dev/null | grep -q "libshim_oneseg_skia.so"; then
        "$PATCHELF" --add-needed libshim_oneseg_skia.so "$f"
        echo "added shim DT_NEEDED: $rel"
    fi
done

SKIA="$VENDOR/mmb/lib/libskia_LRX21V.so"
for icu in libicui18n.so libicuuc.so; do
    if readelf -d "$SKIA" | grep -q "\[$icu\]"; then
        "$PATCHELF" --replace-needed "$icu" \
            libshim_oneseg_icu58.so "$SKIA"
        echo "patched: libskia_LRX21V.so ($icu)"
    else
        echo "already patched: libskia_LRX21V.so ($icu)"
    fi
done
