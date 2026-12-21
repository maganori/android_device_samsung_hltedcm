/*
 * Interpose operator new for the frozen libSDtvVout.so (Android 5.0 binary).
 *
 * Its SetNativeWindow does `new android::Surface(producer, false)` with the
 * Android 5.0 sizeof(Surface) == 1784 baked in as the operator-new size,
 * but on Android 11 sizeof(Surface) is ~6160 (64 slots x 88 bytes,
 * mRemovedBuffers at offset 0x1804). The Android 11 constructor therefore
 * writes ~4.4 KB past the 1784-byte allocation, corrupting the heap.
 * Destroying the old Surface on the 2nd SET_DISPLAY then faults in
 * Surface::disconnect -> mRemovedBuffers.clear() -> RefBase::decStrong
 * (mRefs == 0, ldrex [0], tombstone_49, 2026-11-22 17:48:52).
 *
 * Grow exactly-1784 allocations to 8192 bytes. Over-allocation is harmless
 * for any other 1784-byte allocation in the process; the frozen binary
 * itself is untouched.
 *
 * fix-19 (2026-12-21): same trap in libSDtvAout.so SDTV_OpenAudio,
 * which allocates the Android 5.0 sizeof(AudioTrack) == 592 before
 * calling the constructor interposed in media/AudioTrack.cpp.
 * Android 11 sizeof(AudioTrack) is 880 (DWARF byte_size 0x370), so
 * the constructor and later methods write ~288 bytes past the
 * allocation. Grow exactly-592 allocations to 8192 as well. This
 * file owns the process's operator-new interposition (the audio
 * shim cannot also export _Znwj without one of the two losing),
 * so both sizes live here.
 *
 * fix-25 (2026-12-21): same trap for GraphicBuffer.
 * libSDtvVout.so formatGaphicBuffer allocates the Android 5.0
 * sizeof(GraphicBuffer) == 128 before calling the constructor
 * interposed in ui/GraphicBuffer.cpp, which forwards to the
 * Android 11 constructor.  Once fix-23/24 let frames reach the
 * renderer, destroying the previous GraphicBuffer faulted in
 * GraphicBuffer::~GraphicBuffer (fault addr 0x78, tombstone_38).
 * Grow exactly-128 allocations to 8192 as well; over-allocation
 * is harmless for other 128-byte allocations in the process.
 */
#include <dlfcn.h>
#include <stddef.h>
#include <stdlib.h>

#include <android/log.h>

#define LOG_TAG "oneseg_shim"

namespace {
typedef void* (*NewFn)(unsigned int);
NewFn g_real_new = nullptr;
bool g_resolving = false;
bool g_logged = false;
}  // namespace

// operator new(unsigned int), mangled name _Znwj, C linkage so the symbol
// name stays exactly _Znwj and interposes the frozen lib's reference.
extern "C" void* _Znwj(unsigned int size) {
    if (size == 1784 || size == 592 || size == 128) {
        if (!g_logged) {
            g_logged = true;
            __android_log_print(ANDROID_LOG_INFO, LOG_TAG,
                                "oneseg_shim: growing allocation %u -> 8192 (fix25)",
                                size);
        }
        size = 8192;
    }
    if (g_real_new == nullptr) {
        if (g_resolving) {
            // Re-entered while resolving (dlsym must not call operator new,
            // but be safe): fall back to malloc.
            return malloc(size);
        }
        g_resolving = true;
        g_real_new = reinterpret_cast<NewFn>(dlsym(RTLD_NEXT, "_Znwj"));
        g_resolving = false;
        if (g_real_new == nullptr) {
            return malloc(size);
        }
    }
    return g_real_new(size);
}
