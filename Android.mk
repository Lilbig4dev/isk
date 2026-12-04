LOCAL_PATH := $(call my-dir)
include $(CLEAR_VARS)
LOCAL_MODULE    := ChimpLoader
LOCAL_SRC_FILES := loader.cpp
LOCAL_LDLIBS    := -llog -ldl -lc
LOCAL_CPPFLAGS  := -std=c++17 -O2 -fPIC -fvisibility=hidden
include $(BUILD_SHARED_LIBRARY)

# build with:
# ndk-build NDK_PROJECT_PATH=. APP_BUILD_SCRIPT=Android.mk APP_ABI=arm64-v8a APP_PLATFORM=android-29
# output: libs/arm64-v8a/libChimpLoader.so
