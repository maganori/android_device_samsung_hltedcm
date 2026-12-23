/*
 * fix-28 (2026-12-22): one-seg frame capture conversion workaround.
 *
 * Menu "capture" sets ImgCapture state=1 in libSDtvStack.so; the
 * next decoded frame is converted to ARGB8888 and notified to the
 * framework (Command 1549).  On SC-01F the stack takes the
 * Qualcomm C2D branch (SDTV_ConvertDecodeBufferToArgbC2D): it
 * dlopen()s libC2D2.so / libgsl.so, dlsym()s the c2d and gsl
 * symbols, allocates GSL memory for the Y plane, the UV plane and
 * the ARGB target, creates a YUV source surface and an ARGB
 * target surface, then c2dDraw()s and reads the target back.
 *
 * On this LineageOS 18.1 vendor combination the real C2D path
 * always fails: dlopen/dlsym/gsl succeed, but c2dCreateSurface
 * for the YUV source returns error 3 ("Adreno-C2D:
 * c2d_surface_createYUV: invalid params"), so ClrCnvC2DInit
 * fails, the capture callback is sent with dataptr=0, and the app
 * reports "Capture Frame Timed out".
 *
 * fix-27 forced the SC-04E software branch by interposing strcmp
 * at the capture call site.  That delivered a frame, but the
 * software converter assumes the SC-04E (Exynos MFC tiled) decoder
 * layout; the SC-01F decoder output is
 * OMX_QCOM_COLOR_FormatYUV420PackedSemiPlanar32m (0x7fa30c04,
 * observed in VDecPortSetting logs), i.e. plain NV12 with
 * 128-aligned stride (384x192 Y + 384x96 UV for a 320x180 frame),
 * so the result was garbled stripes.
 *
 * fix-28 therefore fakes libC2D2.so/libgsl.so instead: OmxWrap's
 * dlopen/dlsym/dlclose interposers hand libSDtvStack.so the fake
 * implementations below (only libSDtvStack.so loads those two
 * libraries in this process).  GSL memory is plain malloc'd
 * buffers, surfaces remember their plane pointers/strides from
 * the c2dCreateSurface parameter block, and c2dDraw performs the
 * NV12 -> ARGB8888 conversion in software (BT.601 limited range,
 * nearest-neighbour if sizes differ).  The stack's own flow,
 * sizes and error handling are unchanged; strcmp is no longer
 * interposed, so the other three strcmp(model, "SC-04E") sites
 * (decoder port setting, an OMX parameter, frame-interpolation
 * buffer size) keep their SC-01F behaviour.
 */
#include <cstdarg>
#include <cstdint>
#include <cstdlib>
#include <cstring>

#include <android/log.h>

#define LOG_TAG "oneseg_shim"

namespace {

int g_log_count = 0;

void LogOnce(const char* fmt, ...) {
    if (g_log_count >= 40) return;
    ++g_log_count;
    va_list ap;
    va_start(ap, fmt);
    __android_log_vprint(ANDROID_LOG_INFO, LOG_TAG, fmt, ap);
    va_end(ap);
}

struct MemDesc {
    void* buf;
    uint32_t size;
    void* key;  // address of the stack's memdesc struct
};

MemDesc g_mems[64];

MemDesc* FindMem(void* key) {
    for (auto& m : g_mems) {
        if (m.key == key && m.buf != nullptr) return &m;
    }
    return nullptr;
}

struct Surface {
    uint32_t format;
    uint32_t width;
    uint32_t height;
    uint8_t* plane0;
    uint32_t stride0;  // bytes
    uint8_t* plane1;   // UV plane for source, nullptr for target
    uint32_t stride1;  // bytes
    bool is_target;
};

uint8_t Clamp255(int v) {
    if (v < 0) return 0;
    if (v > 255) return 255;
    return static_cast<uint8_t>(v);
}

void ConvertNv12ToArgb(const Surface* src, const Surface* dst) {
    for (uint32_t dy = 0; dy < dst->height; ++dy) {
        uint32_t sy = (dst->height == 0)
                          ? 0
                          : (dy * src->height) / dst->height;
        const uint8_t* y_row = src->plane0 + sy * src->stride0;
        const uint8_t* uv_row =
            src->plane1 + (sy / 2) * src->stride1;
        uint8_t* out = dst->plane0 + dy * dst->stride0;
        for (uint32_t dx = 0; dx < dst->width; ++dx) {
            uint32_t sx = (dst->width == 0)
                              ? 0
                              : (dx * src->width) / dst->width;
            int y = static_cast<int>(y_row[sx]) - 16;
            if (y < 0) y = 0;
            int u = static_cast<int>(uv_row[(sx & ~1u)]) - 128;
            int v = static_cast<int>(uv_row[(sx & ~1u) + 1]) - 128;
            // BT.601 limited range, fixed point x256.
            int r = (298 * y + 409 * v + 128) >> 8;
            int g = (298 * y - 100 * u - 208 * v + 128) >> 8;
            int b = (298 * y + 516 * u + 128) >> 8;
            uint8_t* px = out + dx * 4;
            // Observed on device (fix-28b): the stack/Bitmap path
            // treats the target buffer as RGBA byte order; BGRA
            // produced a readable frame with red/blue swapped
            // (blue skin), so write R,G,B,A here.
            px[0] = Clamp255(r);
            px[1] = Clamp255(g);
            px[2] = Clamp255(b);
            px[3] = 0xff;
        }
    }
}

// ---- fake gsl_* ----

int FakeGslLibraryOpen(int /*flags*/) {
    LogOnce("fix28: fake gsl_library_open");
    return 0;
}

int FakeGslLibraryClose() {
    LogOnce("fix28: fake gsl_library_close");
    return 0;
}

int FakeGslMemoryAllocPure(uint32_t size, uint32_t /*flags*/,
                           void* memdesc) {
    void* buf = std::malloc(size == 0 ? 1 : size);
    if (buf == nullptr) return -1;
    std::memset(buf, 0, size == 0 ? 1 : size);
    for (auto& m : g_mems) {
        if (m.key == nullptr) {
            m.buf = buf;
            m.size = size;
            m.key = memdesc;
            break;
        }
    }
    uint32_t* words = static_cast<uint32_t*>(memdesc);
    words[0] = static_cast<uint32_t>(reinterpret_cast<uintptr_t>(buf));
    words[1] = size;
    words[2] = 0;
    words[3] = 0;
    words[4] = 0;
    LogOnce("fix28: fake gsl_memory_alloc_pure size=%u buf=%p", size,
            buf);
    return 0;
}

int FakeGslMemoryFreePure(void* memdesc) {
    MemDesc* m = FindMem(memdesc);
    if (m != nullptr) {
        std::free(m->buf);
        m->buf = nullptr;
        m->size = 0;
        m->key = nullptr;
    }
    return 0;
}

int FakeGslMemoryWrite(void* memdesc, const void* src, uint32_t size,
                       uint32_t offset) {
    MemDesc* m = FindMem(memdesc);
    if (m == nullptr || src == nullptr) return -1;
    if (offset + size > m->size) return -1;
    std::memcpy(static_cast<uint8_t*>(m->buf) + offset, src, size);
    LogOnce("fix28: fake gsl_memory_write size=%u offset=%u", size,
            offset);
    return 0;
}

int FakeGslMemoryRead(void* memdesc, void* dst, uint32_t size) {
    MemDesc* m = FindMem(memdesc);
    if (m == nullptr || dst == nullptr) return -1;
    uint32_t n = size < m->size ? size : m->size;
    std::memcpy(dst, m->buf, n);
    LogOnce("fix28: fake gsl_memory_read size=%u", size);
    return 0;
}

int FakeGslMemoryWriteMultiple() { return 0; }
int FakeGslMemoryReadMultiple() { return 0; }

// ---- fake c2d* ----

int FakeC2dCreateSurface(uint32_t* surface_id, uint32_t type,
                         uint32_t /*arg*/, uint32_t* params) {
    if (surface_id == nullptr || params == nullptr) return 3;
    Surface* s = new Surface();
    std::memset(s, 0, sizeof(*s));
    s->format = params[0];
    s->width = params[1];
    s->height = params[2];
    s->plane0 = reinterpret_cast<uint8_t*>(
        static_cast<uintptr_t>(params[3]));
    if (type == 1) {
        // YUV source: [fmt, w, h, yMem0, yMem1, yStride,
        //               uvMem0, uvMem1, uvStride]
        s->is_target = false;
        s->stride0 = params[5];
        s->plane1 = reinterpret_cast<uint8_t*>(
            static_cast<uintptr_t>(params[6]));
        s->stride1 = params[8];
    } else {
        // ARGB target: [fmt, w, h, mem0, mem1, strideBytes]
        s->is_target = true;
        s->stride0 = params[5];
        s->plane1 = nullptr;
        s->stride1 = 0;
    }
    *surface_id =
        static_cast<uint32_t>(reinterpret_cast<uintptr_t>(s));
    LogOnce("fix28: fake c2dCreateSurface type=%u fmt=%u %ux%u "
            "stride0=%u stride1=%u plane0=%p plane1=%p",
            type, s->format, s->width, s->height, s->stride0,
            s->stride1, s->plane0, s->plane1);
    return 0;
}

int FakeC2dDestroySurface(uint32_t surface_id) {
    delete reinterpret_cast<Surface*>(
        static_cast<uintptr_t>(surface_id));
    return 0;
}

int FakeC2dDraw(uint32_t target_id, uint32_t, uint32_t, uint32_t,
                uint32_t, void* objects, int /*count*/) {
    Surface* dst = reinterpret_cast<Surface*>(
        static_cast<uintptr_t>(target_id));
    if (dst == nullptr || objects == nullptr) return -1;
    uint32_t src_id = static_cast<uint32_t*>(objects)[0];
    Surface* src = reinterpret_cast<Surface*>(
        static_cast<uintptr_t>(src_id));
    if (src == nullptr || src->plane0 == nullptr ||
        src->plane1 == nullptr || dst->plane0 == nullptr) {
        return -1;
    }
    LogOnce("fix28: fake c2dDraw src %ux%u -> dst %ux%u", src->width,
            src->height, dst->width, dst->height);
    ConvertNv12ToArgb(src, dst);
    return 0;
}

int FakeC2dFinish(uint32_t) { return 0; }
int FakeC2dFlush(uint32_t) { return 0; }
int FakeC2dUpdateSurface() { return 0; }
int FakeC2dReadSurface() { return 0; }
int FakeC2dWriteSurface() { return 0; }
int FakeC2dFillSurface() { return 0; }
int FakeC2dWaitTimestamp() { return 0; }

bool Equals(const char* s, const char* lit) {
    if (s == nullptr) return false;
    while (*lit != '\0') {
        if (*s != *lit) return false;
        ++s;
        ++lit;
    }
    return *s == '\0';
}

bool Contains(const char* s, const char* sub) {
    if (s == nullptr) return false;
    for (const char* p = s; *p != '\0'; ++p) {
        const char* a = p;
        const char* b = sub;
        while (*b != '\0' && *a == *b) {
            ++a;
            ++b;
        }
        if (*b == '\0') return true;
    }
    return false;
}

int g_c2d_handle_cookie = 0;
int g_gsl_handle_cookie = 0;

}  // namespace

extern "C" {

bool oneseg_capture_is_fake_handle(void* handle) {
    return handle == &g_c2d_handle_cookie ||
           handle == &g_gsl_handle_cookie;
}

void* oneseg_capture_fake_dlopen(const char* filename) {
    if (Contains(filename, "libC2D2.so")) {
        LogOnce("fix28: fake dlopen libC2D2.so");
        return &g_c2d_handle_cookie;
    }
    if (Contains(filename, "libgsl.so")) {
        LogOnce("fix28: fake dlopen libgsl.so");
        return &g_gsl_handle_cookie;
    }
    return nullptr;
}

void* oneseg_capture_fake_dlsym(void* handle, const char* symbol) {
    if (!oneseg_capture_is_fake_handle(handle) || symbol == nullptr) {
        return nullptr;
    }
    struct Entry {
        const char* name;
        void* fn;
    };
    static const Entry kEntries[] = {
        {"c2dCreateSurface",
         reinterpret_cast<void*>(FakeC2dCreateSurface)},
        {"c2dUpdateSurface",
         reinterpret_cast<void*>(FakeC2dUpdateSurface)},
        {"c2dReadSurface",
         reinterpret_cast<void*>(FakeC2dReadSurface)},
        {"c2dWriteSurface",
         reinterpret_cast<void*>(FakeC2dWriteSurface)},
        {"c2dFillSurface",
         reinterpret_cast<void*>(FakeC2dFillSurface)},
        {"c2dDraw", reinterpret_cast<void*>(FakeC2dDraw)},
        {"c2dFlush", reinterpret_cast<void*>(FakeC2dFlush)},
        {"c2dFinish", reinterpret_cast<void*>(FakeC2dFinish)},
        {"c2dWaitTimestamp",
         reinterpret_cast<void*>(FakeC2dWaitTimestamp)},
        {"c2dDestroySurface",
         reinterpret_cast<void*>(FakeC2dDestroySurface)},
        {"gsl_memory_alloc_pure",
         reinterpret_cast<void*>(FakeGslMemoryAllocPure)},
        {"gsl_memory_free_pure",
         reinterpret_cast<void*>(FakeGslMemoryFreePure)},
        {"gsl_memory_write",
         reinterpret_cast<void*>(FakeGslMemoryWrite)},
        {"gsl_memory_write_multiple",
         reinterpret_cast<void*>(FakeGslMemoryWriteMultiple)},
        {"gsl_memory_read",
         reinterpret_cast<void*>(FakeGslMemoryRead)},
        {"gsl_memory_read_multiple",
         reinterpret_cast<void*>(FakeGslMemoryReadMultiple)},
        {"gsl_library_open",
         reinterpret_cast<void*>(FakeGslLibraryOpen)},
        {"gsl_library_close",
         reinterpret_cast<void*>(FakeGslLibraryClose)},
    };
    for (const auto& e : kEntries) {
        if (Equals(symbol, e.name)) return e.fn;
    }
    LogOnce("fix28: fake dlsym unknown symbol %s", symbol);
    return nullptr;
}

int oneseg_capture_fake_dlclose(void* handle) {
    return oneseg_capture_is_fake_handle(handle) ? 0 : -1;
}

}  // extern "C"
