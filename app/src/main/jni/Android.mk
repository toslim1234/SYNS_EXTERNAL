LOCAL_PATH := $(call my-dir)

# Do not embed absolute build paths or symbol names in the shipped binaries.
# A static scan of the APK then cannot recover the project layout, the build
# machine, or function names.
HARDEN_PREFIX_MAP := -ffile-prefix-map=$(LOCAL_PATH)=. -fmacro-prefix-map=$(LOCAL_PATH)=. -fdebug-prefix-map=$(LOCAL_PATH)=.
HARDEN_LDFLAGS := -Wl,--gc-sections -Wl,-z,relro -Wl,-z,now -s

# --- Define CURL Prebuilt ---
include $(CLEAR_VARS)
LOCAL_MODULE := curl_static
LOCAL_SRC_FILES := src/static/curl/$(TARGET_ARCH_ABI)/libcurl.a
include $(PREBUILT_STATIC_LIBRARY)

# --- Module: sysinfo (Shared Library) ---
include $(CLEAR_VARS)

LOCAL_MODULE := sysinfo

LOCAL_SRC_FILES := \
	src/Client.cpp \
	src/Socket/client.cpp \
	src/frnetlib/Base64.cpp \
	src/frnetlib/Http.cpp \
	src/frnetlib/HttpRequest.cpp \
	src/frnetlib/HttpResponse.cpp \
	src/frnetlib/Sha1.cpp \
	src/frnetlib/Socket.cpp \
	src/frnetlib/SocketSelector.cpp \
	src/frnetlib/TcpListener.cpp \
	src/frnetlib/TcpSocket.cpp \
	src/frnetlib/URL.cpp \
	src/frnetlib/WebFrame.cpp

LOCAL_C_INCLUDES := \
	$(LOCAL_PATH)/src \
	$(LOCAL_PATH)/src/Includes \
	$(LOCAL_PATH)/src/Includes/curl \
	$(LOCAL_PATH)/src/Socket \
	$(LOCAL_PATH)/src/Unity

# SECURITY FLAGS
LOCAL_CPPFLAGS := -fvisibility=hidden -DNDEBUG -std=c++17 -fexceptions -frtti \
	-fstack-protector-all -D_FORTIFY_SOURCE=2 -Wformat -Wformat-security \
	-O2 -fomit-frame-pointer $(HARDEN_PREFIX_MAP)

LOCAL_CFLAGS := -Wno-error=format-security -fpermissive -fvisibility=hidden \
	-fexceptions -frtti -DNDEBUG $(HARDEN_PREFIX_MAP)

LOCAL_LDFLAGS := $(HARDEN_LDFLAGS)

LOCAL_LDLIBS := -llog -landroid -lz

LOCAL_STATIC_LIBRARIES := curl_static
LOCAL_ARM_MODE := arm

include $(BUILD_SHARED_LIBRARY)

# --- Module: sysmon (Executable) ---
include $(CLEAR_VARS)
LOCAL_MODULE := sysmon
LOCAL_SRC_FILES := src/Server.cpp src/Socket/server.cpp src/Hardening.cpp
LOCAL_C_INCLUDES := $(LOCAL_PATH)/src $(LOCAL_PATH)/src/Includes
LOCAL_CPPFLAGS := -fvisibility=hidden -DNDEBUG -std=c++17 -fexceptions -frtti $(HARDEN_PREFIX_MAP)
LOCAL_CFLAGS := -Wno-error=format-security -fpermissive -fvisibility=hidden -fexceptions -frtti -DNDEBUG $(HARDEN_PREFIX_MAP)
LOCAL_LDFLAGS := $(HARDEN_LDFLAGS)
LOCAL_LDLIBS := -llog -lz
LOCAL_ARM_MODE := arm
include $(BUILD_EXECUTABLE)