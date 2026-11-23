/*
 * Stub implementations of the legacy (LRX21V-era) Skia symbols that
 * the oneseg blobs import.
 *
 * The original libshim_oneseg_skia forwarded to the system libskia.so,
 * but Android 11 no longer builds libskia as a shared library, so
 * there is nothing left to forward to. Nine oneseg/mmb blobs link
 * Skia via DT_NEEDED libskia.so: libBMLJNI, libSDtvService,
 * libSDtvStack, libbroadcastForOneSeg_jni, libMmbStBmlMw,
 * libMmbStBmlMwPorting, libMmbStCtlMwPorting, libMmbMfMp4FwMw and
 * libmmbfcmp4mw_jni. Their DT_NEEDED entries are patched to this
 * library in the vendor repo (patchelf --replace-needed), so this
 * stub now serves all of them. None of the consumers is on the
 * live-viewing decode path in a way that needs real pixels (BML
 * data-broadcast rendering and MP4 thumbnails/metadata), so these
 * bodies intentionally do nothing and return zero/nullptr: the
 * callers keep working, only the Skia-drawn content is lost.
 *
 * The class declarations below exist only to make the compiler emit
 * the exact mangled symbol names the blobs import. The objects live
 * in the callers' own storage (sized by the legacy headers), so the
 * constructors and destructors must not touch any member: they are
 * empty on purpose.
 *
 * All methods are defined OUT OF LINE on purpose: a method defined
 * inside the class body is an inline function, and the compiler
 * emits no symbol for it in this translation unit unless it is
 * odr-used here - the first build of this stub exported only the
 * one free function for exactly that reason.
 */

#include <stddef.h>
#include <stdint.h>
#include <string.h>

typedef float SkScalar;
typedef uint32_t SkColor;

enum SkColorType {
    kUnknown_SkColorType,
    kAlpha_8_SkColorType,
    kRGB_565_SkColorType,
    kARGB_4444_SkColorType,
    kRGBA_8888_SkColorType,
    kBGRA_8888_SkColorType,
};

enum SkAlphaType {
    kIgnore_SkAlphaType,
    kOpaque_SkAlphaType,
    kPremul_SkAlphaType,
    kUnpremul_SkAlphaType,
};

struct SkRect {
    float fLeft, fTop, fRight, fBottom;
};

class SkImageInfo;
class SkColorTable;

class SkRegion {
public:
    enum Op {
        kDifference_Op,
        kIntersect_Op,
        kUnion_Op,
        kXOR_Op,
        kReverseDifference_Op,
        kReplace_Op,
    };
};

class SkTypeface {
public:
    enum Style {
        kNormal = 0,
        kBold = 1,
        kItalic = 2,
        kBoldItalic = 3,
    };
    static SkTypeface* CreateFromFile(const char*);
    static SkTypeface* CreateFromName(const char*, Style);
    static SkTypeface* CreateFromTypeface(const SkTypeface*, Style);
};

SkTypeface* SkTypeface::CreateFromFile(const char*) { return nullptr; }
SkTypeface* SkTypeface::CreateFromName(const char*, Style) { return nullptr; }
SkTypeface* SkTypeface::CreateFromTypeface(const SkTypeface*, Style) { return nullptr; }

class SkPaintOptionsAndroid {
public:
    void setLanguage(const char*);
};

void SkPaintOptionsAndroid::setLanguage(const char*) {}

class SkPaint {
public:
    enum Align {
        kLeft_Align,
        kCenter_Align,
        kRight_Align,
    };
    enum Style {
        kFill_Style,
        kStroke_Style,
        kStrokeAndFill_Style,
    };
    enum FilterLevel {
        kNone_FilterLevel,
        kLow_FilterLevel,
        kMedium_FilterLevel,
        kHigh_FilterLevel,
    };
    enum TextEncoding {
        kUTF8_TextEncoding,
        kUTF16_TextEncoding,
        kUTF32_TextEncoding,
        kGlyphID_TextEncoding,
    };
    /* Legacy (LRX21V) layout of SkPaint::FontMetrics. Callers own the
     * storage; only the first 40 bytes are cleared, which is the size
     * of the struct in the headers the blobs were built against. */
    struct FontMetrics {
        uint32_t fFlags;
        float fTop, fAscent, fDescent, fBottom, fLeading;
        float fAvgCharWidth, fXMin, fXMax, fXHeight;
    };

    SkPaint();
    SkPaint(const SkPaint&);
    ~SkPaint();

    void setColor(SkColor);
    void setARGB(uint32_t, uint32_t, uint32_t, uint32_t);
    void setStyle(Style);
    void setStrokeWidth(SkScalar);
    void setAntiAlias(bool);
    void setTextSize(SkScalar);
    void setTextAlign(Align);
    void setTextScaleX(SkScalar);
    void setTypeface(SkTypeface*);
    void setFilterLevel(FilterLevel);
    void setFakeBoldText(bool);
    void setTextEncoding(TextEncoding);
    void setPaintOptionsAndroid(const SkPaintOptionsAndroid&);

    SkScalar measureText(const void*, size_t, SkRect*, SkScalar) const;
    SkScalar getFontMetrics(FontMetrics*, SkScalar) const;
};

SkPaint::SkPaint() {}
SkPaint::SkPaint(const SkPaint&) {}
SkPaint::~SkPaint() {}

void SkPaint::setColor(SkColor) {}
void SkPaint::setARGB(uint32_t, uint32_t, uint32_t, uint32_t) {}
void SkPaint::setStyle(Style) {}
void SkPaint::setStrokeWidth(SkScalar) {}
void SkPaint::setAntiAlias(bool) {}
void SkPaint::setTextSize(SkScalar) {}
void SkPaint::setTextAlign(Align) {}
void SkPaint::setTextScaleX(SkScalar) {}
void SkPaint::setTypeface(SkTypeface*) {}
void SkPaint::setFilterLevel(FilterLevel) {}
void SkPaint::setFakeBoldText(bool) {}
void SkPaint::setTextEncoding(TextEncoding) {}
void SkPaint::setPaintOptionsAndroid(const SkPaintOptionsAndroid&) {}

SkScalar SkPaint::measureText(const void*, size_t, SkRect*, SkScalar) const { return 0; }

SkScalar SkPaint::getFontMetrics(FontMetrics* metrics, SkScalar) const {
    if (metrics != nullptr) {
        memset(metrics, 0, sizeof(*metrics));
    }
    return 0;
}

class SkBitmap {
public:
    enum Config {
        kNo_Config,
        kA1_Config,
        kA8_Config,
        kIndex8_Config,
        kRGB_565_Config,
        kARGB_4444_Config,
        kARGB_8888_Config,
    };
    class Allocator {};

    SkBitmap();
    ~SkBitmap();

    void reset();
    bool setInfo(const SkImageInfo&, size_t);
    void setConfig(Config, int, int, size_t, SkAlphaType);
    Config config() const;
    void lockPixels() const;
    void unlockPixels() const;
    bool allocPixels(Allocator*, SkColorTable*);
    void setPixels(void*, SkColorTable*);
    bool copyTo(SkBitmap*, SkColorType, Allocator*) const;
};

SkBitmap::SkBitmap() {}
SkBitmap::~SkBitmap() {}

void SkBitmap::reset() {}
bool SkBitmap::setInfo(const SkImageInfo&, size_t) { return true; }
void SkBitmap::setConfig(Config, int, int, size_t, SkAlphaType) {}
SkBitmap::Config SkBitmap::config() const { return kNo_Config; }
void SkBitmap::lockPixels() const {}
void SkBitmap::unlockPixels() const {}
bool SkBitmap::allocPixels(Allocator*, SkColorTable*) { return true; }
void SkBitmap::setPixels(void*, SkColorTable*) {}
bool SkBitmap::copyTo(SkBitmap*, SkColorType, Allocator*) const { return false; }

SkColorType SkBitmapConfigToColorType(SkBitmap::Config) {
    return kUnknown_SkColorType;
}

class SkXfermode {
public:
    enum Mode {
        kClear_Mode,
        kSrc_Mode,
        kDst_Mode,
        kSrcOver_Mode,
        kDstOver_Mode,
        kSrcIn_Mode,
        kDstIn_Mode,
        kSrcOut_Mode,
        kDstOut_Mode,
        kSrcATop_Mode,
        kDstATop_Mode,
        kXor_Mode,
    };
};

class SkCanvas {
public:
    SkCanvas(const SkBitmap&);
    virtual ~SkCanvas();

    virtual int save();
    virtual void restore();
    virtual bool clipRect(const SkRect&, SkRegion::Op, bool);
    virtual void drawColor(SkColor, SkXfermode::Mode);
    virtual void drawARGB(uint32_t, uint32_t, uint32_t, uint32_t, SkXfermode::Mode);
    virtual void drawPoint(SkScalar, SkScalar, SkColor);
    virtual void drawLine(SkScalar, SkScalar, SkScalar, SkScalar, const SkPaint&);
    /* fix-13 (oneseg18 cycle 8): the frozen BML code calls drawRect
     * ONLY through the SkCanvas vtable (slot 9, +0x24: JNI_waveFillRectPeer
     * and clearBackbitmap), never via a PLT import, so the stub must
     * provide a real vtable with drawRect at that slot. Without virtuals
     * the canvas object has no vptr at all and its first word is heap
     * content (0 for fresh allocations -> fault 0x24, tombstone_17;
     * stale heap data -> jump to heap, tombstone_14/_19). The methods
     * stay no-ops by design (see the file header); only the vtable
     * layout matters. drawRect sits between drawLine and drawText in
     * the legacy declaration order, which puts it at slot 9. */
    virtual void drawRect(const SkRect&, const SkPaint&);
    virtual void drawText(const void*, size_t, SkScalar, SkScalar, const SkPaint&);
};

SkCanvas::SkCanvas(const SkBitmap&) {}
SkCanvas::~SkCanvas() {}

int SkCanvas::save() { return 0; }
void SkCanvas::restore() {}
bool SkCanvas::clipRect(const SkRect&, SkRegion::Op, bool) { return true; }
void SkCanvas::drawColor(SkColor, SkXfermode::Mode) {}
void SkCanvas::drawARGB(uint32_t, uint32_t, uint32_t, uint32_t, SkXfermode::Mode) {}
void SkCanvas::drawPoint(SkScalar, SkScalar, SkColor) {}
void SkCanvas::drawLine(SkScalar, SkScalar, SkScalar, SkScalar, const SkPaint&) {}
void SkCanvas::drawRect(const SkRect&, const SkPaint&) {}
void SkCanvas::drawText(const void*, size_t, SkScalar, SkScalar, const SkPaint&) {}

class SkImageDecoder {
public:
    enum Mode {
        kDecodeBounds_Mode,
        kDecodePixels_Mode,
    };
    enum Format {
        kUnknown_Format,
        kBMP_Format,
        kGIF_Format,
        kICO_Format,
        kJPEG_Format,
        kPNG_Format,
        kWBMP_Format,
        kWEBP_Format,
    };
    static bool DecodeFile(const char*, SkBitmap*, SkColorType, Mode, Format*);
};

bool SkImageDecoder::DecodeFile(const char*, SkBitmap*, SkColorType, Mode, Format*) {
    return false;
}

/* fix-14 cycle 2 (oneseg19): interpose GraphicsJNI::getNativeCanvas so
 * the SkiaCanvas handed to the frozen libBMLJNI gets a vtable whose
 * slot 9 (drawRoundRect, property version) is a no-op.
 *
 * Why this hook point: cycle 1 proved the aborting call is a vtable
 * call (slot 9, +0x24) from JNI_waveRefreshScreenPeer, not a PLT
 * import, so no symbol interposition can reach it directly. The
 * canvas object itself comes from getNativeCanvas (called at
 * JNI_waveRefreshScreenPeer+0xf2, result cached in a libBMLJNI
 * global), and libBMLJNI is the only importer of that symbol.
 *
 * Why it wins the lookup: libBMLJNI DT_NEEDED lists
 * libandroid_runtime.so (position 2, the real provider) before
 * libshim_oneseg_skia.so (position 9), so a plain definition here
 * would lose the BFS local-group search. But bionic searches the
 * global group FIRST (SymbolLookupList(global, local) in
 * bionic/linker/linker_soinfo.cpp; DF_1_GLOBAL libs join the global
 * group before dependents are linked), and libandroid_runtime.so
 * has no DF_1_GLOBAL flag, so with -Wl,-z,global on this module
 * the shim's definition is found first. Same mechanism as
 * libshim_oneseg_video (operator new).
 * Collision check (cycle 2): libhwui exports 6 of this shim's
 * SkCanvas symbols, but libandroid_runtime imports none of the
 * shim's 55 dynamic symbols, and libhwui/libandroid_runtime are
 * BIND_NOW and were bound at zygote start, before this shim loads,
 * so the global flag cannot redirect already-bound framework calls.
 *
 * The no-op is diagnostic first, fix candidate second: the shim is
 * no-op by design, and a rounded rect not drawn loses only BML
 * decoration. If tombstone_21 disappears and no new blocker shows,
 * this stands as the fix (re-verified at the issue-1 pass gate).
 */

#define LOG_TAG "oneseg_shim"
#include <dlfcn.h>
#include <log/log.h>

namespace {

// Property-version drawRoundRect: (this, 6x CanvasPropertyPrimitive*,
// CanvasPropertyPaint*). ARM passes this in r0, the first three
// pointers in r1-r3, the rest on the stack; a function taking eight
// pointers and returning void matches that layout exactly.
void noopDrawRoundRect(void*, void*, void*, void*, void*, void*, void*, void*) {}

// SkiaCanvas vtable: 65 entries (260 bytes, _ZTVN7android10SkiaCanvasE).
// SkiaRecordingCanvas has the same size and the same Canvas-interface
// layout, so slot 9 is drawRoundRect (property version) for either
// dynamic type.
const int kDrawRoundRectSlot = 9;
const int kVtableEntries = 65;
const int kMaxPatchedVtables = 4;

struct PatchedVtable {
    void* orig;
    void* entries[kVtableEntries];
};

PatchedVtable g_patched[kMaxPatchedVtables];
int g_patchedCount = 0;

// Redirect one canvas object's vptr to a copy of its vtable with
// slot 9 replaced by the no-op. Only the object is touched; the
// real vtable (shared, RELRO) is never written.
void patchCanvasVtable(void* canvas) {
    void** vptr = *reinterpret_cast<void***>(canvas);
    if (vptr == nullptr) {
        ALOGW("oneseg_shim: fix14: getNativeCanvas returned canvas %p with null vptr", canvas);
        return;
    }
    for (int i = 0; i < g_patchedCount; ++i) {
        if (vptr == g_patched[i].entries) return;  // already patched
        if (vptr == g_patched[i].orig) {
            *reinterpret_cast<void***>(canvas) = g_patched[i].entries;
            return;
        }
    }
    // Sanity: slot 9 must live in libhwui (the real drawRoundRect).
    Dl_info info;
    if (dladdr(vptr[kDrawRoundRectSlot], &info) == 0 || info.dli_fname == nullptr ||
        strstr(info.dli_fname, "libhwui") == nullptr) {
        ALOGW("oneseg_shim: fix14: canvas %p slot9 %p not in libhwui (%s), NOT patching",
              canvas, vptr[kDrawRoundRectSlot],
              info.dli_fname != nullptr ? info.dli_fname : "?");
        return;
    }
    if (g_patchedCount >= kMaxPatchedVtables) {
        ALOGE("oneseg_shim: fix14: too many distinct canvas vtables");
        return;
    }
    PatchedVtable* p = &g_patched[g_patchedCount++];
    p->orig = vptr;
    memcpy(p->entries, vptr, sizeof(p->entries));
    p->entries[kDrawRoundRectSlot] = reinterpret_cast<void*>(noopDrawRoundRect);
    *reinterpret_cast<void***>(canvas) = p->entries;
    ALOGI("oneseg_shim: fix14: canvas %p vtable %p slot9 %p -> noop (copy %p)",
          canvas, vptr, vptr[kDrawRoundRectSlot], p->entries);
}

typedef void* (*GetNativeCanvasFn)(void*, void*);

GetNativeCanvasFn realGetNativeCanvas() {
    static GetNativeCanvasFn fn = nullptr;
    static bool tried = false;
    if (!tried) {
        tried = true;
        // RTLD_NOLOAD: libandroid_runtime.so is already loaded in the
        // process; RTLD_NEXT would miss it (loaded before this shim)
        // and RTLD_DEFAULT would return this shim's own definition.
        void* handle = dlopen("libandroid_runtime.so", RTLD_NOLOAD);
        if (handle != nullptr) {
            fn = reinterpret_cast<GetNativeCanvasFn>(
                dlsym(handle, "_ZN11GraphicsJNI15getNativeCanvasEP7_JNIEnvP8_jobject"));
        }
        if (fn == nullptr) {
            ALOGE("oneseg_shim: fix14: cannot resolve real getNativeCanvas: %s", dlerror());
        }
    }
    return fn;
}

}  // namespace

// GraphicsJNI::getNativeCanvas, exact mangled name the frozen
// libBMLJNI imports: _ZN11GraphicsJNI15getNativeCanvasEP7_JNIEnvP8_jobject
// (GraphicsJNI in the global namespace in the headers the blob was
// built against; the return type is not part of the mangled name).
// _JNIEnv/_jobject are the real jni.h type names, declared here so
// this TU does not need jni.h.
struct _JNIEnv;
class _jobject;

class GraphicsJNI {
public:
    static void* getNativeCanvas(_JNIEnv* env, _jobject* canvas);
};

void* GraphicsJNI::getNativeCanvas(_JNIEnv* env, _jobject* canvas) {
    GetNativeCanvasFn realFn = realGetNativeCanvas();
    if (realFn == nullptr) return nullptr;
    void* nativeCanvas = realFn(env, canvas);
    if (nativeCanvas != nullptr) {
        patchCanvasVtable(nativeCanvas);
    }
    return nativeCanvas;
}
