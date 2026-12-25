find_package(Qt6 6.4 REQUIRED COMPONENTS Widgets)
qt_standard_project_setup()
if(QT_KNOWN_POLICY_QTP0002)
	qt_policy(SET QTP0002 NEW) # Android path properties are plain paths
endif()

qt_add_executable(chattergram WIN32 MACOSX_BUNDLE
	appearance.cc
	appearance.hh
	gps_source.cc
	gps_source.hh
	macro_dialog.cc
	macro_dialog.hh
	macros.cc
	macros.hh
	keep_awake.cc
	keep_awake.hh
	main.cc
	main_window.cc
	main_window.hh
	notice_dialog.cc
	notice_dialog.hh
	modem_worker.cc
	modem_worker.hh
	rx_view.cc
	rx_view.hh
	settings.cc
	settings.hh
	settings_dialog.cc
	settings_dialog.hh
	spectrum_view.cc
	spectrum_view.hh)

target_link_libraries(chattergram PRIVATE chattergram_core chattergram_audio chattergram_ptt chattergram_gps Qt6::Widgets)

# The computer's location for <GPS> (gps_source.cc), when Qt Positioning is
# installed (qt6-positioning-dev on Debian and Ubuntu; included in Homebrew's
# qt). Without it only a serial GPS receiver can be used.
find_package(Qt6 QUIET COMPONENTS Positioning)
set(_positioning_libs)
if(TARGET Qt6::Positioning AND NOT ANDROID)
	set(_positioning_libs Qt6::Positioning)
	target_link_libraries(chattergram PRIVATE Qt6::Positioning)
	target_compile_definitions(chattergram PRIVATE CHATTERGRAM_HAVE_POSITIONING)
	message(STATUS "GPS: the computer's location through Qt Positioning")
else()
	message(STATUS "GPS: serial receivers only (Qt Positioning not found)")
endif()

# Keeping the computer awake (keep_awake.cc): IOKit on macOS, the session
# manager over D-Bus on Linux when Qt DBus is installed.
set(_keep_awake_libs)
if(APPLE)
	list(APPEND _keep_awake_libs "-framework IOKit" "-framework CoreFoundation")
elseif(UNIX AND NOT ANDROID)
	find_package(Qt6 QUIET COMPONENTS DBus)
	if(TARGET Qt6::DBus)
		list(APPEND _keep_awake_libs Qt6::DBus)
		target_compile_definitions(chattergram PRIVATE CHATTERGRAM_HAVE_DBUS)
	endif()
endif()
target_link_libraries(chattergram PRIVATE ${_keep_awake_libs})
chattergram_use_version(chattergram)

set(_icon_png "${CMAKE_CURRENT_SOURCE_DIR}/icons/chattergram.png") # tools/make_icon.py
# Embed the icon as :/chattergram.png for the window icon.
set_source_files_properties("${_icon_png}" PROPERTIES QT_RESOURCE_ALIAS chattergram.png)
qt_add_resources(chattergram icons PREFIX / FILES "${_icon_png}")

if(APPLE)
	# Build an .icns from the icon.
	set(_iconset "${CMAKE_CURRENT_BINARY_DIR}/chattergram.iconset")
	set(_icns "${CMAKE_CURRENT_BINARY_DIR}/chattergram.icns")
	set(_icon_cmds)
	foreach(size 16 32 128 256)
		math(EXPR size2 "${size} * 2")
		list(APPEND _icon_cmds
			COMMAND sips -z ${size} ${size} "${_icon_png}" --out "${_iconset}/icon_${size}x${size}.png"
			COMMAND sips -z ${size2} ${size2} "${_icon_png}" --out "${_iconset}/icon_${size}x${size}@2x.png")
	endforeach()
	add_custom_command(OUTPUT "${_icns}"
		COMMAND ${CMAKE_COMMAND} -E make_directory "${_iconset}"
		${_icon_cmds}
		COMMAND iconutil -c icns "${_iconset}" -o "${_icns}"
		DEPENDS "${_icon_png}"
		VERBATIM)
	target_sources(chattergram PRIVATE "${_icns}")
	set_source_files_properties("${_icns}" PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
	# Ship the licences inside the bundle (Contents/Resources).
	set(_licenses "${CMAKE_CURRENT_SOURCE_DIR}/../LICENSE" "${CMAKE_CURRENT_SOURCE_DIR}/../THIRD_PARTY_NOTICES.md")
	target_sources(chattergram PRIVATE ${_licenses})
	set_source_files_properties(${_licenses} PROPERTIES MACOSX_PACKAGE_LOCATION Resources)

	set_target_properties(chattergram PROPERTIES
		OUTPUT_NAME ChatterGram
		MACOSX_BUNDLE_INFO_PLIST "${CMAKE_CURRENT_SOURCE_DIR}/Info.plist.in"
		MACOSX_BUNDLE_BUNDLE_NAME ChatterGram
		MACOSX_BUNDLE_GUI_IDENTIFIER org.chattergram.ChatterGram
		MACOSX_BUNDLE_ICON_FILE chattergram.icns
		MACOSX_BUNDLE_SHORT_VERSION_STRING "${PROJECT_VERSION}"
		MACOSX_BUNDLE_BUNDLE_VERSION "${PROJECT_VERSION}")
endif()

if(ANDROID)
	# The APK is built by androiddeployqt; app/android holds the manifest
	# (microphone permission) and launcher icons. versionCode from
	# tools/version.sh --code (grows with every commit).
	execute_process(COMMAND sh "${CMAKE_CURRENT_SOURCE_DIR}/../tools/version.sh" --code
		OUTPUT_VARIABLE _version_code OUTPUT_STRIP_TRAILING_WHITESPACE)
	set_target_properties(chattergram PROPERTIES
		QT_ANDROID_PACKAGE_SOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/android"
		QT_ANDROID_PACKAGE_NAME org.chattergram.ChatterGram
		QT_ANDROID_APP_NAME ChatterGram
		QT_ANDROID_VERSION_NAME "${CHATTERGRAM_VERSION_STRING}"
		QT_ANDROID_VERSION_CODE ${_version_code}
		QT_ANDROID_MIN_SDK_VERSION 28
		QT_ANDROID_TARGET_SDK_VERSION 34)
elseif(UNIX AND NOT APPLE)
	include(GNUInstallDirs)
	install(TARGETS chattergram RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
	install(FILES chattergram.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications
		RENAME org.chattergram.ChatterGram.desktop)
	# Icon theme sizes (tools/make_icon.py). The hicolor theme is searched
	# under every XDG data dir, so this also works for a ~/.local prefix.
	foreach(size 256 512)
		install(FILES icons/chattergram-${size}.png
			DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/${size}x${size}/apps
			RENAME org.chattergram.ChatterGram.png)
	endforeach()
	install(FILES ../LICENSE ../THIRD_PARTY_NOTICES.md DESTINATION ${CMAKE_INSTALL_DOCDIR})
else()
	install(TARGETS chattergram BUNDLE DESTINATION .)
endif()

if(CHATTERGRAM_BUILD_TESTS)
	# Same sources as the app minus main.cc, plus the test driver.
	get_target_property(_app_sources chattergram SOURCES)
	list(FILTER _app_sources EXCLUDE REGEX "(main\\.cc|\\.icns|\\.png|LICENSE|\\.md)$")
	qt_add_executable(app_tests ../tests/app_tests.cc ${_app_sources})
	target_include_directories(app_tests PRIVATE .)
	target_link_libraries(app_tests PRIVATE chattergram_core chattergram_audio chattergram_ptt chattergram_gps Qt6::Widgets
		${_keep_awake_libs} ${_positioning_libs})
	if(_positioning_libs)
		target_compile_definitions(app_tests PRIVATE CHATTERGRAM_HAVE_POSITIONING)
	endif()
	if(TARGET Qt6::DBus)
		target_compile_definitions(app_tests PRIVATE CHATTERGRAM_HAVE_DBUS)
	endif()
	chattergram_use_version(app_tests)
	add_test(NAME app_tests COMMAND app_tests)
endif()
