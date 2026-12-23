#!/system/bin/sh
# v2 (applied to device tree 2026-12-23, uncommitted): one-seg bind-mount permanence.
# Phase 1 (post-fs-data): mirror tree under /data/one-seg/sdcard with
#   bind mounts from the real storage under /data/media/0.
# Phase 2 (oneseg_bind_late service): emulated-storage views for
#   mtv Java. Started by init only on sys.boot_completed=1 and
#   additionally gated in-script (see wait_boot_completed).
#   2026-12-23 redesign: the previous late_start start bound onto
#   /storage/emulated while vold was still building the storage
#   mount tree; mount propagation into that half-built shared/
#   slave tree hit a NULL mnt_master in the 3.4 kernel
#   (propagate_one) and panicked -> boot loop. The same binds
#   after boot_completed succeed and propagate normally
#   (verified manually 2026-12-23). Never bind phase2/extsd
#   before boot_completed.
# Matches the manually re-applied, proven state measured 2026-12-23:
#   mirror 4 + emulated one-seg x2 + emulated DTV_REC x2 = 8 binds.
# Idempotent: existing mounts are detected via /proc/mounts and skipped.
# Fail-safe: if a MIRROR bind fails, the leaf is left non-writable so
# fix-29 cannot silently create a divergent DB in the empty mirror,
# and oneseg.bind.error is set. Emulated-view failures only set the
# error property (locking a vold view leaf could break other apps).
# oneseg.bind.mirror / .ready are set to 1 only if every bind in the
# phase succeeded; otherwise they stay unset and .error names the leaf.
#
# External-SD recording is NOT handled here. Its additions (extsdcard
# mirror leaves, /dev/block/mmcblk1 node permission, kernel CPRM)
# are separated in oneseg-extsd-additions.md so this internal-storage
# part does not need rework when external SD is finalized.

MEDIA=/data/media/0
MIRROR=/data/one-seg/sdcard
FAIL=0

log() { echo "oneseg-bind: $*" > /dev/kmsg; }

is_mounted() {
    grep -q " $1 " /proc/mounts
}

# bind_leaf SRC DST [lock]
bind_leaf() {
    src="$1"; dst="$2"; lock="$3"
    mkdir -p "$src" "$dst"
    if is_mounted "$dst"; then
        log "already mounted: $dst"
        return 0
    fi
    log "binding $src -> $dst"
    if mount -o bind "$src" "$dst"; then
        log "bound $src -> $dst"
        return 0
    fi
    log "FAILED bind $src -> $dst"
    if [ "$lock" = "lock" ]; then
        chmod 0555 "$dst"
    fi
    setprop oneseg.bind.error "$dst"
    FAIL=1
    return 1
}

phase1() {
    mkdir -p /data/one-seg
    chown system:system /data/one-seg
    chmod 0775 /data/one-seg
    # /data/one-seg currently carries mmb_data_file although
    # file_contexts says oneseg_data_file (measured 2026-12-23).
    # Relabel the top dirs only; bind leaves keep media_rw labels.
    # Untested under enforcing: verify on first enforcing boot.
    restorecon /data/one-seg 2>/dev/null
    mkdir -p "$MIRROR/Android/data" "$MIRROR/video" "$MIRROR/image"
    restorecon "$MIRROR" 2>/dev/null
    bind_leaf "$MEDIA/Android/data/DTV_REC"  "$MIRROR/Android/data/DTV_REC" lock
    bind_leaf "$MEDIA/Android/data/one-seg"  "$MIRROR/Android/data/one-seg" lock
    bind_leaf "$MEDIA/video/MyTvFiles"       "$MIRROR/video/MyTvFiles" lock
    bind_leaf "$MEDIA/image/MyTvFiles"       "$MIRROR/image/MyTvFiles" lock
    # Plain mirror dirs (no bind; SDtvService-only paths)
    mkdir -p "$MIRROR/Android/data/SD_VIDEO" "$MIRROR/oneseg"
    chmod 0777 "$MIRROR/Android/data/SD_VIDEO" "$MIRROR/oneseg"
    # Proven state (2026-12-23): media_rw:media_rw 2777 dirs,
    # DB files 0666. Do NOT chown to mtv uid; v1 draft did and
    # that would change the working state.
    chmod 2777 "$MEDIA/video/MyTvFiles" "$MEDIA/image/MyTvFiles"
    chmod 2777 "$MEDIA/Android/data/one-seg" "$MEDIA/Android/data/DTV_REC"
    for db in "$MEDIA/Android/data/one-seg"/tv*_database.db; do
        [ -e "$db" ] && chmod 0666 "$db"
    done
    if [ "$FAIL" = "0" ]; then
        setprop oneseg.bind.mirror 1
    fi
}

wait_boot_completed() {
    n=0
    while [ "$(getprop sys.boot_completed)" != "1" ] && [ $n -lt 300 ]; do
        sleep 1; n=$((n+1))
    done
    if [ "$(getprop sys.boot_completed)" != "1" ]; then
        log "boot_completed never arrived; refusing phase2 binds"
        setprop oneseg.bind.error boot-completed-timeout
        return 1
    fi
    # Let vold finish any post-boot_completed storage setup.
    sleep 5
    return 0
}

phase2() {
    wait_boot_completed || return 1
    # Wait for vold to establish the emulated view (bounded).
    n=0
    while [ ! -d /storage/emulated/0/Android/data ] && [ $n -lt 180 ]; do
        sleep 1; n=$((n+1))
    done
    if [ ! -d /storage/emulated/0/Android/data ]; then
        log "emulated view never appeared"
        setprop oneseg.bind.error emulated-view-timeout
        return 1
    fi
    bind_leaf "$MEDIA/Android/data/one-seg" /storage/emulated/0/Android/data/one-seg
    bind_leaf "$MEDIA/Android/data/one-seg" /mnt/user/0/emulated/0/Android/data/one-seg
    # DTV_REC emulated views: present in the proven manual state
    # (measured 2026-12-23), so keep them. Whether mtv strictly
    # needs them is unconfirmed; removing is a later A/B check.
    bind_leaf "$MEDIA/Android/data/DTV_REC" /storage/emulated/0/Android/data/DTV_REC
    bind_leaf "$MEDIA/Android/data/DTV_REC" /mnt/user/0/emulated/0/Android/data/DTV_REC
    if [ "$FAIL" = "0" ]; then
        setprop oneseg.bind.ready 1
    fi
}

case "$1" in
    phase1) phase1 ;;
    phase2) phase2 ;;
    *) phase1; phase2 ;;
esac
