# The admin UI (QML module + its C++ types) as a static library, so the
# app and the QML tests (tests/qml) use the very same module.
qt_add_library(adventally_ui STATIC)

# Theme is a QML singleton (colors shared by every screen).
set_source_files_properties(qml/Theme.qml PROPERTIES QT_QML_SINGLETON_TYPE TRUE)

qt_add_qml_module(adventally_ui
    URI AdvenTally
    VERSION 1.0
    OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/qml/AdvenTally"
    SOURCES
        corehost.h
        corehost.cpp
        desktop.h
        desktop.cpp
        pttkey.h
        pttkey.cpp
        logsink.h
        logsink.cpp
        qrimageprovider.h
        qrimageprovider.cpp
        rowmodel.h
        rowmodel.cpp
    QML_FILES
        qml/Main.qml
        qml/Theme.qml
        qml/StationTile.qml
        qml/LivePage.qml
        qml/SourcesPage.qml
        qml/SourceEditor.qml
        qml/StationsPage.qml
        qml/StationEditor.qml
        qml/SettingsPage.qml
        qml/Panel.qml
        qml/ListRow.qml
        qml/Check.qml
        qml/Radio.qml
        qml/StatusDot.qml
)

qt_add_resources(adventally_ui "app_icons"
    PREFIX "/icons"
    BASE "${CMAKE_SOURCE_DIR}/packaging/linux"
    FILES "${CMAKE_SOURCE_DIR}/packaging/linux/adventally.png"
)


target_link_libraries(adventally_ui PUBLIC
    AdvenTally::core
    Qt6::Gui
    Qt6::Network
    Qt6::Qml
    Qt6::Quick
    Qt6::QuickControls2
    Qt6::Widgets
    qrcodegen
)
target_include_directories(adventally_ui PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")

# The push-to-talk key, system-wide where the platform allows it (pttkey.h).
if(WIN32)
    target_sources(adventally_ui PRIVATE pttkey_win.cpp)
elseif(APPLE)
    target_sources(adventally_ui PRIVATE pttkey_mac.cpp)
    target_link_libraries(adventally_ui PRIVATE "-framework Carbon")
else()
    find_path(ADVENTALLY_XCB_INCLUDE_DIR xcb/xcb.h)
    find_library(ADVENTALLY_XCB_LIBRARY xcb)
    if(ADVENTALLY_XCB_INCLUDE_DIR AND ADVENTALLY_XCB_LIBRARY)
        target_sources(adventally_ui PRIVATE pttkey_x11.cpp)
        target_include_directories(adventally_ui SYSTEM PRIVATE "${ADVENTALLY_XCB_INCLUDE_DIR}")
        target_link_libraries(adventally_ui PRIVATE "${ADVENTALLY_XCB_LIBRARY}")
        target_compile_definitions(adventally_ui PRIVATE ADVENTALLY_HAVE_XCB)
    else()
        message(STATUS "libxcb headers not found: the push-to-talk key works inside the app only")
    endif()
endif()
adventally_set_warnings(adventally_ui)

# The desktop application: QML UI shell around libadventally-core.
qt_add_executable(adventally
    headless.cpp
    headless.h
    main.cpp
)

set_target_properties(adventally PROPERTIES
    OUTPUT_NAME "AdvenTally"
    # Qt sets CMAKE_RUNTIME_OUTPUT_DIRECTORY on Windows; keep one layout on every OS.
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}"
    WIN32_EXECUTABLE ON
    MACOSX_BUNDLE ON
    MACOSX_BUNDLE_INFO_PLIST "${CMAKE_SOURCE_DIR}/packaging/macos/Info.plist.in"
    MACOSX_BUNDLE_GUI_IDENTIFIER "org.adventally.AdvenTally"
    MACOSX_BUNDLE_BUNDLE_NAME "AdvenTally"
    MACOSX_BUNDLE_BUNDLE_VERSION "${PROJECT_VERSION}"
    MACOSX_BUNDLE_SHORT_VERSION_STRING "${PROJECT_VERSION}"
    MACOSX_BUNDLE_ICON_FILE "AdvenTally.icns"
)

if(APPLE)
    set(_icns "${CMAKE_SOURCE_DIR}/packaging/macos/AdvenTally.icns")
    target_sources(adventally PRIVATE "${_icns}")
    set_source_files_properties("${_icns}" PROPERTIES MACOSX_PACKAGE_LOCATION "Resources")
elseif(WIN32)
    target_sources(adventally PRIVATE "${CMAKE_SOURCE_DIR}/packaging/windows/adventally.rc")
endif()

target_link_libraries(adventally PRIVATE adventally_ui adventally_uiplugin)
adventally_set_warnings(adventally)

if(UNIX AND NOT APPLE)
    # The Linux deploy step bundles only the xcb platform plugin by default.
    # Ubuntu 24.04+ defaults to Wayland, and CI smoke tests need "offscreen".
    find_package(Qt6 COMPONENTS WaylandClient)
    set(_extra_platform_plugins Qt6::QOffscreenIntegrationPlugin)
    # Wayland needs the platform plugin plus its EGL, xdg-shell and decoration plugins.
    foreach(_p IN ITEMS
            QWaylandIntegrationPlugin
            QWaylandEglPlatformIntegrationPlugin
            QWaylandXdgShellIntegrationPlugin
            QWaylandBradientDecorationPlugin
            QWaylandAdwaitaDecorationPlugin)
        if(TARGET Qt6::${_p})
            list(APPEND _extra_platform_plugins Qt6::${_p})
        endif()
    endforeach()
    qt_import_plugins(adventally INCLUDE ${_extra_platform_plugins})
    # Linking the module makes the deploy step collect its plugin types
    # (wayland-shell-integration, wayland-decoration-client, ...).
    if(TARGET Qt6::WaylandClient)
        target_link_libraries(adventally PRIVATE Qt6::WaylandClient)
    endif()
endif()

# ---- Install + bundle the Qt runtime (windeployqt / macdeployqt / Linux) ----
include(GNUInstallDirs)
install(TARGETS adventally
    BUNDLE  DESTINATION .
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
)

qt_generate_deploy_qml_app_script(
    TARGET adventally
    OUTPUT_SCRIPT adventally_deploy_script
    NO_TRANSLATIONS
)
install(SCRIPT ${adventally_deploy_script})
if(UNIX AND NOT APPLE)
    # Qt's deploy step bundles libdrm, but it belongs to the system's graphics
    # stack: a bundled copy can be older than the system's Mesa needs. (Not
    # via POST_EXCLUDE_REGEXES: that replaces Qt's list of system libraries.)
    install(CODE [[
        file(GLOB _drm "$ENV{DESTDIR}${CMAKE_INSTALL_PREFIX}/lib/libdrm.so*")
        if(_drm)
            file(REMOVE ${_drm})
        endif()
    ]])
endif()

# The deploy step bundles the QML modules found by Qt's import scan of this
# directory. That scan belongs to the executable, which has no QML files of
# its own (they are in adventally_ui), so by default it never re-runs when a
# screen adds an import. Make it depend on the UI's QML files. Deferred:
# Qt creates the scan command when it finalizes the target.
get_target_property(_ui_qml adventally_ui QT_QML_MODULE_QML_FILES)
function(_adventally_rescan_on_qml_change)
    add_custom_command(OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/.qt/qml_imports/adventally_build.cmake"
                       APPEND DEPENDS ${ARGN})
endfunction()
cmake_language(DEFER CALL _adventally_rescan_on_qml_change ${_ui_qml})

if(UNIX AND NOT APPLE)
    if(ADVENTALLY_LINUX_PACKAGE)
        # .deb / .rpm: the app and its bundled Qt live in /opt/adventally
        # (CMAKE_INSTALL_PREFIX); the launcher, menu entry and icon go where
        # the desktop finds them.
        file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/adventally.sh" CONTENT
             "#!/bin/sh\nexec \"${CMAKE_INSTALL_PREFIX}/${CMAKE_INSTALL_BINDIR}/AdvenTally\" \"$@\"\n")
        install(PROGRAMS "${CMAKE_CURRENT_BINARY_DIR}/adventally.sh" DESTINATION /usr/bin RENAME adventally)
        set(_share /usr/share)
    else()
        set(_share ${CMAKE_INSTALL_DATADIR})
    endif()
    install(FILES "${CMAKE_SOURCE_DIR}/packaging/linux/org.adventally.AdvenTally.desktop"
            DESTINATION ${_share}/applications)
    install(FILES "${CMAKE_SOURCE_DIR}/packaging/linux/adventally.png"
            DESTINATION ${_share}/icons/hicolor/512x512/apps
            RENAME org.adventally.AdvenTally.png)
endif()
