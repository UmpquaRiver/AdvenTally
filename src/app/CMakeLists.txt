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

qt_add_qml_module(adventally
    URI AdvenTally
    # Keep the module directory away from the "AdvenTally" executable name.
    OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/qml/AdvenTally"
    SOURCES
        corehost.h
        corehost.cpp
        permissionprobe.h
        permissionprobe.cpp
    QML_FILES
        qml/Main.qml
)

if(APPLE)
    set(_icns "${CMAKE_SOURCE_DIR}/packaging/macos/AdvenTally.icns")
    target_sources(adventally PRIVATE "${_icns}")
    set_source_files_properties("${_icns}" PROPERTIES MACOSX_PACKAGE_LOCATION "Resources")
elseif(WIN32)
    target_sources(adventally PRIVATE "${CMAKE_SOURCE_DIR}/packaging/windows/adventally.rc")
endif()

target_link_libraries(adventally PRIVATE
    AdvenTally::core
    Qt6::Gui
    Qt6::Network
    Qt6::Qml
    Qt6::Quick
    Qt6::QuickControls2
)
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
    install(FILES "${CMAKE_SOURCE_DIR}/packaging/linux/org.adventally.AdvenTally.desktop"
            DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
    install(FILES "${CMAKE_SOURCE_DIR}/packaging/linux/adventally.png"
            DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/512x512/apps
            RENAME org.adventally.AdvenTally.png)
endif()
