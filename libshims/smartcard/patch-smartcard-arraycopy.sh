#!/bin/bash
# Patch SmartcardService.apk: the stock apk calls the libcore-private
# System.arraycopy(byte[],int,byte[],int,int) overload directly (18 call
# sites). On Android 11 that is a private method, so the call fails the
# Java access check with IllegalAccessError during AccessControl init
# (CommandApdu.clone) and the :remote process crash-loops. A hiddenapi
# whitelist cannot permit private access. Rewrite every call site to
# the public System.arraycopy(Object,int,Object,int,int) overload.
# Idempotent: exits if no byte[] overload call remains.
# The apk is re-signed with the platform certificate at build time
# (LOCAL_CERTIFICATE := platform in the vendor Android.mk), so the
# signature in the vendor apk itself does not matter; strip META-INF.
# Usage from lineage-18.1 root:
#   device/samsung/hltedcm/libshims/smartcard/patch-smartcard-arraycopy.sh [apk]
set -e
ROOT="$(pwd)"
JAVA="$ROOT/prebuilts/jdk/jdk11/linux-x86/bin/java"
SMALI="$ROOT/prebuilts/extract-tools/common/smali"
APK="${1:-$ROOT/vendor/samsung/hltedcm/proprietary/smartcard/priv-app/SmartcardService.apk}"
TMP="$(mktemp -d)"; trap 'rm -rf "$TMP"' EXIT
cd "$TMP"
unzip -o -q "$APK"
"$JAVA" -jar "$SMALI/baksmali.jar" d classes.dex -o smali
OLD='Ljava/lang/System;->arraycopy([BI[BII)V'
NEW='Ljava/lang/System;->arraycopy(Ljava/lang/Object;ILjava/lang/Object;II)V'
COUNT=$(grep -rF "$OLD" smali | wc -l)
if [ "$COUNT" -eq 0 ]; then echo "already patched"; exit 0; fi
grep -rlF "$OLD" smali | while read -r f; do
  python3 - "$f" "$OLD" "$NEW" <<'PYEOF'
import pathlib, sys
p = pathlib.Path(sys.argv[1])
p.write_text(p.read_text().replace(sys.argv[2], sys.argv[3]))
PYEOF
done
REMAIN=$(grep -rF "$OLD" smali | wc -l)
if [ "$REMAIN" -ne 0 ]; then echo "ERROR: $REMAIN call sites remain" >&2; exit 1; fi
"$JAVA" -jar "$SMALI/smali.jar" a smali -o classes-patched.dex
mv classes-patched.dex classes.dex
rm -rf META-INF
zip -q -r -X "$TMP/SmartcardService-patched.apk" AndroidManifest.xml classes.dex
cp "$TMP/SmartcardService-patched.apk" "$APK"
echo "patched $COUNT call sites: $APK"; md5sum "$APK"
