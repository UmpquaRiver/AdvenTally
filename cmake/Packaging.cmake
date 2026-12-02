# Packaging via CPack. The Qt runtime is bundled by the deploy script that
# src/app/CMakeLists.txt registers (windeployqt / macdeployqt / Linux deploy).
#   Windows : NSIS installer (adds the firewall rule) + ZIP
#   macOS   : DMG (DragNDrop)
#   Linux   : TGZ; the AppImage is built from the same install tree by
#             packaging/linux/make-appimage.sh
set(CPACK_PACKAGE_NAME "AdvenTally")
set(CPACK_PACKAGE_VENDOR "AdvenTally contributors")
set(CPACK_PACKAGE_VERSION "${PROJECT_VERSION}")
set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "${PROJECT_DESCRIPTION}")
set(CPACK_RESOURCE_FILE_LICENSE "${CMAKE_SOURCE_DIR}/LICENSE")
set(CPACK_PACKAGE_INSTALL_DIRECTORY "AdvenTally")
set(CPACK_STRIP_FILES ON)
# Pass every CPACK_ value through unchanged (the NSIS snippets below contain
# quotes and backslashes).
set(CPACK_VERBATIM_VARIABLES ON)

if(WIN32)
    set(CPACK_GENERATOR "NSIS;ZIP")
    set(CPACK_SYSTEM_NAME "windows-x64")

    set(CPACK_NSIS_DISPLAY_NAME "AdvenTally")
    set(CPACK_NSIS_PACKAGE_NAME "AdvenTally ${PROJECT_VERSION}")
    set(CPACK_NSIS_MUI_ICON "${CMAKE_SOURCE_DIR}/packaging/windows/AdvenTally.ico")
    set(CPACK_NSIS_MUI_UNIICON "${CMAKE_SOURCE_DIR}/packaging/windows/AdvenTally.ico")
    set(CPACK_NSIS_INSTALLED_ICON_NAME "bin\\AdvenTally.exe")
    set(CPACK_NSIS_URL_INFO_ABOUT "https://github.com/UmpquaRiver/AdvenTally")
    set(CPACK_NSIS_ENABLE_UNINSTALL_BEFORE_INSTALL ON)
    set(CPACK_NSIS_EXECUTABLES_DIRECTORY "bin")
    set(CPACK_PACKAGE_EXECUTABLES "AdvenTally;AdvenTally")
    set(CPACK_CREATE_DESKTOP_LINKS "AdvenTally")
    set(CPACK_NSIS_MUI_FINISHPAGE_RUN "AdvenTally.exe")
    # Phones must reach the web remote, and the switcher answers over UDP.
    # A rule for the program (not a port) keeps working when the admin
    # changes the port. All profiles: venue networks are often "Public".
    set(CPACK_NSIS_EXTRA_INSTALL_COMMANDS [=[
  nsExec::ExecToLog 'netsh advfirewall firewall delete rule name="AdvenTally"'
  nsExec::ExecToLog 'netsh advfirewall firewall add rule name="AdvenTally" description="AdvenTally tally remotes and switchers" dir=in action=allow program="$INSTDIR\bin\AdvenTally.exe" enable=yes profile=any'
]=])
    set(CPACK_NSIS_EXTRA_UNINSTALL_COMMANDS [=[
  nsExec::ExecToLog 'netsh advfirewall firewall delete rule name="AdvenTally"'
]=])
elseif(APPLE)
    set(CPACK_GENERATOR "DragNDrop")
    set(CPACK_SYSTEM_NAME "macos-universal")
    set(CPACK_DMG_VOLUME_NAME "AdvenTally")
    # Sign after the Qt deploy step and before the DMG is built.
    set(CPACK_PRE_BUILD_SCRIPTS "${CMAKE_SOURCE_DIR}/packaging/macos/sign.cmake")
    # DragNDrop adds the "drag to Applications" symlink itself.
else()
    set(CPACK_GENERATOR "TGZ")
    set(CPACK_SYSTEM_NAME "linux-${CMAKE_SYSTEM_PROCESSOR}")
endif()

include(CPack)
