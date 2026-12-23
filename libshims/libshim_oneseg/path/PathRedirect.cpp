/*
 * fix-33 (2026-12-23, code prep only, not yet deployed):
 * FUSE cache staleness write-back.  Native code writes
 * external_tvfiles.db / tvimages_database.db through the
 * mirror bind leaf (sdcardfs/media_rw side), so the FUSE view
 * (/storage/<uuid>/..., which mtv Java reads via
 * /mnt/extSdCard) keeps serving the old DB content
 * (reproduced 2026-12-23, fuse-recur-20261223).  Interpose
 * sqlite3_close: when a tracked external DB is closed, copy
 * the mirror file back through the FUSE path so the FUSE
 * cache is refreshed.  The volume UUID is resolved from the
 * /mnt/extSdCard symlink, never hardcoded.
 *
 * Write-back shape (deliberate deviation from plain
 * temp+rename): rename over the FUSE target replaces the
 * inode and breaks the mirror file-bind leaf -- measured
 * 2026-12-23: after the manual rename-style write-back the
 * leaf became ".../external_tvfiles.db (deleted)", 0 bytes,
 * md5sum ENOENT, while the real file was a new inode.
 * So: stage the content in a temp file on the FUSE volume
 * (proves write access, content fully staged first), then
 * rewrite the target in place (pwrite + ftruncate, same
 * inode, bind leaf preserved), fsync, verify by read-back,
 * unlink the temp.  The mirror content is fully read into
 * memory before the target is touched, so the same-file
 * 0-byte truncation accident cannot happen; a missing /
 * empty / non-SQLite mirror aborts before touching FUSE.
 * Whether SDtvService (uid 1000) can write through FUSE at
 * all is a deployment-time verification item: failures are
 * logged with errno (fix33-fuse) and never change the
 * sqlite3_close return value.  If FUSE write is denied, the
 * fallback is an init-side watcher doing the same write-back.
 *
 * fix-26b (2026-12-23, code prep only): njccp932.ctb fopen
 * mode downgrade.  libPGL secatsc_FmOpenFile opens
 * /system/etc/one-seg/njccp932.ctb with "rw+" (O_RDWR) just
 * to get its size; /system is ro and uid 1000 has no write
 * permission, so the open always fails, SEC_CodeConvert
 * returns -3 and GL kanji conversion truncates.  For this
 * one file only, downgrade any "+" mode to "r" so the
 * frozen converter loads its table as designed (the hybrid
 * JIS table conversion in arib/ is retired, see
 * AribConvert.cpp).
 *
 * fix-29 (2026-12-22): one-seg recording path redirect.
 * fix-30 (2026-12-22): also redirect external SD paths
 * fix-32 diagnostic logging (2026-12-22) was removed
 * 2026-12-23 before commit (judgment 3-A); the diagnostic
 * source is archived in sc01f-maru-work/indoor-prep-20261223/.
 * fix-31 (2026-12-22): normalise leading duplicate slashes
 * ("//mnt/extSdCard/...") before prefix matching; the native
 * recording path arrives double-slashed and escaped fix-30.
 * (/mnt/extSdCard and the 2100-3B73 volume views) to the mirror
 * tree /data/one-seg/extsdcard/... whose leaves are bind mounts
 * of the real SD subdirectories.  SDtvService (uid 1000) cannot
 * traverse the FUSE/sdcardfs SD views (EACCES in SD_IsDriveValid),
 * so external-SD recording init failed before this.
 *
 * SDtvService (uid 1000, system) cannot traverse /sdcard at all on
 * this LineageOS 18.1 build (every FUSE/sdcardfs view returns
 * EACCES, and /data/media is not traversable either), so recording
 * init fails creating /sdcard/Android/data/DTV_REC
 * (SDtvPhMem_Init eRet -8) and REBUILD_DB cannot open
 * /sdcard/Android/data/one-seg/ DBs.  Bind-mounting the target
 * directories onto the emulated paths does not help because the
 * process cannot reach the bind target.
 *
 * This shim is already loaded (DF_1_GLOBAL) into both SDtvService
 * and the mtv app via libSDtvStack/libBMLJNI DT_NEEDED.  It
 * interposes the file functions the one-seg blobs actually import
 * (measured: open/fopen/opendir/stat/statfs in libSDtvStack,
 * fopen/mkdir/opendir/remove/rmdir/stat in libPGL,
 * fopen/mkdir/stat/statfs/unlink in libBMLJNI/libBML,
 * __open_2/open/opendir/unlink in libMmbStBmlMwPorting,
 * sqlite3_open in libSDtvStack/libonesegbmlpeer) and rewrites
 * only the known one-seg storage paths
 *   /sdcard/Android/data/DTV_REC[/...]
 *   /sdcard/Android/data/one-seg[/...]
 *   /sdcard/Android/data/SD_VIDEO[/...]
 *   /sdcard/video/MyTvFiles[/...]
 *   /sdcard/image/MyTvFiles[/...]
 *   /sdcard/oneseg[/...]
 *   (and the exact parent dirs /sdcard, /sdcard/Android,
 *    /sdcard/Android/data, /sdcard/video, /sdcard/image)
 * to the mirror tree /data/one-seg/sdcard/... which is reachable
 * from uid 1000 (/data/one-seg is system:system).  The mirror
 * leaves are bind mounts of the real /data/media/0/... dirs, so
 * SDtvService and the mtv Java side (which keeps using the
 * emulated paths via the earlier bind mounts) share the same
 * files.  Equivalent prefixes (/storage/emulated/0,
 * /storage/self/primary, /mnt/user/0/emulated/0, relative
 * "sdcard/...") are normalised the same way.
 *
 * Side-effect minimisation: a rewrite happens only when the
 * caller library (dladdr on the return address) is one of the
 * one-seg blobs or libsqlite; every other caller (Java/libcore,
 * hwui, ...) sees the original path unchanged.  Non-matching
 * paths are always passed through untouched.
 */
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cerrno>
#include <fcntl.h>
#include <sys/stat.h>
#include <sys/statfs.h>
#include <sys/types.h>
#include <dirent.h>
#include <unistd.h>
#include <dlfcn.h>
#include <pthread.h>
#include <sys/syscall.h>

#include <android/log.h>

#define LOG_TAG "oneseg_shim"

extern "C" __attribute__((weak, visibility("default"))) void* __loader_dlopen(const char* filename, int flags,
                                 const void* caller_addr);
extern "C" __attribute__((weak, visibility("default"))) void* __loader_dlsym(void* handle, const char* symbol,
                                const void* caller_addr);

namespace {

int g_log_count = 0;

void LogRedirect(const char* fn, const char* from, const char* to,
                 const char* caller) {
    if (g_log_count >= 2000) return;
    ++g_log_count;
    __android_log_print(ANDROID_LOG_INFO, LOG_TAG,
                        "fix29/30/31: %s %s -> %s (caller %s)", fn, from, to,
                        caller ? caller : "?");
}

const char* BaseName(const char* p) {
    if (!p) return nullptr;
    const char* s = std::strrchr(p, '/');
    return s ? s + 1 : p;
}

bool CallerAllowed(void* ret_addr, const char** caller_name) {
    Dl_info info;
    if (!dladdr(ret_addr, &info) || !info.dli_fname) return false;
    const char* base = BaseName(info.dli_fname);
    if (caller_name) *caller_name = base;
    static const char* kAllowed[] = {
        "libSDtvStack.so", "libSDtvService.so", "libPGL.so",
        "libBML.so", "libBMLJNI.so", "libMmbStBmlMwPorting.so",
        "libMmbStBmlMw.so", "libonesegbmlpeer.so",
        "libonesegutils.so", "libbroadcastForOneSeg_jni.so",
        "libBroadcastProcObs.so", "libsqlite.so",
    };
    for (const char* a : kAllowed) {
        if (std::strcmp(base, a) == 0) return true;
    }
    return false;
}

// If path is a known one-seg storage path, write the mirror path
// into buf and return true.
bool RewritePath(const char* path, char* buf, size_t buf_size) {
    if (!path || !path[0]) return false;
    // fix-31: collapse leading duplicate slashes ("//mnt/...").
    while (path[0] == '/' && path[1] == '/') ++path;
    const char* rest = nullptr;
    bool external = false;
    static const char* kExtPrefixes[] = {
        "/mnt/extSdCard",
        "/storage/2100-3B73",
        "/mnt/media_rw/2100-3B73",
        "/mnt/user/0/2100-3B73",
        "/mnt/runtime/default/2100-3B73",
        "/mnt/runtime/write/2100-3B73",
        "/mnt/runtime/full/2100-3B73",
        "/mnt/pass_through/0/2100-3B73",
        "/mnt/androidwritable/0/2100-3B73",
        "/mnt/installer/0/2100-3B73",
    };
    for (const char* pre : kExtPrefixes) {
        size_t n = std::strlen(pre);
        if (std::strncmp(path, pre, n) == 0 &&
            (path[n] == '\0' || path[n] == '/')) {
            rest = path + n;
            external = true;
            break;
        }
    }
    if (!rest) {
    static const char* kPrefixes[] = {
        "/sdcard",
        "/storage/emulated/0",
        "/storage/self/primary",
        "/mnt/user/0/emulated/0",
        "/mnt/runtime/default/emulated/0",
        "/mnt/runtime/write/emulated/0",
        "/mnt/runtime/full/emulated/0",
        "/mnt/pass_through/0/emulated/0",
    };
    for (const char* pre : kPrefixes) {
        size_t n = std::strlen(pre);
        if (std::strncmp(path, pre, n) == 0 &&
            (path[n] == '\0' || path[n] == '/')) {
            rest = path + n;
            break;
        }
    }
    if (!rest) {
        // Relative form seen in mtv logs: "sdcard/image/MyTvFiles/..."
        if (std::strncmp(path, "sdcard/", 7) == 0) rest = path + 6;
        else return false;
    }
    }
    static const char* kTails[] = {
        "", "/", "/Android", "/Android/", "/Android/data",
        "/Android/data/", "/video", "/video/", "/image", "/image/",
        "/Android/data/DTV_REC", "/Android/data/one-seg",
        "/Android/data/SD_VIDEO", "/video/MyTvFiles",
        "/image/MyTvFiles", "/oneseg",
        // external SD root-level entries (fix-30)
        "/DTV_REC", "/SD_VIDEO", "/sec",
        "/external_tvfiles.db", "/external_tvfiles.db-journal",
        "/external_tvfiles.db-wal", "/external_tvfiles.db-shm",
        "/tvimages_database.db", "/tvimages_database.db-journal",
        "/tvimages_database.db-wal", "/tvimages_database.db-shm",
    };
    bool ok = false;
    for (const char* tail : kTails) {
        size_t n = std::strlen(tail);
        if (std::strncmp(rest, tail, n) == 0 &&
            (rest[n] == '\0' || rest[n] == '/')) {
            ok = true;
            break;
        }
    }
    if (!ok) return false;
    // Strip a single trailing slash (except root) so mkdir/stat on
    // the mirror behave like the original.
    int written = std::snprintf(buf, buf_size,
                                external ? "/data/one-seg/extsdcard%s"
                                         : "/data/one-seg/sdcard%s",
                                rest);
    if (written < 0 || (size_t)written >= buf_size) return false;
    size_t len = std::strlen(buf);
    if (len > 1 && buf[len - 1] == '/') buf[len - 1] = '\0';
    return true;
}


// Returns rewritten path in buf, or the original path.
const char* MaybeRewrite(const char* fn, const char* path, void* ret_addr,
                         char* buf, size_t buf_size) {
    if (!RewritePath(path, buf, buf_size)) return path;
    const char* caller = nullptr;
    if (!CallerAllowed(ret_addr, &caller)) {
        __android_log_print(ANDROID_LOG_INFO, LOG_TAG,
                            "fix31: DENIED %s %s (caller %s)", fn, path,
                            caller ? caller : "?");
        return path;
    }
    LogRedirect(fn, path, buf, caller);
    return buf;
}

// NOTE: RTLD_NEXT cannot be used here: libc is loaded (and in the
// global group) before this shim, so a RTLD_NEXT search starting
// after the shim never finds libc.  Resolve explicitly from
// libc.so instead.  open/access must not even do that: libc's own
// preinit (__libc_safe_arc4random_buf) calls access()/open()
// through this shim before any constructor has run, so those are
// implemented with raw syscalls below.
template <typename T>
T Resolve(const char* name) {
    static void* libc = nullptr;
    if (!libc) {
        libc = __loader_dlopen("libc.so", RTLD_NOW,
                               reinterpret_cast<const void*>(&Resolve<T>));
    }
    if (!libc) return nullptr;
    return reinterpret_cast<T>(__loader_dlsym(
        libc, name, reinterpret_cast<const void*>(&Resolve<T>)));
}

// ---- fix-33: external DB registry + FUSE write-back ----

struct TrackedDb {
    void* db;
    char mirror[512];  // path actually opened (mirror bind leaf)
    char name[64];     // external_tvfiles.db / tvimages_database.db
};

constexpr int kMaxTrackedDbs = 16;
TrackedDb g_tracked[kMaxTrackedDbs];
pthread_mutex_t g_tracked_mutex = PTHREAD_MUTEX_INITIALIZER;
int g_fuse_log_count = 0;

void FuseLog(const char* fmt, ...) {
    if (g_fuse_log_count >= 500) return;
    ++g_fuse_log_count;
    char buf[1024];
    va_list ap;
    va_start(ap, fmt);
    std::vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    __android_log_print(ANDROID_LOG_INFO, LOG_TAG, "fix33-fuse: %s", buf);
}

// True if filename is one of the external-SD root DBs, either in
// its original form (/mnt/extSdCard/..., /storage/<uuid>/...,
// /mnt/media_rw/<uuid>/...) or already rewritten to the mirror.
bool IsExternalDbPath(const char* filename, const char* used,
                      char* name_out, size_t name_size) {
    const char* base = BaseName(filename);
    if (!base) return false;
    if (std::strcmp(base, "external_tvfiles.db") != 0 &&
        std::strcmp(base, "tvimages_database.db") != 0) {
        return false;
    }
    bool external =
        (used && std::strncmp(used, "/data/one-seg/extsdcard/", 24) == 0) ||
        std::strstr(filename, "extSdCard") != nullptr ||
        std::strncmp(filename, "/storage/", 9) == 0 ||
        std::strncmp(filename, "/mnt/media_rw/", 14) == 0 ||
        std::strncmp(filename, "/mnt/runtime/", 13) == 0 ||
        std::strncmp(filename, "/data/one-seg/extsdcard/", 24) == 0;
    if (!external) return false;
    std::snprintf(name_out, name_size, "%s", base);
    return true;
}

void TrackDb(void* db, const char* mirror, const char* name) {
    pthread_mutex_lock(&g_tracked_mutex);
    for (int i = 0; i < kMaxTrackedDbs; ++i) {
        if (g_tracked[i].db == db || g_tracked[i].db == nullptr) {
            g_tracked[i].db = db;
            std::snprintf(g_tracked[i].mirror,
                          sizeof(g_tracked[i].mirror), "%s", mirror);
            std::snprintf(g_tracked[i].name,
                          sizeof(g_tracked[i].name), "%s", name);
            pthread_mutex_unlock(&g_tracked_mutex);
            FuseLog("track db=%p mirror=%s", db, mirror);
            return;
        }
    }
    pthread_mutex_unlock(&g_tracked_mutex);
    FuseLog("track table full, db=%p mirror=%s not tracked", db, mirror);
}

// Remove and return the entry for db; false if not tracked.
bool UntrackDb(void* db, TrackedDb* out) {
    pthread_mutex_lock(&g_tracked_mutex);
    for (int i = 0; i < kMaxTrackedDbs; ++i) {
        if (g_tracked[i].db == db) {
            *out = g_tracked[i];
            g_tracked[i].db = nullptr;
            pthread_mutex_unlock(&g_tracked_mutex);
            return true;
        }
    }
    pthread_mutex_unlock(&g_tracked_mutex);
    return false;
}

bool ReadWholeFile(const char* path, char** data_out, size_t* size_out,
                   int* err_out) {
    *data_out = nullptr;
    *size_out = 0;
    int fd = (int)syscall(SYS_openat, AT_FDCWD, path,
                          O_RDONLY | O_CLOEXEC, 0);
    if (fd < 0) { *err_out = errno; return false; }
    struct stat st;
    if (fstat(fd, &st) != 0 || st.st_size <= 0 ||
        st.st_size > 16 * 1024 * 1024) {
        *err_out = errno;
        syscall(SYS_close, fd);
        return false;
    }
    size_t size = (size_t)st.st_size;
    char* data = (char*)std::malloc(size);
    if (!data) { *err_out = ENOMEM; syscall(SYS_close, fd); return false; }
    size_t got = 0;
    while (got < size) {
        ssize_t r = (ssize_t)syscall(SYS_read, fd, data + got, size - got);
        if (r < 0) {
            if (errno == EINTR) continue;
            *err_out = errno;
            std::free(data);
            syscall(SYS_close, fd);
            return false;
        }
        if (r == 0) break;
        got += (size_t)r;
    }
    syscall(SYS_close, fd);
    if (got != size) { *err_out = EIO; std::free(data); return false; }
    *data_out = data;
    *size_out = size;
    *err_out = 0;
    return true;
}

bool WriteAllFd(int fd, const char* data, size_t size) {
    size_t done = 0;
    while (done < size) {
        ssize_t r = (ssize_t)syscall(SYS_write, fd, data + done,
                                     size - done);
        if (r < 0) {
            if (errno == EINTR) continue;
            return false;
        }
        done += (size_t)r;
    }
    return true;
}

// Copy mirror DB back through the FUSE view.  Never throws the
// DB away: any failure before the in-place rewrite leaves the
// FUSE target untouched, and the target inode is preserved so
// the mirror file-bind leaf stays valid.
void FuseWriteBack(const TrackedDb& entry) {
    // Resolve the FUSE target from the /mnt/extSdCard symlink
    // (UUID is never hardcoded).
    char link_target[512];
    ssize_t n = readlink("/mnt/extSdCard", link_target,
                         sizeof(link_target) - 1);
    char fuse_path[640];
    if (n > 0) {
        link_target[n] = '\0';
        while (n > 1 && link_target[n - 1] == '/') link_target[--n] = '\0';
        std::snprintf(fuse_path, sizeof(fuse_path), "%s/%s",
                      link_target, entry.name);
    } else {
        std::snprintf(fuse_path, sizeof(fuse_path),
                      "/mnt/extSdCard/%s", entry.name);
    }

    char* data = nullptr;
    size_t size = 0;
    int err = 0;
    if (!ReadWholeFile(entry.mirror, &data, &size, &err)) {
        FuseLog("writeback abort: cannot read mirror %s errno=%d "
                "(bind leaf deleted/empty? FUSE target untouched)",
                entry.mirror, err);
        return;
    }
    static const char kSqliteMagic[] = "SQLite format 3";
    if (size < 100 ||
        std::memcmp(data, kSqliteMagic, sizeof(kSqliteMagic) - 1) != 0) {
        FuseLog("writeback abort: mirror %s size=%zu not a SQLite DB "
                "(FUSE target untouched)", entry.mirror, size);
        std::free(data);
        return;
    }

    // If the FUSE view already returns identical content, the
    // cache is fresh; skip the write.
    char* fuse_data = nullptr;
    size_t fuse_size = 0;
    int fuse_err = 0;
    if (ReadWholeFile(fuse_path, &fuse_data, &fuse_size, &fuse_err) &&
        fuse_size == size && std::memcmp(fuse_data, data, size) == 0) {
        FuseLog("writeback skip: %s already identical size=%zu",
                fuse_path, size);
        std::free(fuse_data);
        std::free(data);
        return;
    }
    std::free(fuse_data);

    // Stage in a temp file on the FUSE volume first: proves
    // FUSE write access from this process and stages the full
    // content before the target is touched.  No rename over
    // the target (that would break the mirror bind leaf).
    char tmp_path[768];
    std::snprintf(tmp_path, sizeof(tmp_path), "%s.oneseg-tmp-%d",
                  fuse_path, (int)getpid());
    int tfd = (int)syscall(SYS_openat, AT_FDCWD, tmp_path,
                           O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0666);
    if (tfd < 0) {
        FuseLog("writeback FAILED: cannot create temp %s errno=%d "
                "(SDtvService FUSE write denied? init-side watcher "
                "fallback needed)", tmp_path, errno);
        std::free(data);
        return;
    }
    bool staged = WriteAllFd(tfd, data, size);
    int stage_err = errno;
    if (staged) syscall(SYS_fsync, tfd);
    syscall(SYS_close, tfd);
    if (!staged) {
        FuseLog("writeback FAILED: temp write %s errno=%d",
                tmp_path, stage_err);
        syscall(SYS_unlinkat, AT_FDCWD, tmp_path, 0);
        std::free(data);
        return;
    }

    // In-place rewrite of the target (same inode).
    int fd = (int)syscall(SYS_openat, AT_FDCWD, fuse_path,
                          O_WRONLY | O_CLOEXEC, 0);
    if (fd < 0) {
        FuseLog("writeback FAILED: cannot open FUSE target %s errno=%d",
                fuse_path, errno);
        syscall(SYS_unlinkat, AT_FDCWD, tmp_path, 0);
        std::free(data);
        return;
    }
    size_t done = 0;
    bool ok = true;
    while (done < size) {
        ssize_t r = (ssize_t)syscall(SYS_pwrite64, fd, data + done,
                                     size - done, (off64_t)done);
        if (r < 0) {
            if (errno == EINTR) continue;
            ok = false;
            break;
        }
        done += (size_t)r;
    }
    int write_err = errno;
    if (ok && ftruncate(fd, (off_t)size) != 0) {
        ok = false;
        write_err = errno;
    }
    if (ok) syscall(SYS_fsync, fd);
    syscall(SYS_close, fd);
    syscall(SYS_unlinkat, AT_FDCWD, tmp_path, 0);
    if (!ok) {
        FuseLog("writeback FAILED: in-place write %s errno=%d "
                "done=%zu/%zu", fuse_path, write_err, done, size);
        std::free(data);
        return;
    }

    // Verify through the FUSE view.
    char* verify = nullptr;
    size_t verify_size = 0;
    int verify_err = 0;
    bool verified =
        ReadWholeFile(fuse_path, &verify, &verify_size, &verify_err) &&
        verify_size == size && std::memcmp(verify, data, size) == 0;
    FuseLog("writeback %s: %s -> %s size=%zu verify=%s errno=%d",
            verified ? "OK" : "VERIFY-FAILED", entry.mirror, fuse_path,
            size, verified ? "match" : "mismatch", verify_err);
    std::free(verify);
    std::free(data);
}

}  // namespace

extern "C" {

int open(const char* path, int flags, ...) {
    mode_t mode = 0;
    if (flags & O_CREAT) {
        va_list ap;
        va_start(ap, flags);
        mode = (mode_t)va_arg(ap, int);
        va_end(ap);
    }
    char buf[512];
    void* ra = __builtin_return_address(0);
    const char* p = MaybeRewrite("open", path, ra, buf, sizeof(buf));
    int r = (int)syscall(SYS_openat, AT_FDCWD, p, flags | O_LARGEFILE, mode);
    int e = errno;
    errno = e;
    return r;
}

int openat(int dirfd, const char* path, int flags, ...) {
    mode_t mode = 0;
    if (flags & O_CREAT) {
        va_list ap;
        va_start(ap, flags);
        mode = (mode_t)va_arg(ap, int);
        va_end(ap);
    }
    char buf[512];
    void* ra = __builtin_return_address(0);
    const char* p = path;
    if (path && path[0] == '/') {
        p = MaybeRewrite("openat", path, ra,
                         buf, sizeof(buf));
    }
    int r = (int)syscall(SYS_openat, dirfd, p, flags | O_LARGEFILE, mode);
    int e = errno;
    errno = e;
    return r;
}

int __open_2(const char* path, int flags) {
    char buf[512];
    void* ra = __builtin_return_address(0);
    const char* p = MaybeRewrite("__open_2", path, ra, buf, sizeof(buf));
    int r = (int)syscall(SYS_openat, AT_FDCWD, p, flags | O_LARGEFILE, 0);
    int e = errno;
    errno = e;
    return r;
}

FILE* fopen(const char* path, const char* mode) {
    char buf[512];
    const char* p = MaybeRewrite("fopen", path,
                                 __builtin_return_address(0), buf, sizeof(buf));
    static auto real = Resolve<FILE* (*)(const char*, const char*)>("fopen");
    if (!real) { errno = ENOSYS; return nullptr; }
    // fix-26b: libPGL opens the conversion table "rw+" (O_RDWR)
    // only to stat its size; on the ro /system that always
    // fails for uid 1000 and GL kanji conversion truncates.
    // Downgrade "+" modes to "r" for this one file only.
    if (path && mode && std::strchr(mode, '+') != nullptr) {
        const char* norm = path;
        while (norm[0] == '/' && norm[1] == '/') ++norm;
        if (std::strcmp(norm, "/system/etc/one-seg/njccp932.ctb") == 0) {
            static int log_count = 0;
            if (log_count < 20) {
                ++log_count;
                __android_log_print(ANDROID_LOG_INFO, LOG_TAG,
                    "fix26b: fopen %s mode %s -> r", path, mode);
            }
            return real(p, "r");
        }
    }
    return real(p, mode);
}

DIR* opendir(const char* path) {
    char buf[512];
    const char* p = MaybeRewrite("opendir", path,
                                 __builtin_return_address(0), buf, sizeof(buf));
    static auto real = Resolve<DIR* (*)(const char*)>("opendir");
    if (!real) { errno = ENOSYS; return nullptr; }
    return real(p);
}

int stat(const char* path, struct stat* st) {
    char buf[512];
    const char* p = MaybeRewrite("stat", path,
                                 __builtin_return_address(0), buf, sizeof(buf));
    static auto real = Resolve<int (*)(const char*, struct stat*)>("stat");
    if (!real) { errno = ENOSYS; return -1; }
    return real(p, st);
}


int statfs(const char* path, struct statfs* st) {
    char buf[512];
    const char* p = MaybeRewrite("statfs", path,
                                 __builtin_return_address(0), buf, sizeof(buf));
    static auto real = Resolve<int (*)(const char*, struct statfs*)>("statfs");
    if (!real) { errno = ENOSYS; return -1; }
    return real(p, st);
}

int access(const char* path, int mode) {
    char buf[512];
    const char* p = MaybeRewrite("access", path,
                                 __builtin_return_address(0), buf, sizeof(buf));
    return (int)syscall(SYS_faccessat, AT_FDCWD, p, mode);
}

int mkdir(const char* path, mode_t mode) {
    char buf[512];
    const char* p = MaybeRewrite("mkdir", path,
                                 __builtin_return_address(0), buf, sizeof(buf));
    int r = (int)syscall(SYS_mkdirat, AT_FDCWD, p, mode);
    // Mirror dirs must stay writable by both uid 1000 and mtv.
    if (r == 0 && p == buf) chmod(p, 0777);
    return r;
}

int unlink(const char* path) {
    char buf[512];
    const char* p = MaybeRewrite("unlink", path,
                                 __builtin_return_address(0), buf, sizeof(buf));
    return (int)syscall(SYS_unlinkat, AT_FDCWD, p, 0);
}

int remove(const char* path) {
    char buf[512];
    const char* p = MaybeRewrite("remove", path,
                                 __builtin_return_address(0), buf, sizeof(buf));
    int r = (int)syscall(SYS_unlinkat, AT_FDCWD, p, 0);
    if (r != 0 && errno == EISDIR)
        r = (int)syscall(SYS_unlinkat, AT_FDCWD, p, AT_REMOVEDIR);
    return r;
}

int rmdir(const char* path) {
    char buf[512];
    const char* p = MaybeRewrite("rmdir", path,
                                 __builtin_return_address(0), buf, sizeof(buf));
    return (int)syscall(SYS_unlinkat, AT_FDCWD, p, AT_REMOVEDIR);
}




// sqlite3_open: rewrite the DB path, forward to the real libsqlite.
int sqlite3_open(const char* filename, void** db) {
    char buf[512];
    const char* p = filename;
    if (filename && filename[0] == '/') {
        p = MaybeRewrite("sqlite3_open", filename,
                         __builtin_return_address(0), buf, sizeof(buf));
    }
    static int (*real)(const char*, void**) = nullptr;
    if (!real) {
        void* handle = __loader_dlopen("libsqlite.so", RTLD_NOW,
                                       reinterpret_cast<const void*>(&sqlite3_open));
        if (handle) {
            real = reinterpret_cast<int (*)(const char*, void**)>(
                __loader_dlsym(handle, "sqlite3_open",
                               reinterpret_cast<const void*>(&sqlite3_open)));
        }
    }
    if (!real) return 14;  // SQLITE_CANTOPEN
    int rc = real(p, db);
    // fix-33: remember external-SD DB handles so sqlite3_close
    // can write the mirror back through FUSE.
    if (rc == 0 && db && *db && filename) {
        char name[64];
        if (IsExternalDbPath(filename, p, name, sizeof(name))) {
            TrackDb(*db, p, name);
        }
    }
    return rc;
}

// fix-33: after a tracked external DB closes cleanly, refresh
// the FUSE view by writing the mirror content back through it.
// Untracked handles (mtv Java SQLite, internal DBs, ...) pass
// straight through.  The close return value is never altered.
int sqlite3_close(void* db) {
    static int (*real)(void*) = nullptr;
    if (!real) {
        void* handle = __loader_dlopen("libsqlite.so", RTLD_NOW,
                                       reinterpret_cast<const void*>(&sqlite3_close));
        if (handle) {
            real = reinterpret_cast<int (*)(void*)>(
                __loader_dlsym(handle, "sqlite3_close",
                               reinterpret_cast<const void*>(&sqlite3_close)));
        }
    }
    if (!real) return 14;  // SQLITE_CANTOPEN (should not happen)
    TrackedDb entry;
    bool tracked = db != nullptr && UntrackDb(db, &entry);
    int rc = real(db);
    if (tracked) {
        if (rc == 0) {
            FuseWriteBack(entry);
        } else {
            FuseLog("close rc=%d for %s, writeback skipped "
                    "(unfinalized statements?)", rc, entry.mirror);
            // Handle stays valid on SQLITE_BUSY; re-track so a
            // later successful close still writes back.
            if (rc == 5) TrackDb(db, entry.mirror, entry.name);
        }
    }
    return rc;
}



}  // extern "C"
