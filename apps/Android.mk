# Device-specific apps (GguideBridge). The top-level Android.mk
# only includes first-level subdir makefiles, so recurse here
# like libshims/Android.mk does.
include $(call first-makefiles-under,$(call my-dir))
