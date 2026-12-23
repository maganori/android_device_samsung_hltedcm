#!/system/bin/sh
# External-SD auto-bind (2026-12-23, redesigned same day):
# extsdcard mirror leaves + /mnt/extSdCard symlink. Run by the
# oneseg_bind_late service after init.oneseg-bind.sh phase2,
# i.e. only after sys.boot_completed=1, sequentially -- never
# in parallel with phase2 and never at late_start. Binding
# while vold was still building the storage mount tree
# panicked the 3.4 kernel in propagate_one (NULL mnt_master)
# and boot-looped; the same binds after boot_completed are
# verified good. Internal binds still do not depend on SD
# state: phase2 runs first and this script's failure does not
# undo it.
#
# Bind sources measured on the proven manual state 2026-12-23 via
# /proc/self/mountinfo root fields: every leaf's source relative
# path under the SD root equals its mirror-relative path, e.g.
#   /mnt/runtime/default/<uuid>/Android/data/DTV_REC
#     -> /data/one-seg/extsdcard/Android/data/DTV_REC
#   /mnt/runtime/default/<uuid>/external_tvfiles.db
#     -> /data/one-seg/extsdcard/external_tvfiles.db
# Sources are the sdcardfs view (runtime/default, gid=1015
# mask=6). Binding over a FUSE path is forbidden (2026-12-22 hang).
# UUID is detected, never hardcoded.
#
# /mnt is tmpfs (root:system 0755, label tmpfs, measured
# 2026-12-23), so the symlink is recreated here each boot. An
# existing non-symlink /mnt/extSdCard is never replaced.
#
# Limitation: oneshot after boot_completed. SD inserted after
# boot (or swapped) needs `setprop ctl.restart oneseg_bind_late`
# (idempotent; phase2 leaves are skipped); the
# fuse watcher re-detects the UUID on its own but bind leaves do
# not follow a swap automatically.
# Rollback: disable oneseg_bind_late in init.carrier.rc; manual
# binds and the
# symlink can be recreated by hand as before.

MIRROR=/data/one-seg/extsdcard
DIR_LEAVES="Android/data/DTV_REC Android/data/one-seg Android/data/SD_VIDEO video/MyTvFiles image/MyTvFiles DTV_REC SD_VIDEO sec"
FILE_LEAVES="external_tvfiles.db tvimages_database.db"
FAIL=0

log() { echo "oneseg-extsd: $*" > /dev/kmsg; echo "oneseg-extsd: $*"; }

is_mounted() {
    grep -q " $1 " /proc/mounts
}

detect_uuid() {
    # /mnt/runtime/default also contains "emulated" and "self"
    # (both present before any SD mounts). The first version
    # accepted "self" at late_start, bound the internal
    # emulated leaves as if they were the SD, and pointed
    # /mnt/extSdCard at /storage/self. Require a real vold
    # volume: media_rw backing dir + FUSE view must exist.
    for d in /mnt/runtime/default/*; do
        [ -d "$d" ] || continue
        u=${d##*/}
        case "$u" in emulated|self) continue ;; esac
        [ -d "/mnt/media_rw/$u" ] || continue
        [ -d "/storage/$u" ] || continue
        echo "$u"; return 0
    done
    return 1
}

# Same boot_completed gate as phase2 (defense in depth if this
# script is ever started early by hand or by a future rc edit).
n=0
while [ "$(getprop sys.boot_completed)" != "1" ] && [ $n -lt 300 ]; do
    sleep 1; n=$((n+1))
done
if [ "$(getprop sys.boot_completed)" != "1" ]; then
    log "boot_completed never arrived; refusing extsd binds"
    setprop oneseg.bind.extsd.error boot-completed-timeout
    exit 1
fi
sleep 5

# Wait for vold to mount the SD (bounded).
n=0
uuid=""
while [ $n -lt 180 ]; do
    uuid=$(detect_uuid)
    [ -n "$uuid" ] && break
    sleep 1; n=$((n+1))
done
if [ -z "$uuid" ]; then
    log "no external SD volume appeared"
    setprop oneseg.bind.extsd.error no-volume
    exit 1
fi
SRCROOT="/mnt/runtime/default/$uuid"
log "volume uuid=$uuid"

mkdir -p "$MIRROR/Android/data" "$MIRROR/video" "$MIRROR/image"
chmod 0777 "$MIRROR" "$MIRROR/Android" "$MIRROR/Android/data" \
    "$MIRROR/video" "$MIRROR/image" 2>/dev/null

for leaf in $DIR_LEAVES; do
    src="$SRCROOT/$leaf"; dst="$MIRROR/$leaf"
    mkdir -p "$src" "$dst"
    if is_mounted "$dst"; then
        log "already mounted: $dst"
        continue
    fi
    log "binding $src -> $dst"
    if mount -o bind "$src" "$dst"; then
        log "bound $src -> $dst"
    else
        log "FAILED bind $src -> $dst"
        # Fail-safe: lock the empty mirror leaf so native code
        # cannot silently create a divergent DB/tree in it.
        chmod 0555 "$dst"
        setprop oneseg.bind.extsd.error "$dst"
        FAIL=1
    fi
done

for leaf in $FILE_LEAVES; do
    src="$SRCROOT/$leaf"; dst="$MIRROR/$leaf"
    if [ ! -f "$src" ]; then
        # Never fabricate a DB on the SD; mtv creates it on first
        # external-SD use, after which a service restart binds it.
        log "source DB missing, skipping: $src"
        setprop oneseg.bind.extsd.error "missing-$leaf"
        FAIL=1
        continue
    fi
    [ -e "$dst" ] || touch "$dst"
    if is_mounted "$dst"; then
        log "already mounted: $dst"
        continue
    fi
    log "binding $src -> $dst"
    if mount -o bind "$src" "$dst"; then
        log "bound $src -> $dst"
    else
        log "FAILED bind $src -> $dst"
        chmod 0444 "$dst"
        setprop oneseg.bind.extsd.error "$dst"
        FAIL=1
    fi
done

# /mnt/extSdCard symlink -> FUSE view (fix-30 / mtv Java side).
if [ -L /mnt/extSdCard ]; then
    cur=$(readlink /mnt/extSdCard)
    if [ "$cur" != "/storage/$uuid" ]; then
        rm -f /mnt/extSdCard
        ln -s "/storage/$uuid" /mnt/extSdCard
        log "symlink updated: /mnt/extSdCard -> /storage/$uuid (was $cur)"
    else
        log "symlink already correct: /mnt/extSdCard -> /storage/$uuid"
    fi
elif [ -e /mnt/extSdCard ]; then
    log "/mnt/extSdCard exists and is not a symlink; leaving it alone"
    setprop oneseg.bind.extsd.error extsdcard-not-symlink
    FAIL=1
else
    ln -s "/storage/$uuid" /mnt/extSdCard
    log "symlink created: /mnt/extSdCard -> /storage/$uuid"
fi

if [ "$FAIL" = "0" ]; then
    setprop oneseg.bind.extsd 1
    log "all extsd binds ready"
else
    log "finished with failures (see oneseg.bind.extsd.error)"
fi
