LOCAL_PATH := $(call my-dir)

include $(CLEAR_VARS)

# Bridge for mtv's G-guide menu item: mtv fires ACTION_EPGAPP_VIEW
# at the old com.uievolution.gguide.android package; this app
# receives it and launches the current jp.co.ipg.gguide.
# Source imported 2026-12-23 (judgment 2-A) from the manually
# installed bridge (menu -> new G-guide 12.0.5 verified on dev).
LOCAL_PACKAGE_NAME := GguideBridge
LOCAL_SRC_FILES := $(call all-java-files-under, src)
LOCAL_MANIFEST_FILE := AndroidManifest.xml
LOCAL_CERTIFICATE := platform
LOCAL_SDK_VERSION := current
LOCAL_MODULE_TAGS := optional

include $(BUILD_PACKAGE)
