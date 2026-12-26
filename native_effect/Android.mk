LOCAL_PATH := $(call my-dir)

include $(CLEAR_VARS)
LOCAL_MODULE := libeffect_rysound
LOCAL_MODULE_TAGS := optional
LOCAL_VENDOR_MODULE := true
LOCAL_MODULE_RELATIVE_PATH := soundfx
LOCAL_SRC_FILES := \
    src/engine.cpp \
    android/legacy_effect.cpp
LOCAL_C_INCLUDES := \
    $(LOCAL_PATH)/include \
    hardware/libhardware/include \
    system/media/audio/include
LOCAL_CPPFLAGS := -std=c++17 -O2 -Wall -Wextra -Werror -fvisibility=hidden
LOCAL_SHARED_LIBRARIES := liblog
include $(BUILD_SHARED_LIBRARY)
