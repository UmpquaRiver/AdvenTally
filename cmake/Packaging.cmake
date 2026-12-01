# Packaging via CPack. The Qt runtime is bundled by the deploy script that
# src/app/CMakeLists.txt registers (windeployqt / macdeployqt / Linux deploy).
#   Windows : ZIP (installer arrives in Phase 2)
#   macOS   : DMG (DragNDrop)
#   Linux   : TGZ  (AppImage is built in CI with linuxdeploy)
set(CPACK_PACKAGE_NAME "AdvenTally")
set(CPACK_PACKAGE_VENDOR "AdvenTally contributors")
set(CPACK_PACKAGE_VERSION "${PROJECT_VERSION}")
set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "${PROJECT_DESCRIPTION}")
set(CPACK_RESOURCE_FILE_LICENSE "${CMAKE_SOURCE_DIR}/LICENSE")
set(CPACK_PACKAGE_INSTALL_DIRECTORY "AdvenTally")
set(CPACK_STRIP_FILES ON)

if(WIN32)
    set(CPACK_GENERATOR "ZIP")
    set(CPACK_SYSTEM_NAME "windows-x64")
elseif(APPLE)
    set(CPACK_GENERATOR "DragNDrop")
    set(CPACK_SYSTEM_NAME "macos-universal")
    set(CPACK_DMG_VOLUME_NAME "AdvenTally")
    # Sign after the Qt deploy step and before the DMG is built.
    set(CPACK_PRE_BUILD_SCRIPTS "${CMAKE_SOURCE_DIR}/packaging/macos/sign.cmake")
    # "Drag AdvenTally to Applications" shortcut inside the DMG.
    install(CODE [[
        if(CMAKE_INSTALL_PREFIX MATCHES "_CPack_Packages")
            execute_process(COMMAND ln -sfn /Applications "$ENV{DESTDIR}${CMAKE_INSTALL_PREFIX}/Applications")
        endif()
    ]])
else()
    set(CPACK_GENERATOR "TGZ")
    set(CPACK_SYSTEM_NAME "linux-${CMAKE_SYSTEM_PROCESSOR}")
endif()

include(CPack)
