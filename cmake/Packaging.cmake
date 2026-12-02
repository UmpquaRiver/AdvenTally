# Packaging via CPack. The Qt runtime is bundled by the deploy script that
# src/app/CMakeLists.txt registers (windeployqt / macdeployqt / Linux deploy).
#   Windows : NSIS installer (adds the firewall rule) + ZIP
#   macOS   : DMG (DragNDrop)
#   Linux   : DEB or RPM (ADVENTALLY_LINUX_PACKAGE=ON), built in CI for the
#             newest Ubuntu LTS and Fedora releases
#             (packaging/linux/latest-releases.py). Qt is bundled under
#             /opt/adventally because older LTS releases ship an older Qt.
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
elseif(ADVENTALLY_LINUX_PACKAGE)
    find_program(_dpkg_deb dpkg-deb)
    find_program(_rpmbuild rpmbuild)
    if(_dpkg_deb)
        set(CPACK_GENERATOR "DEB")
    elseif(_rpmbuild)
        set(CPACK_GENERATOR "RPM")
    else()
        message(WARNING "Neither dpkg-deb nor rpmbuild found: cpack has no Linux package to build")
    endif()
    set(_distro "${ADVENTALLY_PACKAGE_DISTRO}")
    if(NOT _distro)
        set(_distro "linux")
    endif()
    set(CPACK_PACKAGING_INSTALL_PREFIX "${CMAKE_INSTALL_PREFIX}")
    set(CPACK_PACKAGE_CONTACT "https://github.com/UmpquaRiver/AdvenTally/issues")
    set(CPACK_PACKAGE_DESCRIPTION
        "Phones and tablets act as tally lights in the browser, driven by ATEM, vMix, OBS or TSL sources, with operator messaging. Includes its own copy of Qt in /opt/adventally.")

    # Debian / Ubuntu
    set(CPACK_DEBIAN_PACKAGE_NAME "adventally")
    string(REPLACE "-" "" _deb_suffix "${_distro}") # ubuntu-24.04 -> ubuntu24.04
    set(CPACK_DEBIAN_PACKAGE_RELEASE "1~${_deb_suffix}")
    set(CPACK_DEBIAN_FILE_NAME "AdvenTally-${PROJECT_VERSION}-${_distro}-amd64.deb")
    set(CPACK_DEBIAN_PACKAGE_SECTION "video")
    set(CPACK_DEBIAN_PACKAGE_HOMEPAGE "${PROJECT_HOMEPAGE_URL}")
    # System libraries (X11/Wayland, GL, fonts, ...) become Depends; the
    # bundled Qt libraries are found next to the app.
    set(CPACK_DEBIAN_PACKAGE_SHLIBDEPS ON)
    set(CPACK_DEBIAN_PACKAGE_SHLIBDEPS_PRIVATE_DIRS
        "${CMAKE_BINARY_DIR}/_CPack_Packages/Linux/DEB/AdvenTally-${PROJECT_VERSION}-Linux${CMAKE_INSTALL_PREFIX}/lib")

    # Fedora
    set(CPACK_RPM_PACKAGE_NAME "adventally")
    set(CPACK_RPM_PACKAGE_RELEASE "1")
    set(CPACK_RPM_PACKAGE_RELEASE_DIST ON)
    set(CPACK_RPM_FILE_NAME "AdvenTally-${PROJECT_VERSION}-${_distro}-x86_64.rpm")
    set(CPACK_RPM_PACKAGE_LICENSE "GPL-3.0-or-later")
    set(CPACK_RPM_PACKAGE_URL "${PROJECT_HOMEPAGE_URL}")
    set(CPACK_RPM_PACKAGE_AUTOREQ ON)
    # Provides stay on (rpm needs the package's own config(...) provide);
    # the bundled libraries are kept out of them below.
    set(CPACK_RPM_PACKAGE_AUTOPROV ON)
    set(CPACK_RPM_PACKAGE_RELOCATABLE OFF)
    # Requires come from the ELF files, minus the libraries we bundle. No
    # build-id links or debuginfo: those would clash with system packages.
    # $ORIGIN-relative RPATHs are how the bundle finds its Qt.
    set(CPACK_RPM_SPEC_MORE_DEFINE [=[
%global __requires_exclude ^lib(Qt6|icu)
%global __provides_exclude_from ^/opt/adventally/
%global _build_id_links none
%global debug_package %{nil}
%global __brp_check_rpaths %{nil}
%global __arch_install_post %{nil}
]=])
    # CPack marks files installed outside the prefix as %config; these are
    # not configuration, so list them as plain files.
    set(CPACK_RPM_USER_FILELIST
        "%attr(0755,root,root) /usr/bin/adventally"
        "%attr(0644,root,root) /usr/share/applications/org.adventally.AdvenTally.desktop"
        "%attr(0644,root,root) /usr/share/icons/hicolor/512x512/apps/org.adventally.AdvenTally.png")
    set(CPACK_RPM_EXCLUDE_FROM_AUTO_FILELIST_ADDITION
        /opt /usr/share/applications /usr/share/icons /usr/share/icons/hicolor
        /usr/share/icons/hicolor/512x512 /usr/share/icons/hicolor/512x512/apps)
endif()

include(CPack)
