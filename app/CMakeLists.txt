find_package(Qt6 6.5 REQUIRED COMPONENTS Widgets)
qt_standard_project_setup()

qt_add_executable(orthogram WIN32 MACOSX_BUNDLE
	appearance.cc
	appearance.hh
	macro_dialog.cc
	macro_dialog.hh
	macros.cc
	macros.hh
	main.cc
	main_window.cc
	main_window.hh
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

target_link_libraries(orthogram PRIVATE orthogram_core orthogram_audio Qt6::Widgets)
target_compile_definitions(orthogram PRIVATE ORTHOGRAM_VERSION="${PROJECT_VERSION}")

set(_icon_png "${CMAKE_CURRENT_SOURCE_DIR}/icons/orthogram.png") # tools/make_icon.py
# Embed the icon as :/orthogram.png for the window icon.
set_source_files_properties("${_icon_png}" PROPERTIES QT_RESOURCE_ALIAS orthogram.png)
qt_add_resources(orthogram icons PREFIX / FILES "${_icon_png}")

if(APPLE)
	# Build an .icns from the icon.
	set(_iconset "${CMAKE_CURRENT_BINARY_DIR}/orthogram.iconset")
	set(_icns "${CMAKE_CURRENT_BINARY_DIR}/orthogram.icns")
	set(_icon_cmds)
	foreach(size 16 32 128 256)
		math(EXPR size2 "${size} * 2")
		list(APPEND _icon_cmds
			COMMAND sips -z ${size} ${size} "${_icon_png}" --out "${_iconset}/icon_${size}x${size}.png" >/dev/null
			COMMAND sips -z ${size2} ${size2} "${_icon_png}" --out "${_iconset}/icon_${size}x${size}@2x.png" >/dev/null)
	endforeach()
	add_custom_command(OUTPUT "${_icns}"
		COMMAND ${CMAKE_COMMAND} -E make_directory "${_iconset}"
		${_icon_cmds}
		COMMAND iconutil -c icns "${_iconset}" -o "${_icns}"
		DEPENDS "${_icon_png}"
		VERBATIM)
	target_sources(orthogram PRIVATE "${_icns}")
	set_source_files_properties("${_icns}" PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
	# Ship the licences inside the bundle (Contents/Resources).
	set(_licenses "${CMAKE_CURRENT_SOURCE_DIR}/../LICENSE" "${CMAKE_CURRENT_SOURCE_DIR}/../THIRD_PARTY_NOTICES.md")
	target_sources(orthogram PRIVATE ${_licenses})
	set_source_files_properties(${_licenses} PROPERTIES MACOSX_PACKAGE_LOCATION Resources)

	set_target_properties(orthogram PROPERTIES
		OUTPUT_NAME OrthoGram
		MACOSX_BUNDLE_INFO_PLIST "${CMAKE_CURRENT_SOURCE_DIR}/Info.plist.in"
		MACOSX_BUNDLE_BUNDLE_NAME OrthoGram
		MACOSX_BUNDLE_GUI_IDENTIFIER org.orthogram.OrthoGram
		MACOSX_BUNDLE_ICON_FILE orthogram.icns
		MACOSX_BUNDLE_SHORT_VERSION_STRING "${PROJECT_VERSION}"
		MACOSX_BUNDLE_BUNDLE_VERSION "${PROJECT_VERSION}")
endif()

if(UNIX AND NOT APPLE)
	include(GNUInstallDirs)
	install(TARGETS orthogram RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
	install(FILES orthogram.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications
		RENAME org.orthogram.OrthoGram.desktop)
	install(FILES "${_icon_png}" DESTINATION ${CMAKE_INSTALL_DATADIR}/pixmaps
		RENAME org.orthogram.OrthoGram.png)
	install(FILES ../LICENSE ../THIRD_PARTY_NOTICES.md DESTINATION ${CMAKE_INSTALL_DOCDIR})
else()
	install(TARGETS orthogram BUNDLE DESTINATION .)
endif()

if(ORTHOGRAM_BUILD_TESTS)
	# Same sources as the app minus main.cc, plus the test driver.
	get_target_property(_app_sources orthogram SOURCES)
	list(FILTER _app_sources EXCLUDE REGEX "(main\\.cc|\\.icns|\\.png|LICENSE|\\.md)$")
	qt_add_executable(app_tests ../tests/app_tests.cc ${_app_sources})
	target_include_directories(app_tests PRIVATE .)
	target_link_libraries(app_tests PRIVATE orthogram_core orthogram_audio Qt6::Widgets)
	target_compile_definitions(app_tests PRIVATE ORTHOGRAM_VERSION="${PROJECT_VERSION}")
	add_test(NAME app_tests COMMAND app_tests)
endif()
