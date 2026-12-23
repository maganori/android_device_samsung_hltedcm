#!/system/bin/sh
# fix-33 alternative (2026-12-23): FUSE cache writeback watcher.
#
# Why: SDtvService (uid 1000) cannot write through the FUSE view
# (/storage/<uuid>) -- the in-shim sqlite3_close writeback (fix-33)
# fails with errno=13 creating its temp file there (measured
# 2026-12-23). The native side writes the external-SD DBs through
# the sdcardfs mirror bind (/data/one-seg/extsdcard/*.db), so the
# FUSE daemon's cached copy goes stale and mtv's TV-file list
# (Java/FUSE side) misses new recordings.
#
# This root watcher polls the mirror DBs' mtime/size and, when a DB
# changed and has settled, writes the mirror content back through
# the FUSE path so the FUSE cache refreshes. Same safety shape as
# the shim version:
#   1. Mirror content is validated (non-zero, SQLite header)
#      before the FUSE side is touched at all.
#   2. Identical content (md5) is skipped.
#   3. Content is staged to a temp file on the FUSE volume and
#      verified; only then is the target overwritten.
#   4. The target is overwritten in place (dd conv=notrunc, i.e.
#      pwrite without truncating first) and then ftruncate'd to
#      the exact size. Rename is never used: replacing the inode
#      would sever the mirror file bind leaf (measured
#      2026-12-23, "(deleted)" leaf), and truncating first would
#      open a 0-byte window if interrupted.
#   5. The result is read back through FUSE and md5-verified.
# A DB whose -journal is non-empty, or whose mtime/size is still
# moving between polls, is deferred to the next poll so a torn
# mid-transaction copy is never written back.
#
# Runs as a late_start service (oneseg_fuse_watch, user root,
# seclabel oneseg_bind). Poll interval 2s; logs only on action or
# error. UUID is re-detected every poll (SD swap tolerant for the
# writeback side; the bind leaves themselves are
# init.oneseg-extsd.sh's job).
# Rollback: stop oneseg_fuse_watch; the shim-side fix-33 remains
# in place and fails harmlessly without this watcher.

MIRROR=/data/one-seg/extsdcard
DBS="external_tvfiles.db tvimages_database.db"
POLL=2
PIDFILE=/data/one-seg/.oneseg-fuse-watch.pid

log() { echo "oneseg-fuse: $*" > /dev/kmsg; echo "oneseg-fuse: $*"; }

detect_uuid() {
    # Prefer the /mnt/extSdCard symlink target (/storage/<uuid>).
    t=$(readlink /mnt/extSdCard 2>/dev/null)
    case "$t" in
        /storage/*)
            u=${t#/storage/}
            case "$u" in emulated|self) u="" ;; esac
            if [ -n "$u" ] && [ -d "/mnt/media_rw/$u" ] && [ -d "/mnt/runtime/default/$u" ]; then
                echo "$u"; return 0
            fi
            ;;
    esac
    # Fallback: first real vold volume under runtime/default.
    # Must skip "self" too (present before SD mounts; accepting
    # it made the watcher target /storage/self).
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

# writeback DB UUID -> 0 ok/skip, 1 deferred/failed
writeback() {
    db="$1"; uuid="$2"
    src="$MIRROR/$db"
    dst="/storage/$uuid/$db"
    [ -f "$src" ] && [ -f "$dst" ] || return 1
    size=$(stat -c %s "$src" 2>/dev/null) || return 1
    if [ -z "$size" ] || [ "$size" = "0" ]; then
        log "skip $db: mirror size 0/unreadable"
        return 1
    fi
    hdr=$(head -c 15 "$src" 2>/dev/null)
    if [ "$hdr" != "SQLite format 3" ]; then
        log "skip $db: mirror header not SQLite"
        return 1
    fi
    # Defer while a transaction journal is live on either side.
    for j in "$src-journal" "/mnt/media_rw/$uuid/$db-journal"; do
        if [ -f "$j" ]; then
            js=$(stat -c %s "$j" 2>/dev/null)
            if [ -n "$js" ] && [ "$js" != "0" ]; then
                return 1
            fi
        fi
    done
    smd5=$(md5sum "$src" 2>/dev/null); smd5=${smd5%% *}
    dmd5=$(md5sum "$dst" 2>/dev/null); dmd5=${dmd5%% *}
    [ -n "$smd5" ] || return 1
    if [ "$smd5" = "$dmd5" ]; then
        return 0
    fi
    tmp="/storage/$uuid/.$db.oneseg-tmp-$$"
    rm -f "$tmp"
    if ! dd if="$src" of="$tmp" bs=4096 conv=fsync 2>/dev/null; then
        log "FAILED $db: cannot stage temp on FUSE volume"
        rm -f "$tmp"
        return 1
    fi
    tmd5=$(md5sum "$tmp" 2>/dev/null); tmd5=${tmd5%% *}
    if [ "$tmd5" != "$smd5" ]; then
        log "FAILED $db: staged temp md5 mismatch (mirror still moving?)"
        rm -f "$tmp"
        return 1
    fi
    # Same-inode overwrite: no rename (bind leaf), no truncate-first
    # (0-byte window). dd conv=notrunc pwrites over the existing
    # inode; truncate then sets the exact length.
    if ! dd if="$tmp" of="$dst" bs=4096 conv=notrunc,fsync 2>/dev/null; then
        log "FAILED $db: FUSE overwrite failed"
        rm -f "$tmp"
        return 1
    fi
    truncate -s "$size" "$dst" 2>/dev/null
    rm -f "$tmp"
    vmd5=$(md5sum "$dst" 2>/dev/null); vmd5=${vmd5%% *}
    if [ "$vmd5" = "$smd5" ]; then
        log "writeback OK $db size=$size md5=$smd5"
        setprop oneseg.bind.fuse.last "$db"
        return 0
    fi
    log "FAILED $db: verify mismatch fuse=$vmd5 mirror=$smd5"
    return 1
}

# Single instance.
if [ -f "$PIDFILE" ]; then
    oldpid=$(cat "$PIDFILE" 2>/dev/null)
    if [ -n "$oldpid" ] && kill -0 "$oldpid" 2>/dev/null; then
        log "already running pid=$oldpid"
        exit 0
    fi
fi
mkdir -p /data/one-seg
echo $$ > "$PIDFILE"
trap 'rm -f "$PIDFILE"; setprop oneseg.bind.fusewatch 0; exit 0' TERM INT
setprop oneseg.bind.fusewatch 1
log "watcher started pid=$$ poll=${POLL}s"

# Per-DB last seen "mtime:size" and settled signature. A change is
# written back only after the signature is stable for one poll.
last_external=""; settled_external=""
last_tvimages=""; settled_tvimages=""

while true; do
    uuid=$(detect_uuid)
    if [ -n "$uuid" ]; then
        for db in $DBS; do
            src="$MIRROR/$db"
            sig=""
            if [ -f "$src" ]; then
                sig=$(stat -c '%Y:%s' "$src" 2>/dev/null)
            fi
            case "$db" in
                external_tvfiles.db) last="$last_external"; settled="$settled_external" ;;
                *) last="$last_tvimages"; settled="$settled_tvimages" ;;
            esac
            if [ -n "$sig" ] && [ "$sig" = "$last" ] && [ "$sig" != "$settled" ]; then
                if writeback "$db" "$uuid"; then
                    settled="$sig"
                fi
                # On defer/failure keep settled unset: retry next poll.
            fi
            case "$db" in
                external_tvfiles.db) last_external="$sig"; settled_external="$settled" ;;
                *) last_tvimages="$sig"; settled_tvimages="$settled" ;;
            esac
        done
    fi
    sleep "$POLL"
done
