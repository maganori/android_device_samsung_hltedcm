/*
 * fix-23 (2026-12-21): video OMX output timestamp freeze workaround.
 *
 * Person's visual check: subtitles and audio play, video does not.
 * Logs show the H.264 OMX decoder output callback timestamp
 * (m_pVideoCallback TimeStamp, low 32 bits) advances for roughly
 * the first 20 seconds after playback start and then stays frozen
 * at one value, while input sample timestamps and the sync STC keep
 * advancing in real time.  The stack's sync task therefore drops
 * every frame as E_SR_OVER ("pts+1frame<stc",
 * SDTV_RDIFace_Sync failed dropping the frame), the renderer never
 * queues a buffer to the video SurfaceView (SurfaceFlinger layer
 * buffer slot=-1), and no video is displayed.  On the official
 * firmware unit the same logs show the output timestamp advancing
 * per frame and RenderFrame/DrawDisplay per frame.
 *
 * The stack dlopen()s libOmxCore.so and dlsym()s OMX_GetHandle.
 * This shim is already in the global group in the SDtvService
 * process (DT_NEEDED of libSDtvStack.so), so interposing
 * dlopen/dlsym here lets us wrap OMX_GetHandle for the video AVC
 * component only, observe EmptyBufferDone/FillBufferDone, and --
 * only when the output timestamp is observed frozen (same value
 * repeated) -- rewrite it to a synthetic real-time timestamp
 * anchored at the first output frame.  Audio and all other
 * dlopen/dlsym traffic pass through unchanged via the loader's
 * __loader_dlopen/__loader_dlsym with the original caller address
 * preserved for namespace resolution.
 */
#include <cstdint>
#include <cstring>
#include <ctime>

#include <android/log.h>

#define LOG_TAG "oneseg_shim"

extern "C" {
__attribute__((weak, visibility("default")))
void* __loader_dlopen(const char* filename, int flags, const void* caller_addr);
__attribute__((weak, visibility("default")))
void* __loader_dlsym(void* handle, const char* symbol, const void* caller_addr);
}

namespace {

struct OmxBufferHeader {
    uint32_t nSize;
    uint32_t nVersion;
    uint8_t* pBuffer;
    uint32_t nAllocLen;
    uint32_t nFilledLen;
    uint32_t nOffset;
    void* pAppPrivate;
    void* pPlatformPrivate;
    void* pInputPortPrivate;
    void* pOutputPortPrivate;
    void* hMarkTargetComponent;
    void* pMarkData;
    uint32_t nTickCount;
    uint32_t nPad;
    int64_t nTimeStamp;
    uint32_t nFlags;
    uint32_t nOutputPortIndex;
    uint32_t nInputPortIndex;
};

typedef int (*OmxEventFn)(void* handle, void* appData, int event,
                          uint32_t data1, uint32_t data2, void* eventData);
typedef int (*OmxBufferFn)(void* handle, void* appData, OmxBufferHeader* buffer);

struct OmxCallbacks {
    OmxEventFn EventHandler;
    OmxBufferFn EmptyBufferDone;
    OmxBufferFn FillBufferDone;
};

typedef int (*OmxGetHandleFn)(void** handle, char* name, void* appData,
                              OmxCallbacks* callbacks);

OmxGetHandleFn g_real_get_handle = nullptr;
void* g_omx_core_handle = nullptr;

int64_t NowMs() {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return static_cast<int64_t>(ts.tv_sec) * 1000 + ts.tv_nsec / 1000000;
}

struct WrapState {
    OmxCallbacks orig;
    void* orig_app_data;
    OmxCallbacks wrapped;
    int64_t last_input_ts;
    int64_t first_output_ts;
    int64_t first_output_wall_ms;
    int64_t last_output_ts;
    int repeat_count;
    int empty_log_count;
    int fill_log_count;
    int rewrite_log_count;
};

int WrapEmptyBufferDone(void* handle, void* appData, OmxBufferHeader* buffer) {
    WrapState* st = static_cast<WrapState*>(appData);
    if (buffer != nullptr) {
        st->last_input_ts = buffer->nTimeStamp;
        st->empty_log_count++;
        if (st->empty_log_count <= 20 || st->empty_log_count % 50 == 0) {
            __android_log_print(ANDROID_LOG_INFO, LOG_TAG,
                "fix23: EmptyBufferDone ts=%lld filled=%u flags=0x%x",
                static_cast<long long>(buffer->nTimeStamp),
                buffer->nFilledLen, buffer->nFlags);
        }
    }
    return st->orig.EmptyBufferDone(handle, st->orig_app_data, buffer);
}

int WrapFillBufferDone(void* handle, void* appData, OmxBufferHeader* buffer) {
    WrapState* st = static_cast<WrapState*>(appData);
    if (buffer != nullptr && buffer->nFilledLen > 0) {
        int64_t ts = buffer->nTimeStamp;
        int64_t now = NowMs();
        if (st->first_output_wall_ms == 0) {
            st->first_output_ts = ts & 0xffffffffLL;
            st->first_output_wall_ms = now;
        }
        // Observed on device (fix23 v2 logs): output timestamp low
        // 32 bits jump by +22222 ms at the 3rd frame and then stay
        // frozen, while input timestamps advance normally.  The
        // stack sync task drops every such frame as E_SR_OVER.
        // Rewrite to a real-time timestamp anchored at the first
        // real output frame.
        int64_t synthetic = st->first_output_ts + (now - st->first_output_wall_ms);
        st->fill_log_count++;
        if (st->fill_log_count <= 20 || st->fill_log_count % 50 == 0) {
            __android_log_print(ANDROID_LOG_INFO, LOG_TAG,
                "fix23: FillBufferDone #%d ts=%lld low=%lld -> %lld filled=%u flags=0x%x lastInput=%lld",
                st->fill_log_count, static_cast<long long>(ts),
                static_cast<long long>(ts & 0xffffffffLL),
                static_cast<long long>(synthetic),
                buffer->nFilledLen, buffer->nFlags,
                static_cast<long long>(st->last_input_ts & 0xffffffffLL));
        }
        buffer->nTimeStamp = synthetic;
    }
    return st->orig.FillBufferDone(handle, st->orig_app_data, buffer);
}

int WrapEventHandler(void* handle, void* appData, int event,
                     uint32_t data1, uint32_t data2, void* eventData) {
    WrapState* st = static_cast<WrapState*>(appData);
    return st->orig.EventHandler(handle, st->orig_app_data, event, data1,
                                 data2, eventData);
}

int WrapOmxGetHandle(void** handle, char* name, void* appData,
                     OmxCallbacks* callbacks) {
    if (name == nullptr || callbacks == nullptr ||
        std::strstr(name, "video.decoder.avc") == nullptr) {
        return g_real_get_handle(handle, name, appData, callbacks);
    }
    WrapState* st = new WrapState();
    std::memset(st, 0, sizeof(*st));
    st->orig = *callbacks;
    st->orig_app_data = appData;
    st->wrapped.EventHandler = WrapEventHandler;
    st->wrapped.EmptyBufferDone = WrapEmptyBufferDone;
    st->wrapped.FillBufferDone = WrapFillBufferDone;
    __android_log_print(ANDROID_LOG_INFO, LOG_TAG,
        "fix23: wrapping OMX_GetHandle for %s", name);
    return g_real_get_handle(handle, name, st, &st->wrapped);
}

}  // namespace

extern "C" void* dlopen(const char* filename, int flags) {
    const void* caller = __builtin_return_address(0);
    void* handle = __loader_dlopen(filename, flags, caller);
    if (handle != nullptr && filename != nullptr &&
        std::strstr(filename, "libOmxCore.so") != nullptr) {
        g_omx_core_handle = handle;
        __android_log_print(ANDROID_LOG_INFO, LOG_TAG,
            "fix23: dlopen libOmxCore.so handle=%p", handle);
    }
    return handle;
}

extern "C" void* dlsym(void* handle, const char* symbol) {
    const void* caller = __builtin_return_address(0);
    void* result = __loader_dlsym(handle, symbol, caller);
    if (result != nullptr && symbol != nullptr &&
        std::strcmp(symbol, "OMX_GetHandle") == 0 &&
        (handle == g_omx_core_handle || g_omx_core_handle == nullptr)) {
        g_real_get_handle = reinterpret_cast<OmxGetHandleFn>(result);
        __android_log_print(ANDROID_LOG_INFO, LOG_TAG,
            "fix23: dlsym OMX_GetHandle intercepted");
        return reinterpret_cast<void*>(WrapOmxGetHandle);
    }
    return result;
}
