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
    SkTypeface* setTypeface(SkTypeface*);
    void setFilterLevel(FilterLevel);
    void setFakeBoldText(bool);
    void setTextEncoding(TextEncoding);
    void setPaintOptionsAndroid(const SkPaintOptionsAndroid&);

    SkScalar measureText(const void*, size_t, SkRect*, SkScalar) const;
    SkScalar getFontMetrics(FontMetrics*, SkScalar) const;
};

// fix-22 (tombstone_33): legacy SkPaint is 88 bytes in the blobs'
// headers (BMLFont::getPaint allocates exactly that). The empty
// ctor left the storage uninitialized; zero it so no field reads
// as garbage. Copy copies the full legacy object.
SkPaint::SkPaint() { memset(this, 0, 88); }
SkPaint::SkPaint(const SkPaint& other) { memcpy(this, &other, 88); }
SkPaint::~SkPaint() {}

void SkPaint::setColor(SkColor) {}
void SkPaint::setARGB(uint32_t, uint32_t, uint32_t, uint32_t) {}
void SkPaint::setStyle(Style) {}
void SkPaint::setStrokeWidth(SkScalar) {}
void SkPaint::setAntiAlias(bool) {}
void SkPaint::setTextSize(SkScalar) {}
void SkPaint::setTextAlign(Align) {}
void SkPaint::setTextScaleX(SkScalar) {}
// fix-22 (tombstone_33): legacy SkPaint::setTypeface returns the
// previous typeface, and BMLFont::getPaint SkSafeUnref()s that
// return value. The void stub left r0 holding the paint pointer,
// so the unref decremented paint+4 and called through a garbage
// vptr (fault 0xffff215b). Return nullptr: unref(nullptr) is a
// no-op, and the stub never holds a real typeface.
SkTypeface* SkPaint::setTypeface(SkTypeface*) { return nullptr; }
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

/* fix-15 (2026-12-21, tombstone_23): diagnostic logger for the
 * padding vtable slots below. Defined in the fix-14/15 section at
 * the bottom of this file, where ALOG is available. */
void onesegShimCanvasPadLog(int slot);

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
    /* fix-15 (2026-12-21, tombstone_23): padding virtuals, slots
     * 11..63. The frozen BML code calls SkCanvas methods ONLY
     * through the vtable, using the legacy (LRX21V) declaration
     * order, which has far more virtuals than the 11 slots
     * declared above (dtor x2, save, restore, clipRect, drawColor,
     * drawARGB, drawPoint, drawLine, drawRect=9, drawText=10).
     * JNI_waveBitBltPeer called slot 14 (+0x38) on a stub canvas;
     * with only 11 entries that read past the end of this vtable
     * into adjacent .rodata (value 0x7ec) and jumped there.
     * These padding entries make every slot up to 63 a real
     * function that logs its slot number (once) and returns 0.
     * Adding virtuals after drawText does not move any existing
     * slot and does not change the object layout (still just a
     * vptr), so caller-owned storage stays valid. The generic
     * (void*, void*, void*, void*) signature is register-compatible
     * with the legacy draw* methods for a no-op: extra stack
     * arguments are ignored by the callee under AAPCS, and a 0
     * return in r0 satisfies void/bool/int/pointer returns.
     * Which legacy method each slot is can be identified from the
     * log line plus the call site, then given a proper name and
     * signature in a later fix. */
    virtual void* onesegPad11(void*, void*, void*, void*);
    virtual void* onesegPad12(void*, void*, void*, void*);
    virtual void* onesegPad13(void*, void*, void*, void*);
    virtual void* onesegPad14(void*, void*, void*, void*);
    virtual void* onesegPad15(void*, void*, void*, void*);
    virtual void* onesegPad16(void*, void*, void*, void*);
    virtual void* onesegPad17(void*, void*, void*, void*);
    virtual void* onesegPad18(void*, void*, void*, void*);
    virtual void* onesegPad19(void*, void*, void*, void*);
    virtual void* onesegPad20(void*, void*, void*, void*);
    virtual void* onesegPad21(void*, void*, void*, void*);
    virtual void* onesegPad22(void*, void*, void*, void*);
    virtual void* onesegPad23(void*, void*, void*, void*);
    virtual void* onesegPad24(void*, void*, void*, void*);
    virtual void* onesegPad25(void*, void*, void*, void*);
    virtual void* onesegPad26(void*, void*, void*, void*);
    virtual void* onesegPad27(void*, void*, void*, void*);
    virtual void* onesegPad28(void*, void*, void*, void*);
    virtual void* onesegPad29(void*, void*, void*, void*);
    virtual void* onesegPad30(void*, void*, void*, void*);
    virtual void* onesegPad31(void*, void*, void*, void*);
    virtual void* onesegPad32(void*, void*, void*, void*);
    virtual void* onesegPad33(void*, void*, void*, void*);
    virtual void* onesegPad34(void*, void*, void*, void*);
    virtual void* onesegPad35(void*, void*, void*, void*);
    virtual void* onesegPad36(void*, void*, void*, void*);
    virtual void* onesegPad37(void*, void*, void*, void*);
    virtual void* onesegPad38(void*, void*, void*, void*);
    virtual void* onesegPad39(void*, void*, void*, void*);
    virtual void* onesegPad40(void*, void*, void*, void*);
    virtual void* onesegPad41(void*, void*, void*, void*);
    virtual void* onesegPad42(void*, void*, void*, void*);
    virtual void* onesegPad43(void*, void*, void*, void*);
    virtual void* onesegPad44(void*, void*, void*, void*);
    virtual void* onesegPad45(void*, void*, void*, void*);
    virtual void* onesegPad46(void*, void*, void*, void*);
    virtual void* onesegPad47(void*, void*, void*, void*);
    virtual void* onesegPad48(void*, void*, void*, void*);
    virtual void* onesegPad49(void*, void*, void*, void*);
    virtual void* onesegPad50(void*, void*, void*, void*);
    virtual void* onesegPad51(void*, void*, void*, void*);
    virtual void* onesegPad52(void*, void*, void*, void*);
    virtual void* onesegPad53(void*, void*, void*, void*);
    virtual void* onesegPad54(void*, void*, void*, void*);
    virtual void* onesegPad55(void*, void*, void*, void*);
    virtual void* onesegPad56(void*, void*, void*, void*);
    virtual void* onesegPad57(void*, void*, void*, void*);
    virtual void* onesegPad58(void*, void*, void*, void*);
    virtual void* onesegPad59(void*, void*, void*, void*);
    virtual void* onesegPad60(void*, void*, void*, void*);
    virtual void* onesegPad61(void*, void*, void*, void*);
    virtual void* onesegPad62(void*, void*, void*, void*);
    virtual void* onesegPad63(void*, void*, void*, void*);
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

/* fix-15: padding slot bodies (see declaration comment). */
void* SkCanvas::onesegPad11(void*, void*, void*, void*) { onesegShimCanvasPadLog(11); return nullptr; }
void* SkCanvas::onesegPad12(void*, void*, void*, void*) { onesegShimCanvasPadLog(12); return nullptr; }
void* SkCanvas::onesegPad13(void*, void*, void*, void*) { onesegShimCanvasPadLog(13); return nullptr; }
void* SkCanvas::onesegPad14(void*, void*, void*, void*) { onesegShimCanvasPadLog(14); return nullptr; }
void* SkCanvas::onesegPad15(void*, void*, void*, void*) { onesegShimCanvasPadLog(15); return nullptr; }
void* SkCanvas::onesegPad16(void*, void*, void*, void*) { onesegShimCanvasPadLog(16); return nullptr; }
void* SkCanvas::onesegPad17(void*, void*, void*, void*) { onesegShimCanvasPadLog(17); return nullptr; }
void* SkCanvas::onesegPad18(void*, void*, void*, void*) { onesegShimCanvasPadLog(18); return nullptr; }
void* SkCanvas::onesegPad19(void*, void*, void*, void*) { onesegShimCanvasPadLog(19); return nullptr; }
void* SkCanvas::onesegPad20(void*, void*, void*, void*) { onesegShimCanvasPadLog(20); return nullptr; }
void* SkCanvas::onesegPad21(void*, void*, void*, void*) { onesegShimCanvasPadLog(21); return nullptr; }
void* SkCanvas::onesegPad22(void*, void*, void*, void*) { onesegShimCanvasPadLog(22); return nullptr; }
void* SkCanvas::onesegPad23(void*, void*, void*, void*) { onesegShimCanvasPadLog(23); return nullptr; }
void* SkCanvas::onesegPad24(void*, void*, void*, void*) { onesegShimCanvasPadLog(24); return nullptr; }
void* SkCanvas::onesegPad25(void*, void*, void*, void*) { onesegShimCanvasPadLog(25); return nullptr; }
void* SkCanvas::onesegPad26(void*, void*, void*, void*) { onesegShimCanvasPadLog(26); return nullptr; }
void* SkCanvas::onesegPad27(void*, void*, void*, void*) { onesegShimCanvasPadLog(27); return nullptr; }
void* SkCanvas::onesegPad28(void*, void*, void*, void*) { onesegShimCanvasPadLog(28); return nullptr; }
void* SkCanvas::onesegPad29(void*, void*, void*, void*) { onesegShimCanvasPadLog(29); return nullptr; }
void* SkCanvas::onesegPad30(void*, void*, void*, void*) { onesegShimCanvasPadLog(30); return nullptr; }
void* SkCanvas::onesegPad31(void*, void*, void*, void*) { onesegShimCanvasPadLog(31); return nullptr; }
void* SkCanvas::onesegPad32(void*, void*, void*, void*) { onesegShimCanvasPadLog(32); return nullptr; }
void* SkCanvas::onesegPad33(void*, void*, void*, void*) { onesegShimCanvasPadLog(33); return nullptr; }
void* SkCanvas::onesegPad34(void*, void*, void*, void*) { onesegShimCanvasPadLog(34); return nullptr; }
void* SkCanvas::onesegPad35(void*, void*, void*, void*) { onesegShimCanvasPadLog(35); return nullptr; }
void* SkCanvas::onesegPad36(void*, void*, void*, void*) { onesegShimCanvasPadLog(36); return nullptr; }
void* SkCanvas::onesegPad37(void*, void*, void*, void*) { onesegShimCanvasPadLog(37); return nullptr; }
void* SkCanvas::onesegPad38(void*, void*, void*, void*) { onesegShimCanvasPadLog(38); return nullptr; }
void* SkCanvas::onesegPad39(void*, void*, void*, void*) { onesegShimCanvasPadLog(39); return nullptr; }
void* SkCanvas::onesegPad40(void*, void*, void*, void*) { onesegShimCanvasPadLog(40); return nullptr; }
void* SkCanvas::onesegPad41(void*, void*, void*, void*) { onesegShimCanvasPadLog(41); return nullptr; }
void* SkCanvas::onesegPad42(void*, void*, void*, void*) { onesegShimCanvasPadLog(42); return nullptr; }
void* SkCanvas::onesegPad43(void*, void*, void*, void*) { onesegShimCanvasPadLog(43); return nullptr; }
void* SkCanvas::onesegPad44(void*, void*, void*, void*) { onesegShimCanvasPadLog(44); return nullptr; }
void* SkCanvas::onesegPad45(void*, void*, void*, void*) { onesegShimCanvasPadLog(45); return nullptr; }
void* SkCanvas::onesegPad46(void*, void*, void*, void*) { onesegShimCanvasPadLog(46); return nullptr; }
void* SkCanvas::onesegPad47(void*, void*, void*, void*) { onesegShimCanvasPadLog(47); return nullptr; }
void* SkCanvas::onesegPad48(void*, void*, void*, void*) { onesegShimCanvasPadLog(48); return nullptr; }
void* SkCanvas::onesegPad49(void*, void*, void*, void*) { onesegShimCanvasPadLog(49); return nullptr; }
void* SkCanvas::onesegPad50(void*, void*, void*, void*) { onesegShimCanvasPadLog(50); return nullptr; }
void* SkCanvas::onesegPad51(void*, void*, void*, void*) { onesegShimCanvasPadLog(51); return nullptr; }
void* SkCanvas::onesegPad52(void*, void*, void*, void*) { onesegShimCanvasPadLog(52); return nullptr; }
void* SkCanvas::onesegPad53(void*, void*, void*, void*) { onesegShimCanvasPadLog(53); return nullptr; }
void* SkCanvas::onesegPad54(void*, void*, void*, void*) { onesegShimCanvasPadLog(54); return nullptr; }
void* SkCanvas::onesegPad55(void*, void*, void*, void*) { onesegShimCanvasPadLog(55); return nullptr; }
void* SkCanvas::onesegPad56(void*, void*, void*, void*) { onesegShimCanvasPadLog(56); return nullptr; }
void* SkCanvas::onesegPad57(void*, void*, void*, void*) { onesegShimCanvasPadLog(57); return nullptr; }
void* SkCanvas::onesegPad58(void*, void*, void*, void*) { onesegShimCanvasPadLog(58); return nullptr; }
void* SkCanvas::onesegPad59(void*, void*, void*, void*) { onesegShimCanvasPadLog(59); return nullptr; }
void* SkCanvas::onesegPad60(void*, void*, void*, void*) { onesegShimCanvasPadLog(60); return nullptr; }
void* SkCanvas::onesegPad61(void*, void*, void*, void*) { onesegShimCanvasPadLog(61); return nullptr; }
void* SkCanvas::onesegPad62(void*, void*, void*, void*) { onesegShimCanvasPadLog(62); return nullptr; }
void* SkCanvas::onesegPad63(void*, void*, void*, void*) { onesegShimCanvasPadLog(63); return nullptr; }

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

/* fix-15: padding-slot logger (declared near SkCanvas above).
 * Logs each slot once per process so a per-frame BML call does
 * not flood logcat, while still identifying every slot the
 * frozen code actually uses. */
void onesegShimCanvasPadLog(int slot) {
    static bool logged[64] = {};
    if (slot >= 0 && slot < 64 && !logged[slot]) {
        logged[slot] = true;
        ALOGW("oneseg_shim: fix15: stub SkCanvas vtable slot %d called (no-op)", slot);
    }
}

namespace {

// fix-15: generic slot-logging no-op stubs for the copied
// SkiaCanvas vtable. Used to replace any entry that does not
// resolve to a real function (see patchCanvasVtable), so an
// unexpected slot can never jump to a non-pointer value the way
// tombstone_23 did. Each stub logs its slot once and returns 0.
template <int SLOT>
void* noopCanvasSlot(void*, void*, void*, void*) {
    static bool logged = false;
    if (!logged) {
        logged = true;
        ALOGW("oneseg_shim: fix15: copied canvas vtable slot %d called (no-op)", SLOT);
    }
    return nullptr;
}

#define ONESEG_NOOP_SLOT(n) \
    reinterpret_cast<void*>(&noopCanvasSlot<n>)
void* const kNoopCanvasSlots[] = {
    ONESEG_NOOP_SLOT(0),  ONESEG_NOOP_SLOT(1),  ONESEG_NOOP_SLOT(2),
    ONESEG_NOOP_SLOT(3),  ONESEG_NOOP_SLOT(4),  ONESEG_NOOP_SLOT(5),
    ONESEG_NOOP_SLOT(6),  ONESEG_NOOP_SLOT(7),  ONESEG_NOOP_SLOT(8),
    ONESEG_NOOP_SLOT(9),  ONESEG_NOOP_SLOT(10), ONESEG_NOOP_SLOT(11),
    ONESEG_NOOP_SLOT(12), ONESEG_NOOP_SLOT(13), ONESEG_NOOP_SLOT(14),
    ONESEG_NOOP_SLOT(15), ONESEG_NOOP_SLOT(16), ONESEG_NOOP_SLOT(17),
    ONESEG_NOOP_SLOT(18), ONESEG_NOOP_SLOT(19), ONESEG_NOOP_SLOT(20),
    ONESEG_NOOP_SLOT(21), ONESEG_NOOP_SLOT(22), ONESEG_NOOP_SLOT(23),
    ONESEG_NOOP_SLOT(24), ONESEG_NOOP_SLOT(25), ONESEG_NOOP_SLOT(26),
    ONESEG_NOOP_SLOT(27), ONESEG_NOOP_SLOT(28), ONESEG_NOOP_SLOT(29),
    ONESEG_NOOP_SLOT(30), ONESEG_NOOP_SLOT(31), ONESEG_NOOP_SLOT(32),
    ONESEG_NOOP_SLOT(33), ONESEG_NOOP_SLOT(34), ONESEG_NOOP_SLOT(35),
    ONESEG_NOOP_SLOT(36), ONESEG_NOOP_SLOT(37), ONESEG_NOOP_SLOT(38),
    ONESEG_NOOP_SLOT(39), ONESEG_NOOP_SLOT(40), ONESEG_NOOP_SLOT(41),
    ONESEG_NOOP_SLOT(42), ONESEG_NOOP_SLOT(43), ONESEG_NOOP_SLOT(44),
    ONESEG_NOOP_SLOT(45), ONESEG_NOOP_SLOT(46), ONESEG_NOOP_SLOT(47),
    ONESEG_NOOP_SLOT(48), ONESEG_NOOP_SLOT(49), ONESEG_NOOP_SLOT(50),
    ONESEG_NOOP_SLOT(51), ONESEG_NOOP_SLOT(52), ONESEG_NOOP_SLOT(53),
    ONESEG_NOOP_SLOT(54), ONESEG_NOOP_SLOT(55), ONESEG_NOOP_SLOT(56),
    ONESEG_NOOP_SLOT(57), ONESEG_NOOP_SLOT(58), ONESEG_NOOP_SLOT(59),
    ONESEG_NOOP_SLOT(60), ONESEG_NOOP_SLOT(61), ONESEG_NOOP_SLOT(62),
    ONESEG_NOOP_SLOT(63), ONESEG_NOOP_SLOT(64),
};
#undef ONESEG_NOOP_SLOT

// Property-version drawRoundRect: (this, 6x CanvasPropertyPrimitive*,
// CanvasPropertyPaint*). ARM passes this in r0, the first three
// pointers in r1-r3, the rest on the stack; a function taking eight
// pointers and returning void matches that layout exactly.
void noopDrawRoundRect(void*, void*, void*, void*, void*, void*, void*, void*) {}

// fix-22 (tombstone_34/35): Canvas::drawWebViewFunctor(int) is
// vtable slot 14 (+0x38; BML helper at libBMLJNI+0x18552 loads
// [vtable,#56]). Android 11's base implementation is
// LOG_ALWAYS_FATAL("Not supported") and SkiaCanvas does not
// override it, so BML screen refresh aborts the mtv process as
// soon as the surface is visible. The functor only draws the
// BML/WebView layer; skipping it loses that layer, not the
// one-seg video surface. Log once per process.
void noopDrawWebViewFunctor(void*, int functor) {
    static bool logged = false;
    if (!logged) {
        logged = true;
        ALOGW("oneseg_shim: fix22: drawWebViewFunctor(%d) skipped (no-op)", functor);
    }
}

// SkiaCanvas vtable: 65 entries (260 bytes, _ZTVN7android10SkiaCanvasE).
// SkiaRecordingCanvas has the same size and the same Canvas-interface
// layout, so slot 9 is drawRoundRect (property version) for either
// dynamic type.
const int kDrawRoundRectSlot = 9;
const int kDrawWebViewFunctorSlot = 14;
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
    p->entries[kDrawWebViewFunctorSlot] =
        reinterpret_cast<void*>(noopDrawWebViewFunctor);
    // fix-15: validate every copied entry. The copy range is the
    // full 65 entries; if the real vtable is ever shorter than
    // that (different dynamic type), the tail would be adjacent
    // .rodata, exactly the tombstone_23 failure mode on the stub
    // canvas. Replace anything that does not resolve to a real
    // function with a slot-logging no-op instead of trusting it.
    int replaced = 0;
    for (int i = 0; i < kVtableEntries; ++i) {
        if (i == kDrawRoundRectSlot || i == kDrawWebViewFunctorSlot) continue;
        Dl_info entryInfo;
        if (p->entries[i] == nullptr ||
            dladdr(p->entries[i], &entryInfo) == 0) {
            ALOGW("oneseg_shim: fix15: canvas %p vtable slot %d value %p "
                  "not a function, -> noop",
                  canvas, i, p->entries[i]);
            p->entries[i] = kNoopCanvasSlots[i];
            ++replaced;
        }
    }
    *reinterpret_cast<void***>(canvas) = p->entries;
    ALOGI("oneseg_shim: fix14: canvas %p vtable %p slot9 %p -> noop (copy %p)",
          canvas, vptr, vptr[kDrawRoundRectSlot], p->entries);
    ALOGI("oneseg_shim: fix22: canvas %p slot14 drawWebViewFunctor %p -> noop",
          canvas, vptr[kDrawWebViewFunctorSlot]);
    ALOGI("oneseg_shim: fix15: copied %d vtable entries (%zu bytes) from %p, "
          "%d invalid entries replaced with no-op",
          kVtableEntries, sizeof(p->entries), vptr, replaced);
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
    // fix-15: log every interpose hit. tombstone_23 had no fix14
    // log at all, so whether this path is even taken before the
    // BML BitBlt call is itself an open question; this line (or
    // its absence) answers it on the next run.
    ALOGI("oneseg_shim: fix15: getNativeCanvas interposed, canvas %p", nativeCanvas);
    if (nativeCanvas != nullptr) {
        patchCanvasVtable(nativeCanvas);
    }
    return nativeCanvas;
}
