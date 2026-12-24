#!/bin/bash
# Patch merged minimode.jar: (1) WindowManager.LayoutParams.packageName
# was com.sec.android.app.minimode.res, whose uid differs from the mtv
# process uid, so AppOps rejects the overlay window; use the mtv package.
# (2) SubscriptionManager.getSubId(I)[J was
# removed after Android 5; Android 11 has getSubId(I)[I. Rewrite the
# single call site in MiniModeService.initTelephonyEventListener
# (aget-wide -> aget + int-to-long). Idempotent: exits if already
# patched. Usage from lineage-18.1 root:
#   device/samsung/hltedcm/libshims/emergencymode/patch-minimode-getsubid.sh [jar]
set -e
ROOT="$(pwd)"
JAVA="$ROOT/prebuilts/jdk/jdk11/linux-x86/bin/java"
SMALI="$ROOT/prebuilts/extract-tools/common/smali"
JAR="${1:-$ROOT/vendor/samsung/hltedcm/proprietary/mmb/framework/minimode.jar}"
TMP="$(mktemp -d)"; trap 'rm -rf "$TMP"' EXIT
cd "$TMP"
unzip -o -q "$JAR" classes.dex
"$JAVA" -jar "$SMALI/baksmali.jar" d classes.dex -o smali
F=smali/com/sec/android/app/minimode/MiniModeService.smali
if grep -q "getSubId(I)\[I" "$F"; then echo "already patched"; exit 0; fi
python3 - "$F" <<PYEOF
import pathlib,sys
p=pathlib.Path(sys.argv[1]); s=p.read_text()
s=s.replace("const-string v4, "com.sec.android.app.minimode.res"",
            "const-string v4, "com.samsung.sec.mtv"")
assert "getSubId(I)[J" in s or "getSubId(I)[I" in s
s=s.replace("Landroid/telephony/SubscriptionManager;->getSubId(I)[J",
            "Landroid/telephony/SubscriptionManager;->getSubId(I)[I")
s=s.replace(".local v4, \"subIdtemp\":[J", ".local v4, \"subIdtemp\":[I")
s=s.replace("    aget-wide v2, v4, v5\n",
            "    aget v2, v4, v5\n\n    int-to-long v2, v2\n")
p.write_text(s)
PYEOF
"$JAVA" -jar "$SMALI/smali.jar" a smali -o classes-patched.dex && mkdir -p out && mv classes-patched.dex out/classes.dex
cd out && zip -q -X "$TMP/minimode-patched.jar" classes.dex
cp "$TMP/minimode-patched.jar" "$JAR"
echo "patched: $JAR"; md5sum "$JAR"
