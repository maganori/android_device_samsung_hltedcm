#!/bin/bash
# Patch MobileTV_JPN_PHONE_K.apk (com.samsung.sec.mtv):
#
# 1. Guard every MtvConflictHandler$MtvConflictListener callback
#    with a null check (16 call sites). The mmb service can die and
#    reconnect after the launcher has unregistered the listener;
#    the late onTunerResourceAssigned() then crashed mtv on a null
#    listener (~19-20 s after start).
#
# 2. Bypass the tuner conflict check: NOTTV (the mmb service) has
#    ended and its CAS middleware restart-loops on the missing
#    legacy /dev/socket/rild-cas, so MtvFeatures.
#    isConflicttHandlerEnabled() returns false and
#    MtvConflictHandler.openService() reports the tuner as assigned
#    immediately (same shape as its emergency-mode path) instead of
#    binding to mmbsv. MmbServiceProcess is then not needed.
#
# 3. Fix the frozen mini window: the mini surface registers, then
#    the main MtvSurfaceView can be recreated behind it and register
#    over it, and when that main surface is destroyed its
#    unregisterSurface() clears the native display to null, leaving
#    the mini window with no frame queue while audio/decoder keep
#    running. SDtvCompControlImpl remembers the mini surface
#    view/holder when it registers, forgets it when it unregisters,
#    and after a non-mini unregister clears the display,
#    re-registers the mini surface if it is still visible, attached
#    and valid. In the normal order the main destroy is a holder
#    mismatch and nothing changes; when returning to normal mode
#    the mini unregister clears the remembered surface first, so
#    the main surface is not stolen back.
#
# Idempotent. The apk is re-signed with the platform certificate at
# build time (LOCAL_CERTIFICATE := platform in the vendor
# Android.mk), so the signature in the vendor apk itself does not
# matter; strip META-INF.
# Usage from lineage-18.1 root:
#   device/samsung/hltedcm/libshims/mtv/patch-mtv-conflict-listener.sh [apk]
set -e
ROOT="$(pwd)"
JAVA="$ROOT/prebuilts/jdk/jdk11/linux-x86/bin/java"
SMALI="$ROOT/prebuilts/extract-tools/common/smali"
APK="${1:-$ROOT/vendor/samsung/hltedcm/proprietary/oneseg/app/MobileTV_JPN_PHONE_K.apk}"
TMP="$(mktemp -d)"; trap 'rm -rf "$TMP"' EXIT
cd "$TMP"
unzip -o -q "$APK"
"$JAVA" -jar "$SMALI/baksmali.jar" d classes.dex -o smali
python3 - <<'PYEOF'
import pathlib, re, sys

listener = "Lcom/samsung/sec/mtv/ui/conflict/MtvConflictHandler$MtvConflictListener;->"
handler = "Lcom/samsung/sec/mtv/ui/conflict/MtvConflictHandler;"
invoke_re = re.compile(
    r"^(\s*)invoke-interface \{([^},]+)(?:,[^}]*)?\}, "
    + re.escape(listener)
    + r"(\w+)\("
)
guard_eq_re = re.compile(r"^if-eqz (\S+), (\S+)$")

total = 0
guarded = 0
newly = 0

for path in sorted(pathlib.Path("smali").rglob("*.smali")):
    lines = path.read_text().splitlines(True)
    if not any(listener in line for line in lines):
        continue
    out = []
    changed = False
    for line in lines:
        match = invoke_re.match(line)
        if not match:
            out.append(line)
            continue
        # The bypass call added below is already null-checked and
        # must not be counted as a guard site on re-runs.
        if any("iput-boolean v1, p0," in l
               and "isTunerResourceAssigned:Z" in l for l in out[-8:]):
            out.append(line)
            continue
        total += 1
        indent, reg = match.group(1), match.group(2).strip()
        prev_idx = next(
            (i for i in range(len(out) - 1, -1, -1) if out[i].strip()), None
        )
        prev = out[prev_idx].strip() if prev_idx is not None else ""
        eq = guard_eq_re.match(prev)
        if eq and eq.group(1) == reg:
            guarded += 1
            out.append(line)
            continue
        done_label = ":mtv_listener_done_%d" % (total - 1)
        out.append("%sif-eqz %s, %s\n\n" % (indent, reg, done_label))
        out.append(line)
        out.append("\n%s%s\n" % (indent, done_label))
        guarded += 1
        newly += 1
        changed = True
    if changed:
        path.write_text("".join(out))

print("listener call sites: %d, guarded: %d, newly: %d"
      % (total, guarded, newly))
if total != 16:
    sys.exit("ERROR: expected 16 listener call sites, found %d" % total)
if guarded != total:
    sys.exit("ERROR: not all call sites guarded")

# --- NOTTV-ended bypass (idempotent) ---
bypass_newly = 0
handler_rel = "smali/com/samsung/sec/mtv/ui/conflict/MtvConflictHandler.smali"
features_rel = "smali/com/samsung/sec/mtv/utility/MtvFeatures.smali"
fpath = pathlib.Path(features_rel)
ftext = fpath.read_text()
feat_old = (".method public static isConflicttHandlerEnabled()Z\n"
            "    .registers 1\n\n    .prologue\n    .line 115\n"
            "    const/4 v0, 0x1\n")
feat_new = (".method public static isConflicttHandlerEnabled()Z\n"
            "    .registers 1\n\n    .prologue\n    .line 115\n"
            "    const/4 v0, 0x0\n")
if feat_old in ftext:
    fpath.write_text(ftext.replace(feat_old, feat_new))
    bypass_newly += 1
elif feat_new not in ftext:
    sys.exit("ERROR: isConflicttHandlerEnabled anchor not found")

hpath = pathlib.Path(handler_rel)
htext = hpath.read_text()
if "iput-boolean v1, p0, %s->isTunerResourceAssigned:Z" % handler not in htext:
    open_anchor = ("    .prologue\n"
                   "    const/4 v4, 0x1\n\n"
                   "    const/4 v3, 0x0\n\n"
                   "    .line 257\n")
    # The anchor also appears in other methods; require it right
    # after the openService method header.
    method_anchor = ".method public openService()V\n    .registers 6\n\n"
    if htext.count(method_anchor + open_anchor) != 1:
        sys.exit("ERROR: openService bypass anchor found %d times"
                 % htext.count(method_anchor + open_anchor))
    snippet = (
        "    const/4 v1, 0x1\n\n"
        "    iput-boolean v1, p0, %s->isTunerResourceAssigned:Z\n\n"
        "    iget-object v1, p0, %s->mConflictListener:%s\n\n"
        "    if-eqz v1, :cond_mmb_bypass_done\n\n"
        "    invoke-interface {v1}, %sonTunerResourceAssigned()V\n\n"
        "    :cond_mmb_bypass_done\n"
        "    return-void\n\n"
        % (handler, handler, listener[:-2], listener)
    )
    hpath.write_text(htext.replace(
        method_anchor + open_anchor,
        method_anchor + "    .prologue\n" + snippet
        + open_anchor.split("    .prologue\n", 1)[1]))
    bypass_newly += 1
print("mmb bypass newly inserted: %d" % bypass_newly)

# --- mini-window surface restore fix (idempotent) ---
mini_fix_newly = 0
comp_rel = "smali/android/broadcast/sdtv/SDtvCompControlImpl.smali"
comp_path = pathlib.Path(comp_rel)
ctext = comp_path.read_text()
mini_cls = "Lcom/samsung/sec/mtv/ui/minitv/MtvUiMiniModeSurface;"
comp_cls = "Landroid/broadcast/sdtv/SDtvCompControlImpl;"
low = "Landroid/broadcast/helper/MtvUtilDebug;->Low(Ljava/lang/String;Ljava/lang/String;)V\n"
if "mMiniSurfaceView" not in ctext:
    field_anchor = (".field private static volatile mSurfaceHolder:"
                    "Landroid/view/SurfaceHolder;\n")
    assert ctext.count(field_anchor) == 1, ctext.count(field_anchor)
    ctext = ctext.replace(
        field_anchor,
        field_anchor
        + "\n.field private static mMiniSurfaceView:"
          "Landroid/view/SurfaceView;\n"
        + "\n.field private static mMiniSurfaceHolder:"
          "Landroid/view/SurfaceHolder;\n")
    mini_fix_newly += 1
if "sput-object p1, %s->mMiniSurfaceView:" % comp_cls not in ctext:
    anchor = (".method public declared-synchronized "
              "registerSurface(Landroid/view/SurfaceView;)Z\n"
              "    .registers 6\n"
              "    .param p1, \"surView\"    # Landroid/view/SurfaceView;\n\n"
              "    .prologue\n    .line 239\n    monitor-enter p0\n\n"
              "    const/4 v0, 0x0\n")
    assert ctext.count(anchor) == 1, ctext.count(anchor)
    snippet = (
        "\n    instance-of v2, p1, %s\n\n"
        "    if-eqz v2, :mini_track_done\n\n"
        "    sput-object p1, %s->mMiniSurfaceView:"
        "Landroid/view/SurfaceView;\n\n"
        "    invoke-virtual {p1}, Landroid/view/SurfaceView;"
        "->getHolder()Landroid/view/SurfaceHolder;\n\n"
        "    move-result-object v2\n\n"
        "    sput-object v2, %s->mMiniSurfaceHolder:"
        "Landroid/view/SurfaceHolder;\n\n"
        "    :mini_track_done\n"
        % (mini_cls, comp_cls, comp_cls))
    ctext = ctext.replace(anchor, anchor + snippet)
    mini_fix_newly += 1
if "sput-object v0, %s->mMiniSurfaceView:" % comp_cls not in ctext:
    anchor = ('    const-string v1, "Entered unregisterSurface() and '
              'setting Surface as null"\n\n'
              '    invoke-static {v0, v1}, ' + low)
    assert ctext.count(anchor) == 1, ctext.count(anchor)
    snippet = (
        "\n    instance-of v0, p1, %s\n\n"
        "    if-eqz v0, :mini_untrack_done\n\n"
        "    sget-object v0, %s->mMiniSurfaceView:"
        "Landroid/view/SurfaceView;\n\n"
        "    if-ne v0, p1, :mini_untrack_done\n\n"
        "    const/4 v0, 0x0\n\n"
        "    sput-object v0, %s->mMiniSurfaceView:"
        "Landroid/view/SurfaceView;\n\n"
        "    sput-object v0, %s->mMiniSurfaceHolder:"
        "Landroid/view/SurfaceHolder;\n\n"
        "    :mini_untrack_done\n"
        % (mini_cls, comp_cls, comp_cls, comp_cls))
    ctext = ctext.replace(anchor, anchor + snippet)
    mini_fix_newly += 1
if "restoreMiniSurfaceAfterMainUnregister" not in ctext:
    anchor = ('    const-string v1, "Successfully unregistered '
              'Surface !"\n\n'
              '    invoke-static {v0, v1}, ' + low)
    assert ctext.count(anchor) == 1, ctext.count(anchor)
    snippet = ("\n    invoke-direct {p0}, %s"
               "->restoreMiniSurfaceAfterMainUnregister()V\n" % comp_cls)
    ctext = ctext.replace(anchor, anchor + snippet)
    helper = """
.method private restoreMiniSurfaceAfterMainUnregister()V
    .registers 6

    sget-object v0, %s->mMiniSurfaceView:Landroid/view/SurfaceView;

    if-eqz v0, :mini_restore_done

    sget-object v1, %s->mMiniSurfaceHolder:Landroid/view/SurfaceHolder;

    if-eqz v1, :mini_restore_done

    sget-boolean v2, %s->isVideoEnable:Z

    if-eqz v2, :mini_restore_done

    invoke-virtual {v0}, Landroid/view/View;->getVisibility()I

    move-result v2

    if-nez v2, :mini_restore_done

    invoke-virtual {v0}, Landroid/view/View;->isAttachedToWindow()Z

    move-result v2

    if-eqz v2, :mini_restore_done

    invoke-interface {v1}, Landroid/view/SurfaceHolder;->getSurface()Landroid/view/Surface;

    move-result-object v2

    if-eqz v2, :mini_restore_done

    invoke-virtual {v2}, Landroid/view/Surface;->isValid()Z

    move-result v2

    if-eqz v2, :mini_restore_done

    const/16 v2, 0x140

    const/16 v3, 0xf0

    invoke-direct {p0, v1, v2, v3}, %s->setSurface(Landroid/view/SurfaceHolder;II)Z

    :mini_restore_done
    return-void
.end method
""" % (comp_cls, comp_cls, comp_cls, comp_cls)
    ctext = ctext.rstrip("\n") + "\n" + helper
    mini_fix_newly += 1
if mini_fix_newly:
    comp_path.write_text(ctext)
print("mini surface fix newly inserted: %d" % mini_fix_newly)

if newly or bypass_newly or mini_fix_newly:
    pathlib.Path("changed.marker").write_text("1")
PYEOF
if [ ! -f changed.marker ]; then
  echo "already patched"
  exit 0
fi
"$JAVA" -jar "$SMALI/smali.jar" a smali -o classes-patched.dex
mv classes-patched.dex classes.dex
rm -rf META-INF
find . -type f ! -path "./smali/*" ! -name changed.marker -print0 \
  | sed -z 's|^\./||' | xargs -0 zip -q -X "$TMP/MobileTV-patched.apk"
# resources.arsc must stay stored (mmap); zipalign/signing at build
# time handles alignment, but keep the stored entry here too.
zip -q -0 "$TMP/MobileTV-patched.apk" resources.arsc
cp "$TMP/MobileTV-patched.apk" "$APK"
echo "patched: $APK"
md5sum "$APK"
