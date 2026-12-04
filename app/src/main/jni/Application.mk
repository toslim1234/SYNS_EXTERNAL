APP_ABI := arm64-v8a
# NDK 24 has no arm64-v8a target below API 21, and minSdkVersion is 21.
APP_PLATFORM := android-21
APP_STL := c++_static
APP_OPTIM := release
APP_THIN_ARCHIVE := true
APP_PIE 		:= true
