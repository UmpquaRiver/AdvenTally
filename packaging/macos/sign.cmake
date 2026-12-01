# CPack pre-build script (macOS): sign the .app before the DMG is created.
#
# Identity comes from the MACOS_SIGN_IDENTITY environment variable:
#   unset / "-"  -> ad-hoc signature (runs on Apple Silicon; permissions reset per update)
#   "<name>"     -> a certificate in the keychain, e.g. the project's free
#                   self-signed cert, so macOS keeps mic / Local Network
#                   permissions across updates (docs/overhaul-plan.md §7.2).
set(_identity "$ENV{MACOS_SIGN_IDENTITY}")
if(NOT _identity)
    set(_identity "-")
endif()

# Sign exactly our bundle. Never glob: the DMG staging folder also holds the
# "Applications" symlink, and a glob would follow it into /Applications.
set(_apps "")
foreach(_candidate "${CPACK_TEMPORARY_INSTALL_DIRECTORY}/AdvenTally.app"
                   "${CPACK_TEMPORARY_INSTALL_DIRECTORY}/ALL_IN_ONE/AdvenTally.app")
    if(IS_DIRECTORY "${_candidate}" AND NOT IS_SYMLINK "${_candidate}")
        list(APPEND _apps "${_candidate}")
    endif()
endforeach()
if(NOT _apps)
    message(FATAL_ERROR "sign.cmake: AdvenTally.app not found under ${CPACK_TEMPORARY_INSTALL_DIRECTORY}")
endif()

foreach(_app IN LISTS _apps)
    message(STATUS "Signing ${_app} with identity '${_identity}'")
    execute_process(
        COMMAND codesign --force --deep --timestamp=none --sign "${_identity}" "${_app}"
        RESULT_VARIABLE _rc)
    if(NOT _rc EQUAL 0)
        message(FATAL_ERROR "codesign failed (${_rc})")
    endif()
    execute_process(COMMAND codesign --verify --deep --strict "${_app}" RESULT_VARIABLE _rc)
    if(NOT _rc EQUAL 0)
        message(FATAL_ERROR "codesign --verify failed (${_rc})")
    endif()
endforeach()
