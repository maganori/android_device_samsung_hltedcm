/*
 * Canvas vtable patch for libBMLJNI (data broadcast).
 *
 * The legacy Skia symbols the oneseg blobs import are now served by
 * the stock libskia_LRX21V.so (DT_NEEDED restored by
 * patch-oneseg-skia-blobs.sh; its icu_58 imports come from
 * libshim_oneseg_icu58). This file therefore no longer defines any
 * Sk* symbols: with DF_1_GLOBAL on this module, stub definitions
 * would interpose the real Skia. What remains is the
 * GraphicsJNI::getNativeCanvas interposition below, which patches
 * the Android 11 SkiaCanvas vtable handed to the frozen libBMLJNI.
 */

#include <stddef.h>
#include <stdint.h>
#include <string.h>

/* fix-14 cycle 2 (oneseg19): interpose GraphicsJNI::getNativeCanvas so
 * the SkiaCanvas handed to the frozen libBMLJNI gets a vtable whose
 * slot 9 (legacy drawRect; Android 11 property drawRoundRect)
 * is redirected to a JNI implementation.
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
#include <jni.h>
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

// Slot 9 in the Android 5 hwui Canvas libBMLJNI was built against
// is drawRect(const SkRect&, const SkPaint&), NOT drawRoundRect:
// verified from the three call sites in libBMLJNI
// (JNI_waveRefreshScreenPeer+0x212, JNI_waveFillRectPeer,
// clearBackbitmap), all passing r0=canvas, r1=SkRect* (4 floats),
// r2=SkPaint*. In Android 11 slot 9 is the property version of
// drawRoundRect, which would interpret the SkRect pointer as a
// CanvasPropertyPrimitive and abort, hence the original no-op.
// drawBmlRect below (after blitBmlBitmap, which owns the captured
// Java Canvas) implements the real fill/stroke via JNI.

// fix-22 (tombstone_34/35) + BML blit (2026-12-24): Canvas vtable
// slot 14 was drawBitmap(const SkBitmap&, const SkRect* src,
// const SkRect& dst, const SkPaint*) in the Android 5 hwui Canvas
// libBMLJNI was built against (helper at libBMLJNI+0x18510 converts
// the int src rect to float and forwards dst/paint on the stack).
// In Android 11 slot 14 is drawWebViewFunctor(int), whose base
// implementation aborts, so it was no-oped -- which also dropped
// every BML screen refresh (waveBitBlt/CopyArea/StretchBlt and
// waveRefreshScreen all funnel through this helper). Verified on
// device 2026-12-24: refreshBMLScreen -> getNativeCanvas -> slot14
// with src 0,0,720,520 dst 0,297,1080,1077.
//
// Real blit via JNI: the Java Canvas jobject is captured in
// getNativeCanvas below. The legacy SkBitmap layout (libskia_LRX21V,
// confirmed from SkBitmap::getAddr disassembly): pixels at +8,
// width +24, height +28, colorType +32 (4 = kRGBA_8888), rowBytes
// +40. Memory byte order is R,G,B,A, so a little-endian uint32 read
// is A<<24|B<<16|G<<8|R, while Java int colors are A<<24|R<<16|G<<8|B:
// R and B must be swapped per pixel (2026-12-25, NTV logo red->blue).
// Copy pixels into
// a Java Bitmap and drawBitmap it with src/dst RectF. The legacy
// SkPaint argument is ignored (null-paint equivalent).
JavaVM* g_javaVm = nullptr;
jobject g_canvasObject = nullptr;

void blitBmlBitmap(void* /*canvas*/, void* a1, void* a2, void* a3,
                   void* /*s0*/, void* /*s1*/, void* /*s2*/, void* /*s3*/) {
    static int count = 0;
    const uint32_t* b = static_cast<const uint32_t*>(a1);
    const float* src = static_cast<const float*>(a2);
    const float* dst = static_cast<const float*>(a3);
    if (b == nullptr || src == nullptr || dst == nullptr ||
        g_javaVm == nullptr || g_canvasObject == nullptr) {
        if (count < 5) {
            ++count;
            ALOGW("oneseg_shim: bml blit skipped b=%p src=%p dst=%p vm=%p canvasObj=%p",
                  a1, a2, a3, g_javaVm, g_canvasObject);
        }
        return;
    }
    void* pixels = reinterpret_cast<void*>(b[2]);
    const int width = static_cast<int>(b[6]);
    const int height = static_cast<int>(b[7]);
    const int colorType = static_cast<int>(b[8]);
    const int rowBytes = static_cast<int>(b[10]);
    if (pixels == nullptr || width <= 0 || height <= 0 ||
        width > 4096 || height > 4096 || colorType != 4 ||
        rowBytes < width * 4) {
        ALOGW("oneseg_shim: bml blit bad bitmap px=%p %dx%d ct=%d rb=%d",
              pixels, width, height, colorType, rowBytes);
        return;
    }
    JNIEnv* env = nullptr;
    bool attached = false;
    if (g_javaVm->GetEnv(reinterpret_cast<void**>(&env), JNI_VERSION_1_6) != JNI_OK) {
        if (g_javaVm->AttachCurrentThread(&env, nullptr) != JNI_OK) return;
        attached = true;
    }
    // Draw via Canvas.drawBitmap(int[] colors, ...) to avoid
    // Bitmap/Config JNI lookups (hidden-API checks reject the
    // reflective field/method IDs from native code on Android 11).
    static jclass canvasClass = nullptr;
    static jmethodID drawBitmapColors = nullptr;
    static jmethodID canvasSave = nullptr;
    static jmethodID canvasScale = nullptr;
    static jmethodID canvasRestore = nullptr;
    if (canvasClass == nullptr) {
        jclass local = env->FindClass("android/graphics/Canvas");
        canvasClass = static_cast<jclass>(env->NewGlobalRef(local));
        drawBitmapColors = env->GetMethodID(
            canvasClass, "drawBitmap",
            "([IIIFFIIZLandroid/graphics/Paint;)V");
        canvasSave = env->GetMethodID(canvasClass, "save", "()I");
        canvasScale = env->GetMethodID(canvasClass, "scale", "(FF)V");
        canvasRestore = env->GetMethodID(canvasClass, "restore", "()V");
        ALOGW("oneseg_shim: bml blit init canvas=%p draw=%p save=%p scale=%p restore=%p exc=%d",
              canvasClass, drawBitmapColors, canvasSave, canvasScale,
              canvasRestore, env->ExceptionCheck() ? 1 : 0);
        if (env->ExceptionCheck()) env->ExceptionClear();
    }
    const int stride = rowBytes / 4;
    jintArray colors = env->NewIntArray(stride * height);
    if (colors != nullptr && drawBitmapColors != nullptr) {
        // Swap R/B: legacy kRGBA_8888 memory order vs Java ARGB int.
        const uint32_t* srcPx = static_cast<const uint32_t*>(pixels);
        jint* dstPx = env->GetIntArrayElements(colors, nullptr);
        if (dstPx != nullptr) {
            for (int i = 0; i < stride * height; ++i) {
                const uint32_t px = srcPx[i];
                dstPx[i] = static_cast<jint>(
                    (px & 0xff00ff00u) |
                    ((px & 0x000000ffu) << 16) |
                    ((px >> 16) & 0x000000ffu));
            }
            env->ReleaseIntArrayElements(colors, dstPx, 0);
        }
        const float srcW = src[2] - src[0];
        const float srcH = src[3] - src[1];
        const float scaleX = srcW > 0 ? (dst[2] - dst[0]) / srcW : 1.0f;
        const float scaleY = srcH > 0 ? (dst[3] - dst[1]) / srcH : 1.0f;
        env->CallIntMethod(g_canvasObject, canvasSave);
        env->CallVoidMethod(g_canvasObject, canvasScale, scaleX, scaleY);
        env->CallVoidMethod(g_canvasObject, drawBitmapColors, colors, 0,
                            stride, dst[0] / scaleX - src[0],
                            dst[1] / scaleY - src[1],
                            width, height, JNI_TRUE, nullptr);
        env->CallVoidMethod(g_canvasObject, canvasRestore);
        if (count < 10) {
            ++count;
            ALOGW("oneseg_shim: bml blit %dx%d src=%f,%f,%f,%f dst=%f,%f,%f,%f scale=%f,%f",
                  width, height, src[0], src[1], src[2], src[3],
                  dst[0], dst[1], dst[2], dst[3], scaleX, scaleY);
        }
        env->DeleteLocalRef(colors);
    }
    if (env->ExceptionCheck()) {
        ALOGW("oneseg_shim: bml blit JNI exception");
        env->ExceptionClear();
    }
    if (attached) g_javaVm->DetachCurrentThread();
}


// Real slot-9 drawRect via JNI. Legacy SkPaint layout in
// libskia_LRX21V (from setColor/setStyle/setStrokeWidth
// disassembly): color (ARGB8888) at +52, strokeWidth float at
// +56, style in bits 6-7 of byte +66 (0=fill, 1=stroke,
// 2=fill+stroke). Other paint state (shader, xfermode, ...) is
// ignored; BML fill/refresh paints only set color.
void drawBmlRect(void* /*canvas*/, void* a1, void* a2) {
    static int count = 0;
    const float* rect = static_cast<const float*>(a1);
    const uint8_t* paint = static_cast<const uint8_t*>(a2);
    if (rect == nullptr || g_javaVm == nullptr ||
        g_canvasObject == nullptr) {
        if (count < 5) {
            ++count;
            ALOGW("oneseg_shim: bml drawRect skipped rect=%p vm=%p canvasObj=%p",
                  a1, g_javaVm, g_canvasObject);
        }
        return;
    }
    const float left = rect[0], top = rect[1];
    const float right = rect[2], bottom = rect[3];
    if (!(right > left) || !(bottom > top) ||
        right - left > 8192.0f || bottom - top > 8192.0f) {
        if (count < 5) {
            ++count;
            ALOGW("oneseg_shim: bml drawRect bad rect %f,%f,%f,%f",
                  left, top, right, bottom);
        }
        return;
    }
    uint32_t color = 0xff000000u;
    float strokeWidth = 0.0f;
    int style = 0;
    if (paint != nullptr) {
        memcpy(&color, paint + 52, sizeof(color));
        memcpy(&strokeWidth, paint + 56, sizeof(strokeWidth));
        style = (paint[66] >> 6) & 3;
        if (style > 2) style = 0;
        if (!(strokeWidth >= 0.0f) || strokeWidth > 1024.0f) {
            strokeWidth = 0.0f;
        }
    }
    JNIEnv* env = nullptr;
    bool attached = false;
    if (g_javaVm->GetEnv(reinterpret_cast<void**>(&env), JNI_VERSION_1_6) != JNI_OK) {
        if (g_javaVm->AttachCurrentThread(&env, nullptr) != JNI_OK) return;
        attached = true;
    }
    static jmethodID canvasDrawRect = nullptr;
    static jobject javaPaint = nullptr;
    static jmethodID paintSetColor = nullptr;
    static jmethodID paintSetStyle = nullptr;
    static jmethodID paintSetStrokeWidth = nullptr;
    static jobject paintStyles[3] = {nullptr, nullptr, nullptr};
    if (javaPaint == nullptr) {
        jclass canvasClass = env->FindClass("android/graphics/Canvas");
        if (canvasClass != nullptr) {
            canvasDrawRect = env->GetMethodID(
                canvasClass, "drawRect",
                "(FFFFLandroid/graphics/Paint;)V");
            env->DeleteLocalRef(canvasClass);
        }
        jclass paintClass = env->FindClass("android/graphics/Paint");
        jclass styleClass = env->FindClass("android/graphics/Paint$Style");
        if (paintClass != nullptr && styleClass != nullptr) {
            jmethodID paintCtor = env->GetMethodID(paintClass, "<init>", "()V");
            jobject localPaint = env->NewObject(paintClass, paintCtor);
            if (localPaint != nullptr) {
                javaPaint = env->NewGlobalRef(localPaint);
                env->DeleteLocalRef(localPaint);
            }
            paintSetColor = env->GetMethodID(paintClass, "setColor", "(I)V");
            paintSetStyle = env->GetMethodID(
                paintClass, "setStyle",
                "(Landroid/graphics/Paint$Style;)V");
            paintSetStrokeWidth =
                env->GetMethodID(paintClass, "setStrokeWidth", "(F)V");
            const char* names[3] = {"FILL", "STROKE", "FILL_AND_STROKE"};
            for (int i = 0; i < 3; ++i) {
                jfieldID field = env->GetStaticFieldID(
                    styleClass, names[i],
                    "Landroid/graphics/Paint$Style;");
                if (field != nullptr) {
                    jobject value =
                        env->GetStaticObjectField(styleClass, field);
                    if (value != nullptr) {
                        paintStyles[i] = env->NewGlobalRef(value);
                        env->DeleteLocalRef(value);
                    }
                }
            }
        }
        if (paintClass != nullptr) env->DeleteLocalRef(paintClass);
        if (styleClass != nullptr) env->DeleteLocalRef(styleClass);
        ALOGW("oneseg_shim: bml drawRect init draw=%p paint=%p "
              "setColor=%p setStyle=%p styles=%p,%p,%p exc=%d",
              canvasDrawRect, javaPaint, paintSetColor, paintSetStyle,
              paintStyles[0], paintStyles[1], paintStyles[2],
              env->ExceptionCheck() ? 1 : 0);
        if (env->ExceptionCheck()) env->ExceptionClear();
    }
    if (canvasDrawRect != nullptr && javaPaint != nullptr &&
        paintSetColor != nullptr) {
        env->CallVoidMethod(javaPaint, paintSetColor,
                            static_cast<jint>(color));
        if (paintSetStyle != nullptr && paintStyles[style] != nullptr) {
            env->CallVoidMethod(javaPaint, paintSetStyle,
                                paintStyles[style]);
        }
        if (paintSetStrokeWidth != nullptr) {
            env->CallVoidMethod(javaPaint, paintSetStrokeWidth,
                                strokeWidth);
        }
        env->CallVoidMethod(g_canvasObject, canvasDrawRect,
                            left, top, right, bottom, javaPaint);
        if (count < 20) {
            ++count;
            ALOGW("oneseg_shim: bml drawRect %f,%f,%f,%f color=%08x "
                  "style=%d stroke=%f",
                  left, top, right, bottom, color, style, strokeWidth);
        }
    }
    if (env->ExceptionCheck()) {
        ALOGW("oneseg_shim: bml drawRect JNI exception");
        env->ExceptionClear();
    }
    if (attached) g_javaVm->DetachCurrentThread();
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
    p->entries[kDrawRoundRectSlot] =
        reinterpret_cast<void*>(drawBmlRect);
    p->entries[kDrawWebViewFunctorSlot] =
        reinterpret_cast<void*>(blitBmlBitmap);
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
    ALOGI("oneseg_shim: fix14: canvas %p vtable %p slot9 %p -> bml drawRect (copy %p)",
          canvas, vptr, vptr[kDrawRoundRectSlot], p->entries);
    ALOGI("oneseg_shim: fix22: canvas %p slot14 drawWebViewFunctor %p -> bml blit",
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
class GraphicsJNI {
public:
    static void* getNativeCanvas(JNIEnv* env, jobject canvas);
};

void* GraphicsJNI::getNativeCanvas(JNIEnv* env, jobject canvas) {
    if (env != nullptr && canvas != nullptr) {
        env->GetJavaVM(&g_javaVm);
        if (g_canvasObject != nullptr) {
            env->DeleteGlobalRef(g_canvasObject);
        }
        g_canvasObject = env->NewGlobalRef(canvas);
    }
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
