cmake_minimum_required(VERSION 3.20)

# ChatterGram: desktop COFDM text messenger, over-the-air compatible with
# Rattlegram, whose DSP core it shares.
# The version comes from git (tools/version.sh): never edit it here.
# CHATTERGRAM_VERSION_STRING may carry "-dev" for uncommitted changes.
execute_process(COMMAND sh "${CMAKE_CURRENT_SOURCE_DIR}/tools/version.sh" --number
	OUTPUT_VARIABLE _version OUTPUT_STRIP_TRAILING_WHITESPACE RESULT_VARIABLE _version_failed)
execute_process(COMMAND sh "${CMAKE_CURRENT_SOURCE_DIR}/tools/version.sh"
	OUTPUT_VARIABLE CHATTERGRAM_VERSION_STRING OUTPUT_STRIP_TRAILING_WHITESPACE)
if(_version_failed OR NOT _version MATCHES "^[0-9]+\\.[0-9]+\\.[0-9]+$")
	set(_version 0.1.0)
	set(CHATTERGRAM_VERSION_STRING 0.1.0)
endif()
# Oldest macOS the code is built for (ignored elsewhere). Without it, builds
# would only run on the build machine's macOS version or later.
if(NOT CMAKE_SYSTEM_NAME OR CMAKE_SYSTEM_NAME STREQUAL "Darwin")
	set(CMAKE_OSX_DEPLOYMENT_TARGET 14.4 CACHE STRING "Minimum macOS version")
endif()
project(chattergram VERSION ${_version} LANGUAGES C CXX)

# The compiled-in version string lives in a generated header that is
# refreshed on every build, so a build with uncommitted changes always shows
# its "-dev" version (the header is only rewritten when it changes).
set(CHATTERGRAM_VERSION_HEADER_DIR "${CMAKE_CURRENT_BINARY_DIR}/generated")
set(_version_cmd "${CMAKE_COMMAND}" "-DSOURCE_DIR=${CMAKE_CURRENT_SOURCE_DIR}"
	"-DOUT=${CHATTERGRAM_VERSION_HEADER_DIR}/chattergram_version.h"
	-P "${CMAKE_CURRENT_SOURCE_DIR}/tools/write_version.cmake")
execute_process(COMMAND ${_version_cmd})
add_custom_target(chattergram_version ALL COMMAND ${_version_cmd}
	BYPRODUCTS "${CHATTERGRAM_VERSION_HEADER_DIR}/chattergram_version.h" VERBATIM)

# Gives a target the generated chattergram_version.h (CHATTERGRAM_VERSION).
function(chattergram_use_version target)
	target_include_directories(${target} PRIVATE "${CHATTERGRAM_VERSION_HEADER_DIR}")
	add_dependencies(${target} chattergram_version)
endfunction()

# Configure again when a commit, checkout or pull changes the numeric
# version (project(), the macOS bundle and Qt-for-Android use it).
execute_process(COMMAND git rev-parse --git-path logs/HEAD
	WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}" OUTPUT_VARIABLE _git_log
	OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET RESULT_VARIABLE _not_git)
if(NOT _not_git)
	execute_process(COMMAND git rev-parse --git-path index
		WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}" OUTPUT_VARIABLE _git_index
		OUTPUT_STRIP_TRAILING_WHITESPACE)
	foreach(_f IN ITEMS "${_git_log}" "${_git_index}")
		if(NOT IS_ABSOLUTE "${_f}")
			set(_f "${CMAKE_CURRENT_SOURCE_DIR}/${_f}")
		endif()
		if(EXISTS "${_f}")
			set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${_f}")
		endif()
	endforeach()
endif()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
	set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

# The DSP headers are copied verbatim from Rattlegram (app/src/main/cpp).
set(CHATTERGRAM_DSP_DIR "${CMAKE_CURRENT_SOURCE_DIR}/dsp" CACHE PATH
	"Directory containing the shared encoder/decoder headers")

# simd.hh picks AVX2, SSE4.1 or NEON at compile time. arm64 always has NEON.
# On x86-64 the compiler default (SSE2) falls back to scalar code, so pick a
# baseline here. x86-64-v2 (SSE4.1, ~2009+) is safe for distribution;
# x86-64-v3 enables AVX2; "native" is for local builds only.
set(CHATTERGRAM_X86_ARCH "x86-64-v2" CACHE STRING "-march value for x86-64 builds (empty to leave alone)")

# Android and iOS build only the app: there is no CLI, and tests can't run
# on the host.
if(ANDROID OR IOS)
	set(CHATTERGRAM_BUILD_TESTS OFF CACHE BOOL "Build tests" FORCE)
endif()
option(CHATTERGRAM_BUILD_TESTS "Build tests" ON)
option(CHATTERGRAM_BUILD_APP "Build the Qt desktop app" ON)

add_library(chattergram_core STATIC
	core/adif.cc
	core/adif.hh
	core/call_alert.cc
	core/call_alert.hh
	core/demo.cc
	core/demo.hh
	core/band_plans.cc
	core/band_plans.hh
	core/modem.cc
	core/modem.hh
	core/nmea.cc
	core/nmea.hh
	core/operator_notice.cc
	core/operator_notice.hh
	core/rx_diagnostics.cc
	core/rx_diagnostics.hh
	core/wav.cc
	core/wav.hh)
target_include_directories(chattergram_core PUBLIC core)
target_include_directories(chattergram_core PRIVATE "${CHATTERGRAM_DSP_DIR}")

# Match the Android build's flags for the DSP translation unit only, so the
# rest of the desktop code keeps exceptions, RTTI and strict IEEE math.
set_source_files_properties(core/modem.cc PROPERTIES
	COMPILE_OPTIONS "-ffast-math;-fno-exceptions;-fno-rtti;-O3")

if(CMAKE_SYSTEM_PROCESSOR MATCHES "^(x86_64|AMD64|amd64)$" AND CHATTERGRAM_X86_ARCH
		AND NOT CMAKE_OSX_ARCHITECTURES)
	set_property(SOURCE core/modem.cc APPEND PROPERTY COMPILE_OPTIONS "-march=${CHATTERGRAM_X86_ARCH}")
endif()

# Audio I/O (miniaudio), shared by the CLI and the app. No Qt dependency.
include(FetchContent)
# Pinned by hash; only the single header is used.
# DOWNLOAD_EXTRACT_TIMESTAMP needs CMake 3.24 (Android Studio's is 3.22).
set(_miniaudio_timestamp)
if(CMAKE_VERSION VERSION_GREATER_EQUAL 3.24)
	set(_miniaudio_timestamp DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
endif()
FetchContent_Declare(miniaudio
	URL https://github.com/mackron/miniaudio/archive/refs/tags/0.11.21.tar.gz
	URL_HASH SHA256=6afb5c231613d2fab4f1c668b7243ff9a7d6d78a7f5a2692c133f026fe508506
	${_miniaudio_timestamp}
	SOURCE_SUBDIR do-not-add-subdirectory)
FetchContent_MakeAvailable(miniaudio)

add_library(chattergram_audio STATIC
	audio/audio_engine.cc
	audio/audio_engine.hh
	audio/miniaudio.c)
target_include_directories(chattergram_audio PUBLIC audio)
target_include_directories(chattergram_audio PRIVATE "${miniaudio_SOURCE_DIR}")
if(IOS)
	# miniaudio's iOS backend uses AVAudioSession, so it must be compiled as
	# Objective-C. The frameworks are linked by the Xcode project
	# (mobile/ios), which links this library statically into the app.
	target_compile_definitions(chattergram_audio PRIVATE MA_NO_RUNTIME_LINKING)
	set_source_files_properties(audio/miniaudio.c PROPERTIES COMPILE_OPTIONS "-x;objective-c")
elseif(APPLE)
	# Link Core Audio directly instead of dlopen()ing it at runtime.
	target_compile_definitions(chattergram_audio PRIVATE MA_NO_RUNTIME_LINKING)
	target_link_libraries(chattergram_audio PUBLIC
		"-framework CoreFoundation" "-framework CoreAudio" "-framework AudioToolbox")
elseif(UNIX)
	# ALSA, PulseAudio, PipeWire (via Pulse) and JACK are loaded at runtime,
	# so no -dev packages are needed to build.
	find_package(Threads REQUIRED)
	target_link_libraries(chattergram_audio PUBLIC Threads::Threads ${CMAKE_DL_LIBS} m)
endif()

# GPS receiver on a serial/USB port for the <GPS> macro (desktop and CLI).
# No Qt dependency.
if(NOT ANDROID AND NOT IOS)
	find_package(Threads REQUIRED)
	add_library(chattergram_gps STATIC
		gps/serial_gps.cc
		gps/serial_gps.hh)
	target_include_directories(chattergram_gps PUBLIC gps)
	target_link_libraries(chattergram_gps PUBLIC chattergram_core Threads::Threads)
endif()

# Push-to-talk: serial RTS/DTR and CM108 HID GPIO. No Qt dependency.
add_library(chattergram_ptt STATIC
	ptt/ptt.cc
	ptt/ptt.hh)
target_include_directories(chattergram_ptt PUBLIC ptt)
if(APPLE AND NOT IOS)
	target_link_libraries(chattergram_ptt PUBLIC "-framework CoreFoundation" "-framework IOKit")
endif()

if(NOT ANDROID AND NOT IOS)
	add_executable(chattergram-cli cli/main.cc)
	target_link_libraries(chattergram-cli PRIVATE chattergram_core chattergram_audio chattergram_ptt)
	chattergram_use_version(chattergram-cli)
	install(TARGETS chattergram-cli RUNTIME DESTINATION bin)
endif()

if(CHATTERGRAM_BUILD_TESTS)
	enable_testing()
	add_executable(roundtrip tests/roundtrip.cc)
	target_link_libraries(roundtrip PRIVATE chattergram_core)
	add_test(NAME roundtrip COMMAND roundtrip)
	add_executable(rx_diagnostics_tests tests/rx_diagnostics_tests.cc)
	target_link_libraries(rx_diagnostics_tests PRIVATE chattergram_core)
	add_test(NAME rx_diagnostics_tests COMMAND rx_diagnostics_tests)
	add_executable(adif_tests tests/adif_tests.cc)
	target_link_libraries(adif_tests PRIVATE chattergram_core)
	add_test(NAME adif_tests COMMAND adif_tests)
	add_executable(band_plan_tests tests/band_plan_tests.cc)
	target_link_libraries(band_plan_tests PRIVATE chattergram_core)
	add_test(NAME band_plan_tests COMMAND band_plan_tests)
	add_executable(call_alert_tests tests/call_alert_tests.cc)
	target_link_libraries(call_alert_tests PRIVATE chattergram_core)
	add_test(NAME call_alert_tests COMMAND call_alert_tests)
	add_executable(nmea_tests tests/nmea_tests.cc)
	target_link_libraries(nmea_tests PRIVATE chattergram_core)
	add_test(NAME nmea_tests COMMAND nmea_tests)
	add_executable(gps_tests tests/gps_tests.cc)
	target_link_libraries(gps_tests PRIVATE chattergram_gps)
	add_test(NAME gps_tests COMMAND gps_tests)
	add_executable(demo_tests tests/demo_tests.cc)
	target_link_libraries(demo_tests PRIVATE chattergram_core)
	add_test(NAME demo_tests COMMAND demo_tests)

	add_executable(operator_notice_tests tests/operator_notice_tests.cc)
	target_link_libraries(operator_notice_tests PRIVATE chattergram_core)
	add_test(NAME operator_notice_tests COMMAND operator_notice_tests)
	add_executable(ptt_tests tests/ptt_tests.cc)
	target_link_libraries(ptt_tests PRIVATE chattergram_ptt)
	add_test(NAME ptt_tests COMMAND ptt_tests)
	add_executable(audio_tests tests/audio_tests.cc)
	target_link_libraries(audio_tests PRIVATE chattergram_audio)
	add_test(NAME audio_tests COMMAND audio_tests)

	# CLI smoke test: encode to a file, decode it back.
	add_test(NAME cli_encode
		COMMAND chattergram-cli encode -c N0CALL -o cli_test.wav "hello from the cli")
	add_test(NAME cli_decode COMMAND chattergram-cli decode cli_test.wav)
	# No anonymous transmissions: -c CALL is required.
	add_test(NAME cli_encode_needs_call COMMAND chattergram-cli encode -o cli_test_nocall.wav "hi")
	set_tests_properties(cli_encode_needs_call PROPERTIES WILL_FAIL TRUE)
	set_tests_properties(cli_decode PROPERTIES
		DEPENDS cli_encode
		PASS_REGULAR_EXPRESSION "\\[N0CALL\\] hello from the cli")

	# Message from a text file with a BOM and Windows line endings.
	string(ASCII 239 187 191 _bom)
	file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/cli_test.txt" "${_bom}from a file\r\nsecond line\r\n")
	add_test(NAME cli_encode_file
		COMMAND chattergram-cli encode -c N0CALL -i cli_test.txt -o cli_test_file.wav)
	add_test(NAME cli_decode_file COMMAND chattergram-cli decode --json cli_test_file.wav)
	set_tests_properties(cli_decode_file PROPERTIES
		DEPENDS cli_encode_file
		PASS_REGULAR_EXPRESSION "\"message\":\"from a file\\\\nsecond line\"")
endif()

if(CHATTERGRAM_BUILD_APP)
	add_subdirectory(app)
endif()

# Debian package (tools/build-deb.sh): cpack -G DEB in the build directory.
# Library dependencies are found by dpkg-shlibdeps, so a package fits the
# distribution it was built on (Qt package names differ between releases).
if(UNIX AND NOT APPLE AND NOT ANDROID)
	set(CPACK_PACKAGE_NAME chattergram)
	set(CPACK_PACKAGE_VERSION "${CHATTERGRAM_VERSION_STRING}")
	set(CPACK_PACKAGE_DESCRIPTION_SUMMARY
		"Text messages over audio for amateur radio (Rattlegram compatible)")
	set(CPACK_PACKAGE_CONTACT "Mike Case <w8msc.radio@gmail.com>")
	set(CPACK_PACKAGE_HOMEPAGE_URL "https://github.com/w8msc/chattergram")
	set(CPACK_DEBIAN_PACKAGE_SECTION hamradio)
	set(CPACK_DEBIAN_PACKAGE_SHLIBDEPS ON)
	# The X11/Wayland platform plugins are loaded at runtime, not linked.
	set(CPACK_DEBIAN_PACKAGE_DEPENDS "qt6-qpa-plugins")
	# extra-xdg-menus adds the Ham Radio group to desktop menus:
	# chattergram.desktop is only in that category, so without the group it
	# would be listed under Other. The location plugins (GeoClue) serve <GPS>
	# without a serial GPS receiver.
	set(CPACK_DEBIAN_PACKAGE_RECOMMENDS "extra-xdg-menus, libqt6positioning6-plugins, geoclue-2.0")
	set(CHATTERGRAM_DEB_SUFFIX "" CACHE STRING "Distribution tag in the .deb file name, e.g. debian12")
	set(_deb_suffix)
	if(CHATTERGRAM_DEB_SUFFIX)
		set(_deb_suffix "_${CHATTERGRAM_DEB_SUFFIX}")
	endif()
	set(CPACK_DEBIAN_FILE_NAME "chattergram_${CHATTERGRAM_VERSION_STRING}${_deb_suffix}_amd64.deb")
	set(CPACK_GENERATOR DEB)
	include(CPack)
endif()
