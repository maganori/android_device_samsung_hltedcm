/*
 * fix-26 (2026-12-21): hybrid ARIB -> UTF-8 conversion.
 * fix-26b (2026-12-23, code prep only, not yet deployed):
 * hybrid retired; frozen converter used as designed.
 *
 * Scanned channel names arrived truncated (NHK / NHKE / TV)
 * inside SDtvService, so fix-26 interposed the converter and
 * converted GL kanji (JIS X 0208 pairs) with a shim-side JIS
 * table, delegating the rest to the frozen converter.  That
 * restored scan registration and is proven on device.
 *
 * Root cause found 2026-12-23 (fix26-rootcause-20261223):
 * the frozen converter loads /system/etc/one-seg/njccp932.ctb
 * lazily, but libPGL secatsc_FmOpenFile opens it "rw+"
 * (O_RDWR) just to get its size.  /system is mounted ro and
 * SDtvService runs as uid 1000 without write permission, so
 * the open always failed, SEC_CodeConvert returned -3, and
 * GL kanji conversion produced NUL (truncation).  In
 * isolation (root + rw remount) it converted fully, which is
 * why it looked like process-global state.
 *
 * fix-26b therefore fixes the open instead of the conversion:
 * PathRedirect.cpp downgrades fopen mode "+" -> "r" for
 * njccp932.ctb only, and this file no longer converts
 * anything itself -- it forwards every call to the frozen
 * OneSegPGL_ConvertARIBtoUTF8 unchanged (mutex-serialized,
 * as before) and only logs the first results so the
 * deployment verification can confirm full channel names.
 * JisX0208Table.h is removed from the tree (backup in
 * ~/sc01f-maru-work/code-prep-20261223-fuse-fix23-fix26/).
 * Rollback: restore the hybrid AribConvert.cpp +
 * JisX0208Table.h from that backup and rebuild the shim;
 * the fopen downgrade is harmless to keep either way.
 */
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <dlfcn.h>
#include <pthread.h>
#include <android/log.h>

#define LOG_TAG "oneseg_shim"

typedef int (*ConvertFn)(void*, const char*, int);

static ConvertFn realConvert() {
    static ConvertFn fn = nullptr;
    if (!fn) {
        void* h = dlopen("libonesegutils.so", RTLD_NOW | RTLD_LOCAL);
        if (h) fn = (ConvertFn)dlsym(h, "OneSegPGL_ConvertARIBtoUTF8");
    }
    return fn;
}

extern "C" int OneSegPGL_ConvertARIBtoUTF8(void* out, const char* in, int len) {
    static pthread_mutex_t mutex = PTHREAD_MUTEX_INITIALIZER;
    ConvertFn real = realConvert();
    if (!real) return 0;
    pthread_mutex_lock(&mutex);
    int ret = real(out, in, len);
    pthread_mutex_unlock(&mutex);
    static int count = 0;
    if (count < 50 && len > 0 && len <= 64) {
        ++count;
        __android_log_print(ANDROID_LOG_INFO, LOG_TAG,
            "fix26b: frozen ConvertARIB len=%d ret=%d out=[%s]",
            len, ret,
            (out && *(char**)out) ? *(char**)out : "(null)");
    }
    return ret;
}
