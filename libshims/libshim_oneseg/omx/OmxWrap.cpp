/*
 * fix-23 (2026-12-21): video OMX output timestamp freeze workaround.
 * fix-23b (2026-12-23, code prep only, not yet deployed):
 * strip-and-restore instead of the real-time anchor rewrite.
 *
 * Root cause (2026-12-23 analysis, output-PTS report): the
 * frozen stack (libSDtvStack.so SDTVVDec_VDecWrite /
 * VDecWrite1stIframe) packs frame-info flags into bits 36-44
 * of the OMX input buffer nTimeStamp (low 32 bits = ms PTS),
 * and SDTVVDec_VideoOutProc extracts bits 36/38/40/42 from
 * the output timestamp again.  The official-firmware OMX
 * passed the 64-bit value through untouched; LineageOS 18.1
 * libOmxVdec interprets the whole value as a microsecond
 * timestamp, so the flagged first frames (upper 1024, then
 * 5120, then 0) look like a huge discontinuity and the
 * output PTS freezes (+22222 jump, then fixed), the sync
 * task drops every frame as E_SR_OVER and no video shows.
 *
 * fix-23 rewrote the output timestamp to a synthetic
 * real-time value anchored at the first frame.  That works
 * but discards the stack's own PTS/flag semantics.
 *
 * fix-23b does the principled thing: wrap the component's
 * EmptyThisBuffer, strip everything above the low 32 bits
 * before the buffer reaches OMX (saving the original
 * timestamp in a queue), and on FillBufferDone restore the
 * original timestamp (flags included) before handing the
 * buffer to the stack.  OMX then sees a plain monotonic
 * ms-PTS sequence, and VideoOutProc gets exactly the value
 * the stack packed.  Matching is by low-32 PTS (FIFO among
 * duplicates -- the first two frames share a PTS with
 * different flags); if OMX mangled the value anyway
 * (adjust_timestamp prediction), the oldest queued entry is
 * restored as a fallback.  EmptyBufferDone also restores
 * the input buffer's original timestamp before the stack
 * sees it again.  Codec-config / EOS / empty input buffers
 * are stripped but not queued (they produce no output frame).
 *
 * The stack dlopen()s libOmxCore.so and dlsym()s OMX_GetHandle.
 * This shim is already in the global group in the SDtvService
 * process (DT_NEEDED of libSDtvStack.so), so interposing
 * dlopen/dlsym here lets us wrap OMX_GetHandle for the video
 * AVC component only.  Audio and all other dlopen/dlsym
 * traffic pass through unchanged via the loader's
 * __loader_dlopen/__loader_dlsym with the original caller
 * address preserved for namespace resolution.
 */
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <pthread.h>

#include <android/log.h>

#define LOG_TAG "oneseg_shim"

extern "C" {
__attribute__((weak, visibility("default")))
void* __loader_dlopen(const char* filename, int flags, const void* caller_addr);
__attribute__((weak, visibility("default")))
void* __loader_dlsym(void* handle, const char* symbol, const void* caller_addr);
__attribute__((weak, visibility("default")))
int __loader_dlclose(void* handle);

// fix-28 capture conversion fakes (capture/CaptureConvert.cpp).
bool oneseg_capture_is_fake_handle(void* handle);
void* oneseg_capture_fake_dlopen(const char* filename);
void* oneseg_capture_fake_dlsym(void* handle, const char* symbol);
int oneseg_capture_fake_dlclose(void* handle);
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

// OMX_BUFFERFLAG_* values used here.
constexpr uint32_t kFlagEos = 0x00000001;
constexpr uint32_t kFlagCodecConfig = 0x00000080;

typedef int (*OmxEventFn)(void* handle, void* appData, int event,
                          uint32_t data1, uint32_t data2, void* eventData);
typedef int (*OmxBufferFn)(void* handle, void* appData, OmxBufferHeader* buffer);
typedef int (*OmxEmptyThisBufferFn)(void* handle, OmxBufferHeader* buffer);
typedef int (*OmxComponentDeInitFn)(void* handle);

struct OmxCallbacks {
    OmxEventFn EventHandler;
    OmxBufferFn EmptyBufferDone;
    OmxBufferFn FillBufferDone;
};

typedef int (*OmxGetHandleFn)(void** handle, char* name, void* appData,
                              OmxCallbacks* callbacks);

// OMX_COMPONENTTYPE layout (OMX_Component.h, 32-bit): header
// fields then the function table.  Only EmptyThisBuffer is
// wrapped; the rest are opaque placeholders.
struct OmxComponentType {
    uint32_t nSize;
    uint32_t nVersion;
    void* pComponentPrivate;
    void* pApplicationPrivate;
    void* GetComponentVersion;
    void* SendCommand;
    void* GetParameter;
    void* SetParameter;
    void* GetConfig;
    void* SetConfig;
    void* GetExtensionIndex;
    void* GetState;
    void* ComponentTunnelRequest;
    void* UseBuffer;
    void* AllocateBuffer;
    void* FreeBuffer;
    OmxEmptyThisBufferFn EmptyThisBuffer;
    void* FillThisBuffer;
    void* SetCallbacks;
    OmxComponentDeInitFn ComponentDeInit;
    void* UseEGLImage;
    void* ComponentRoleEnum;
};

static_assert(offsetof(OmxComponentType, EmptyThisBuffer) == 64,
              "OMX_COMPONENTTYPE layout changed");

OmxGetHandleFn g_real_get_handle = nullptr;
typedef int (*OmxFreeHandleFn)(void* handle);
OmxFreeHandleFn g_real_free_handle = nullptr;
void* g_omx_core_handle = nullptr;

constexpr int kQueueSize = 128;
constexpr int kMaxStates = 32;

struct WrapState {
    OmxCallbacks orig;
    void* orig_app_data;
    OmxCallbacks wrapped;
    void* handle;
    OmxEmptyThisBufferFn orig_empty_this;
    OmxComponentDeInitFn orig_deinit;
    pthread_mutex_t mutex;
    // Saved original input timestamps awaiting their output frame.
    int64_t queue[kQueueSize];
    int queue_head;  // oldest entry
    int queue_count;
    // Input buffers in flight, for EmptyBufferDone restore.
    struct InFlight { OmxBufferHeader* buffer; int64_t ts; };
    InFlight in_flight[kQueueSize];
    int in_flight_count;
    int empty_this_log_count;
    int empty_done_log_count;
    int fill_log_count;
    int fallback_count;
    int dropped_count;
};

WrapState* g_states[kMaxStates];
pthread_mutex_t g_states_mutex = PTHREAD_MUTEX_INITIALIZER;

WrapState* FindState(void* handle) {
    pthread_mutex_lock(&g_states_mutex);
    WrapState* found = nullptr;
    for (int i = 0; i < kMaxStates; ++i) {
        if (g_states[i] && g_states[i]->handle == handle) {
            found = g_states[i];
            break;
        }
    }
    pthread_mutex_unlock(&g_states_mutex);
    return found;
}

bool RegisterState(WrapState* st) {
    pthread_mutex_lock(&g_states_mutex);
    for (int i = 0; i < kMaxStates; ++i) {
        if (!g_states[i] || g_states[i]->handle == st->handle) {
            g_states[i] = st;
            pthread_mutex_unlock(&g_states_mutex);
            return true;
        }
    }
    pthread_mutex_unlock(&g_states_mutex);
    __android_log_print(ANDROID_LOG_WARN, LOG_TAG,
        "fix23b: state table full, handle=%p not registered", st->handle);
    return false;
}

void UnregisterState(WrapState* st) {
    pthread_mutex_lock(&g_states_mutex);
    for (int i = 0; i < kMaxStates; ++i) {
        if (g_states[i] == st) g_states[i] = nullptr;
    }
    pthread_mutex_unlock(&g_states_mutex);
}

// Caller holds st->mutex.
void QueuePush(WrapState* st, int64_t ts) {
    if (st->queue_count == kQueueSize) {
        st->queue_head = (st->queue_head + 1) % kQueueSize;
        --st->queue_count;
        ++st->dropped_count;
    }
    st->queue[(st->queue_head + st->queue_count) % kQueueSize] = ts;
    ++st->queue_count;
}

// Caller holds st->mutex.  Removes and returns the entry whose
// low 32 bits match (FIFO among duplicates).  If none matches
// but the queue is non-empty, removes the oldest entry and
// sets *fallback (OMX mangled the timestamp).  Returns false
// only when the queue is empty.
bool QueueTake(WrapState* st, uint32_t low, int64_t* ts_out,
               bool* fallback) {
    *fallback = false;
    for (int i = 0; i < st->queue_count; ++i) {
        int idx = (st->queue_head + i) % kQueueSize;
        if ((uint32_t)(st->queue[idx] & 0xffffffffLL) == low) {
            *ts_out = st->queue[idx];
            // Compact: shift newer entries over the taken slot.
            for (int j = i; j + 1 < st->queue_count; ++j) {
                st->queue[(st->queue_head + j) % kQueueSize] =
                    st->queue[(st->queue_head + j + 1) % kQueueSize];
            }
            --st->queue_count;
            return true;
        }
    }
    if (st->queue_count > 0) {
        *ts_out = st->queue[st->queue_head];
        st->queue_head = (st->queue_head + 1) % kQueueSize;
        --st->queue_count;
        *fallback = true;
        ++st->fallback_count;
        return true;
    }
    return false;
}

int WrapEmptyThisBuffer(void* handle, OmxBufferHeader* buffer) {
    WrapState* st = FindState(handle);
    if (!st || !st->orig_empty_this) {
        __android_log_print(ANDROID_LOG_WARN, LOG_TAG,
            "fix23b: EmptyThisBuffer for unknown handle=%p", handle);
        return -1;  // OMX_ErrorUndefined; should not happen
    }
    if (buffer != nullptr) {
        int64_t orig_ts = buffer->nTimeStamp;
        bool queue_it = buffer->nFilledLen > 0 &&
                        !(buffer->nFlags & kFlagCodecConfig) &&
                        !(buffer->nFlags & kFlagEos);
        pthread_mutex_lock(&st->mutex);
        if (queue_it) QueuePush(st, orig_ts);
        if (st->in_flight_count < kQueueSize) {
            st->in_flight[st->in_flight_count].buffer = buffer;
            st->in_flight[st->in_flight_count].ts = orig_ts;
            ++st->in_flight_count;
        }
        int log_no = ++st->empty_this_log_count;
        pthread_mutex_unlock(&st->mutex);
        // OMX sees only the plain ms PTS.
        buffer->nTimeStamp = orig_ts & 0xffffffffLL;
        if (log_no <= 20 || log_no % 50 == 0) {
            __android_log_print(ANDROID_LOG_INFO, LOG_TAG,
                "fix23b: EmptyThisBuffer #%d ts=%lld -> %lld filled=%u flags=0x%x queued=%d",
                log_no, static_cast<long long>(orig_ts),
                static_cast<long long>(buffer->nTimeStamp),
                buffer->nFilledLen, buffer->nFlags, queue_it ? 1 : 0);
        }
    }
    return st->orig_empty_this(handle, buffer);
}

int WrapEmptyBufferDone(void* handle, void* appData, OmxBufferHeader* buffer) {
    WrapState* st = static_cast<WrapState*>(appData);
    if (buffer != nullptr) {
        pthread_mutex_lock(&st->mutex);
        for (int i = 0; i < st->in_flight_count; ++i) {
            if (st->in_flight[i].buffer == buffer) {
                buffer->nTimeStamp = st->in_flight[i].ts;
                st->in_flight[i] = st->in_flight[st->in_flight_count - 1];
                --st->in_flight_count;
                break;
            }
        }
        int log_no = ++st->empty_done_log_count;
        pthread_mutex_unlock(&st->mutex);
        if (log_no <= 20 || log_no % 50 == 0) {
            __android_log_print(ANDROID_LOG_INFO, LOG_TAG,
                "fix23b: EmptyBufferDone #%d ts=%lld filled=%u flags=0x%x",
                log_no, static_cast<long long>(buffer->nTimeStamp),
                buffer->nFilledLen, buffer->nFlags);
        }
    }
    return st->orig.EmptyBufferDone(handle, st->orig_app_data, buffer);
}

int WrapFillBufferDone(void* handle, void* appData, OmxBufferHeader* buffer) {
    WrapState* st = static_cast<WrapState*>(appData);
    if (buffer != nullptr && buffer->nFilledLen > 0) {
        int64_t omx_ts = buffer->nTimeStamp;
        int64_t restored = omx_ts;
        bool fallback = false;
        bool matched = false;
        pthread_mutex_lock(&st->mutex);
        matched = QueueTake(st, (uint32_t)(omx_ts & 0xffffffffLL),
                            &restored, &fallback);
        int log_no = ++st->fill_log_count;
        int queue_left = st->queue_count;
        pthread_mutex_unlock(&st->mutex);
        if (matched) {
            // Hand the stack exactly what it packed: low-32 ms
            // PTS plus the frame-info flags in bits 36-44.
            buffer->nTimeStamp = restored;
        }
        if (log_no <= 20 || log_no % 50 == 0 || !matched || fallback) {
            __android_log_print(ANDROID_LOG_INFO, LOG_TAG,
                "fix23b: FillBufferDone #%d omx_ts=%lld -> %lld filled=%u flags=0x%x matched=%d fallback=%d queue=%d",
                log_no, static_cast<long long>(omx_ts),
                static_cast<long long>(buffer->nTimeStamp),
                buffer->nFilledLen, buffer->nFlags,
                matched ? 1 : 0, fallback ? 1 : 0, queue_left);
        }
    }
    return st->orig.FillBufferDone(handle, st->orig_app_data, buffer);
}

int WrapEventHandler(void* handle, void* appData, int event,
                     uint32_t data1, uint32_t data2, void* eventData) {
    WrapState* st = static_cast<WrapState*>(appData);
    return st->orig.EventHandler(handle, st->orig_app_data, event, data1,
                                 data2, eventData);
}

int WrapComponentDeInit(void* handle) {
    WrapState* st = FindState(handle);
    if (!st || !st->orig_deinit) {
        __android_log_print(ANDROID_LOG_WARN, LOG_TAG,
            "fix23b: ComponentDeInit for unknown handle=%p", handle);
        return -1;
    }
    OmxComponentDeInitFn orig = st->orig_deinit;
    int rc = orig(handle);
    UnregisterState(st);
    __android_log_print(ANDROID_LOG_INFO, LOG_TAG,
        "fix23b: ComponentDeInit handle=%p rc=%d, state unregistered",
        handle, rc);
    delete st;
    return rc;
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
    // st is memset to 0, which is PTHREAD_MUTEX_INITIALIZER on bionic.
    __android_log_print(ANDROID_LOG_INFO, LOG_TAG,
        "fix23b: wrapping OMX_GetHandle for %s", name);
    int rc = g_real_get_handle(handle, name, st, &st->wrapped);
    if (rc == 0 && handle != nullptr && *handle != nullptr) {
        st->handle = *handle;
        OmxComponentType* comp =
            static_cast<OmxComponentType*>(*handle);
        if (comp->EmptyThisBuffer != nullptr &&
            comp->EmptyThisBuffer != WrapEmptyThisBuffer) {
            st->orig_empty_this = comp->EmptyThisBuffer;
            st->orig_deinit = comp->ComponentDeInit;
            if (RegisterState(st)) {
                comp->EmptyThisBuffer = WrapEmptyThisBuffer;
                if (comp->ComponentDeInit != nullptr &&
                    comp->ComponentDeInit != WrapComponentDeInit) {
                    comp->ComponentDeInit = WrapComponentDeInit;
                }
                __android_log_print(ANDROID_LOG_INFO, LOG_TAG,
                    "fix23b: EmptyThisBuffer wrapped handle=%p orig=%p",
                    st->handle,
                    reinterpret_cast<void*>(st->orig_empty_this));
            } else {
                // Safety valve: do not replace EmptyThisBuffer if we
                // cannot look the state up again.  Passing buffers
                // through untouched may revive the PTS freeze, but
                // rejecting every frame is strictly worse.  st is
                // intentionally leaked: wrapped callbacks still use
                // it as appData.
                __android_log_print(ANDROID_LOG_WARN, LOG_TAG,
                    "fix23b: not wrapping EmptyThisBuffer handle=%p (table full)",
                    st->handle);
            }
        } else {
            __android_log_print(ANDROID_LOG_WARN, LOG_TAG,
                "fix23b: EmptyThisBuffer not wrappable handle=%p fn=%p",
                st->handle,
                reinterpret_cast<void*>(comp->EmptyThisBuffer));
        }
    }
    return rc;
}

int WrapOmxFreeHandle(void* handle) {
    int rc = g_real_free_handle(handle);
    // Re-look-up after the call: FreeHandle may internally run
    // ComponentDeInit, whose wrapper already unregistered and
    // freed the state.
    WrapState* st = FindState(handle);
    if (st) {
        UnregisterState(st);
        __android_log_print(ANDROID_LOG_INFO, LOG_TAG,
            "fix23b: OMX_FreeHandle handle=%p rc=%d, state unregistered",
            handle, rc);
        delete st;
    }
    return rc;
}

}  // namespace

extern "C" void* dlopen(const char* filename, int flags) {
    // fix-28: hand libSDtvStack.so fake libC2D2.so/libgsl.so so its
    // capture conversion runs in software (see CaptureConvert.cpp).
    if (void* fake = oneseg_capture_fake_dlopen(filename)) {
        return fake;
    }
    const void* caller = __builtin_return_address(0);
    void* handle = __loader_dlopen(filename, flags, caller);
    if (handle != nullptr && filename != nullptr &&
        std::strstr(filename, "libOmxCore.so") != nullptr) {
        g_omx_core_handle = handle;
        __android_log_print(ANDROID_LOG_INFO, LOG_TAG,
            "fix23b: dlopen libOmxCore.so handle=%p", handle);
    }
    return handle;
}

extern "C" void* dlsym(void* handle, const char* symbol) {
    if (oneseg_capture_is_fake_handle(handle)) {
        return oneseg_capture_fake_dlsym(handle, symbol);
    }
    const void* caller = __builtin_return_address(0);
    void* result = __loader_dlsym(handle, symbol, caller);
    if (result != nullptr && symbol != nullptr &&
        std::strcmp(symbol, "OMX_GetHandle") == 0 &&
        (handle == g_omx_core_handle || g_omx_core_handle == nullptr)) {
        g_real_get_handle = reinterpret_cast<OmxGetHandleFn>(result);
        __android_log_print(ANDROID_LOG_INFO, LOG_TAG,
            "fix23b: dlsym OMX_GetHandle intercepted");
        return reinterpret_cast<void*>(WrapOmxGetHandle);
    }
    if (result != nullptr && symbol != nullptr &&
        std::strcmp(symbol, "OMX_FreeHandle") == 0 &&
        (handle == g_omx_core_handle || g_omx_core_handle == nullptr)) {
        g_real_free_handle = reinterpret_cast<OmxFreeHandleFn>(result);
        __android_log_print(ANDROID_LOG_INFO, LOG_TAG,
            "fix23b: dlsym OMX_FreeHandle intercepted");
        return reinterpret_cast<void*>(WrapOmxFreeHandle);
    }
    return result;
}

extern "C" int dlclose(void* handle) {
    if (oneseg_capture_is_fake_handle(handle)) {
        return oneseg_capture_fake_dlclose(handle);
    }
    return __loader_dlclose(handle);
}
