/*
 * fix-24 (2026-12-21): connect the video Surface to its producer.
 *
 * After fix-23 the renderer reaches RenderFrame, but every
 * dequeueBuffer fails with -19 (ENODEV) and SurfaceFlinger logs
 * "BufferQueue has no connected producer" for the video
 * SurfaceView layer, whose buffer slot stays -1.
 *
 * libSDtvVout.so creates the window with
 * `new android::Surface(producer, false)` and then calls
 * perform() geometry/usage/crop and dequeueBuffer() directly,
 * never NATIVE_WINDOW_API_CONNECT.  On Android 11 the Surface
 * constructor does not connect, and BufferQueueProducer::
 * dequeueBuffer returns NO_INIT when no producer is connected.
 * (Surface::lock() auto-connects for CPU rendering, which is why
 * the BML surface in the app process works.)
 *
 * Interpose the Surface constructor; when the caller is
 * libSDtvVout.so, connect with NATIVE_WINDOW_API_CPU right after
 * construction, before allocateGraphicBuffer/dequeue.  All other
 * callers pass through unchanged.
 */
#include <cstdint>
#include <cstring>
#include <dlfcn.h>

#include <android/log.h>

#define LOG_TAG "oneseg_shim"

namespace {
typedef void (*SurfaceCtorFn)(void* self, const void* producer, bool controlledByApp);
SurfaceCtorFn g_real_ctor = nullptr;

bool CallerIsVout(const void* caller) {
    Dl_info info;
    if (dladdr(caller, &info) == 0 || info.dli_fname == nullptr) {
        return false;
    }
    return std::strstr(info.dli_fname, "libSDtvVout.so") != nullptr;
}
}  // namespace

extern "C" void _ZN7android7SurfaceC1ERKNS_2spINS_22IGraphicBufferProducerEEEb(
        void* self, const void* producer, bool controlledByApp) {
    const void* caller = __builtin_return_address(0);
    if (g_real_ctor == nullptr) {
        // RTLD_NEXT does not find libgui from this shim (global
        // group ordering, observed tombstone_36), so resolve via
        // an explicit libgui handle.
        void* gui = dlopen("libgui.so", RTLD_NOW | RTLD_GLOBAL);
        if (gui != nullptr) {
            g_real_ctor = reinterpret_cast<SurfaceCtorFn>(dlsym(
                gui,
                "_ZN7android7SurfaceC1ERKNS_2spINS_22IGraphicBufferProducerEEEb"));
        }
        __android_log_print(ANDROID_LOG_INFO, LOG_TAG,
            "fix24: real Surface ctor=%p gui=%p", g_real_ctor, gui);
    }
    g_real_ctor(self, producer, controlledByApp);
    if (CallerIsVout(caller)) {
        // Call Surface::connect(api) directly by symbol; the
        // ANativeWindow perform offset in the on-device libgui
        // does not match the header layout (tombstone_37).
        typedef int (*ConnectFn)(void* self, int api);
        static ConnectFn connect_fn = nullptr;
        if (connect_fn == nullptr) {
            void* gui = dlopen("libgui.so", RTLD_NOW | RTLD_GLOBAL);
            if (gui != nullptr) {
                connect_fn = reinterpret_cast<ConnectFn>(
                    dlsym(gui, "_ZN7android7Surface7connectEi"));
            }
        }
        int err = -1;
        if (connect_fn != nullptr) {
            // NATIVE_WINDOW_API_CPU=2 (Vout locks buffers on CPU).
            err = connect_fn(self, 2);
        }
        __android_log_print(ANDROID_LOG_INFO, LOG_TAG,
            "fix24: Surface connect CPU err=%d self=%p fn=%p",
            err, self, connect_fn);
    }
}

extern "C" void _ZN7android7SurfaceC2ERKNS_2spINS_22IGraphicBufferProducerEEEb(
        void* self, const void* producer, bool controlledByApp) {
    _ZN7android7SurfaceC1ERKNS_2spINS_22IGraphicBufferProducerEEEb(
        self, producer, controlledByApp);
}
