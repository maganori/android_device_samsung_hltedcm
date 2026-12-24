LOCAL_PATH := $(call my-dir)

include $(CLEAR_VARS)
LOCAL_MODULE := libshim_oneseg_video
LOCAL_SRC_FILES := ui/GraphicBuffer.cpp ui/SurfaceAlloc.cpp ui/SurfaceConnect.cpp
LOCAL_MODULE_TAGS := optional
LOCAL_MODULE_CLASS := SHARED_LIBRARIES
LOCAL_SHARED_LIBRARIES := libui liblog libdl
# DF_1_GLOBAL: libSDtvVout.so is BIND_NOW, so its operator-new PLT entry
# is bound eagerly from the load-group lookup list (global group first,
# then BFS local group). libstdc++.so (depth 1, direct dep of the
# SDtvService executable) otherwise wins over this shim (child of
# libSDtvVout, depth 2+). Being in the global group puts the shim first.
LOCAL_LDFLAGS := -Wl,-z,global
LOCAL_PROPRIETARY_MODULE := true
include $(BUILD_SHARED_LIBRARY)

include $(CLEAR_VARS)
LOCAL_MODULE := libshim_oneseg_audio
LOCAL_SRC_FILES := media/AudioTrack.cpp media/AudioSystem.cpp
LOCAL_MODULE_TAGS := optional
LOCAL_MODULE_CLASS := SHARED_LIBRARIES
LOCAL_SHARED_LIBRARIES := libaudioclient libdl liblog
# DF_1_GLOBAL (fix-16, 2026-12-21, tombstone_24): this shim
# interposes AudioSystem::get_audio_flinger /
# get_audio_policy_service (fix-10) and the legacy AudioTrack
# constructor (fix-9), but without the global flag it loses the
# BFS local-group search to libaudioclient.so, which precedes it
# in libSDtvAout.so's DT_NEEDED order. tombstone_24 proves it:
# the shim was loaded, yet the crash pc is inside the real
# libaudioclient get_audio_flinger()+36 -- the A5 caller reached
# the A11 by-value getter directly, exactly the trap fix-10 was
# written to close. Bionic searches the global group first
# (SymbolLookupList(global, local)); libaudioclient.so has no
# DF_1_GLOBAL flag, so a global shim wins. Same mechanism as
# libshim_oneseg_skia (fix-14) and libshim_oneseg_video.
# Collision check still needed before building: this shim exports
# only the two AudioSystem getters and the legacy AudioTrack
# ctor; verify no other library in the SDtvService process
# imports those symbols expecting the real definitions, and that
# libaudioclient's own internal references stay bound to itself
# (they were bound when libaudioclient loaded, before this shim).
LOCAL_LDFLAGS := -Wl,-z,global
LOCAL_PROPRIETARY_MODULE := true
include $(BUILD_SHARED_LIBRARY)

include $(CLEAR_VARS)
# Android 11 has no shared libskia to forward to; the shim is now a
# self-contained stub of the legacy symbols the blobs import.
LOCAL_MODULE := libshim_oneseg_skia
# fix-21 diag removed 2026-12-21 (fix-22): TunerDiag.cpp is no
# longer built; diagnosis concluded TS flows on opened cycles.
LOCAL_SRC_FILES := skia/skia_stub.cpp omx/OmxWrap.cpp arib/AribConvert.cpp capture/CaptureConvert.cpp path/PathRedirect.cpp
LOCAL_MODULE_TAGS := optional
LOCAL_MODULE_CLASS := SHARED_LIBRARIES
LOCAL_SHARED_LIBRARIES := libdl liblog
# DF_1_GLOBAL (fix-14 cycle 2): this shim interposes
# GraphicsJNI::getNativeCanvas, whose real provider libandroid_runtime.so
# precedes the shim in libBMLJNI's DT_NEEDED order, so the shim would
# lose the BFS local-group search. Bionic searches the global group
# first (SymbolLookupList(global, local)); libandroid_runtime.so has no
# DF_1_GLOBAL flag, so a global shim wins. Same mechanism as
# libshim_oneseg_video (operator new). Collision check: libhwui exports
# 6 of this shim's SkCanvas symbols, but libandroid_runtime imports none
# of the shim's dynamic symbols, and libhwui/libandroid_runtime are
# BIND_NOW and were bound at zygote start, before this shim loads.
LOCAL_LDFLAGS := -Wl,-z,global
LOCAL_PROPRIETARY_MODULE := true
include $(BUILD_SHARED_LIBRARY)

include $(CLEAR_VARS)
LOCAL_MODULE := libshim_oneseg_utils
LOCAL_SRC_FILES := utils/String8.cpp
LOCAL_MODULE_TAGS := optional
LOCAL_MODULE_CLASS := SHARED_LIBRARIES
LOCAL_SHARED_LIBRARIES := libutils
LOCAL_PROPRIETARY_MODULE := true
include $(BUILD_SHARED_LIBRARY)

include $(CLEAR_VARS)
LOCAL_MODULE := libshim_oneseg_binder
LOCAL_SRC_FILES := \
    binder/Parcel.cpp \
    binder/BinderBridge.cpp \
    binder/PlayerEngineGuard.cpp
LOCAL_MODULE_TAGS := optional
LOCAL_MODULE_CLASS := SHARED_LIBRARIES
LOCAL_SHARED_LIBRARIES := libbinder libutils liblog libdl
LOCAL_PROPRIETARY_MODULE := true
include $(BUILD_SHARED_LIBRARY)

include $(CLEAR_VARS)
LOCAL_MODULE := libshim_oneseg_jpeg
LOCAL_SRC_FILES := \
    jpeg/jdhuff.c \
    jpeg/jdapistd.c \
    jpeg/jdtrans.c \
    jpeg/jdinput.c
LOCAL_MODULE_TAGS := optional
LOCAL_MODULE_CLASS := SHARED_LIBRARIES
LOCAL_SHARED_LIBRARIES := libjpeg
LOCAL_PROPRIETARY_MODULE := true
include $(BUILD_SHARED_LIBRARY)

include $(CLEAR_VARS)
LOCAL_MODULE := libshim_oneseg_png
LOCAL_SRC_FILES := \
    png/pngrio.c \
    png/pngread.c \
    png/pngrutil.c
LOCAL_MODULE_TAGS := optional
LOCAL_MODULE_CLASS := SHARED_LIBRARIES
LOCAL_SHARED_LIBRARIES := libpng libz
LOCAL_PROPRIETARY_MODULE := true
include $(BUILD_SHARED_LIBRARY)

include $(CLEAR_VARS)
LOCAL_MODULE := libshim_oneseg_jvm
LOCAL_SRC_FILES := jni/jvm.cpp
LOCAL_MODULE_TAGS := optional
LOCAL_MODULE_CLASS := SHARED_LIBRARIES
LOCAL_PROPRIETARY_MODULE := true
include $(BUILD_SHARED_LIBRARY)

# libmorpho_frame_interp2: stock blob is used again. Its single text
# relocation (the __cxa_finalize(__dso_handle) literal at 0x28bc) is
# rewritten PC-relative by morpho/patch-morpho-textrel.py; the patched
# blob lives in vendor and is copied by hltedcm-vendor.mk. The former
# morpho/morpho_stub.cpp is kept for reference only, not built.

include $(CLEAR_VARS)
# icu_58 surface for stock libskia_LRX21V.so (data broadcast).
LOCAL_MODULE := libshim_oneseg_icu58
LOCAL_SRC_FILES := icu58/icu58_shim.cpp
LOCAL_MODULE_TAGS := optional
LOCAL_MODULE_CLASS := SHARED_LIBRARIES
LOCAL_SHARED_LIBRARIES := liblog
LOCAL_PROPRIETARY_MODULE := true
include $(BUILD_SHARED_LIBRARY)
