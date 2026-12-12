cmake_minimum_required(VERSION 3.20)

# libchattergram_ffi: the modem and audio for the Flutter app, built by
# Gradle (android/app/build.gradle.kts) for each Android ABI, and as a static
# library for iOS by tools/build-ios-native.sh (run from the Xcode project).
# Also builds on the desktop for testing.
project(chattergram_ffi LANGUAGES C CXX)

# Reuse the core and audio libraries from the main build, without Qt.
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
set(CHATTERGRAM_BUILD_APP OFF CACHE BOOL "" FORCE)
set(CHATTERGRAM_BUILD_TESTS OFF CACHE BOOL "" FORCE)
add_subdirectory(../.. chattergram EXCLUDE_FROM_ALL)

if(IOS)
	# iOS apps link native code into the app; Dart finds the functions with
	# DynamicLibrary.process().
	add_library(chattergram_ffi STATIC chattergram_ffi.cc chattergram_ffi.h)
else()
	add_library(chattergram_ffi SHARED chattergram_ffi.cc chattergram_ffi.h)
endif()
target_compile_features(chattergram_ffi PRIVATE cxx_std_17)
set_target_properties(chattergram_ffi PROPERTIES CXX_VISIBILITY_PRESET hidden)
target_link_libraries(chattergram_ffi PRIVATE chattergram_core chattergram_audio)
if(ANDROID)
	# 16 KB page alignment, required for new apps on Google Play.
	target_link_options(chattergram_ffi PRIVATE "-Wl,-z,max-page-size=16384")
endif()
