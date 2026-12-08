# Push-to-talk dependencies, built from source at pinned versions so every
# platform (including the universal macOS build) gets the same code:
#   miniaudio      microphone capture (WASAPI / CoreAudio / PulseAudio, ALSA)
#   Opus           speech encoding
#   libdatachannel WebRTC to the phones (ICE, DTLS-SRTP, RTP), on Mbed TLS
#
# They are static libraries linked into the app. Their directories are
# EXCLUDE_FROM_ALL, so their own install rules are not part of the app's
# install and no headers or archives end up in an installer (the
# "ThirdParty" component name below is a second guard).
include(FetchContent)

function(adventally_fetch_audio_deps)
    set(CMAKE_INSTALL_DEFAULT_COMPONENT_NAME ThirdParty)
    set(BUILD_SHARED_LIBS OFF)
    set(BUILD_TESTING OFF)
    set(CMAKE_POSITION_INDEPENDENT_CODE ON)
    # Third-party code keeps its own warnings; ours are -Werror.
    set(CMAKE_COMPILE_WARNING_AS_ERROR OFF)

    FetchContent_Declare(miniaudio
        GIT_REPOSITORY https://github.com/mackron/miniaudio.git
        GIT_TAG 0.11.25
        GIT_SHALLOW TRUE
        SOURCE_SUBDIR no-cmake) # just the sources; compiled below
    FetchContent_Declare(opus
        GIT_REPOSITORY https://github.com/xiph/opus.git
        GIT_TAG v1.5.2
        GIT_SHALLOW TRUE)
    FetchContent_Declare(mbedtls
        GIT_REPOSITORY https://github.com/Mbed-TLS/mbedtls.git
        GIT_TAG v3.6.8
        GIT_SHALLOW TRUE
        GIT_SUBMODULES framework)
    FetchContent_Declare(libdatachannel
        GIT_REPOSITORY https://github.com/paullouisageneau/libdatachannel.git
        GIT_TAG v0.24.9
        GIT_SHALLOW TRUE
        GIT_SUBMODULES deps/plog deps/usrsctp deps/libjuice deps/libsrtp)

    # ---- Opus ----
    set(OPUS_BUILD_PROGRAMS OFF CACHE BOOL "" FORCE)
    set(OPUS_BUILD_TESTING OFF CACHE BOOL "" FORCE)
    set(OPUS_BUILD_SHARED_LIBRARY OFF CACHE BOOL "" FORCE)
    set(OPUS_INSTALL_PKG_CONFIG_MODULE OFF CACHE BOOL "" FORCE)
    set(OPUS_INSTALL_CMAKE_CONFIG_MODULE OFF CACHE BOOL "" FORCE)
    list(LENGTH CMAKE_OSX_ARCHITECTURES _archs)
    if(_archs GREATER 1)
        # One compile for arm64 and x86_64: the per-CPU intrinsics checks
        # cannot work. One mono speech encoder does not need them.
        set(OPUS_DISABLE_INTRINSICS ON CACHE BOOL "" FORCE)
    endif()

    # ---- Mbed TLS (DTLS for WebRTC) ----
    set(ENABLE_PROGRAMS OFF CACHE BOOL "" FORCE)
    set(ENABLE_TESTING OFF CACHE BOOL "" FORCE)
    set(MBEDTLS_FATAL_WARNINGS OFF CACHE BOOL "" FORCE)
    set(USE_STATIC_MBEDTLS_LIBRARY ON CACHE BOOL "" FORCE)
    set(USE_SHARED_MBEDTLS_LIBRARY OFF CACHE BOOL "" FORCE)
    set(DISABLE_PACKAGE_CONFIG_AND_INSTALL ON CACHE BOOL "" FORCE)

    # ---- libdatachannel: media only, no WebSocket client, on Mbed TLS ----
    set(USE_MBEDTLS ON CACHE BOOL "" FORCE)
    # libSRTP uses its built-in AES/HMAC: libdatachannel on Mbed TLS only
    # negotiates SRTP_AES128_CM_HMAC_SHA1_80, which needs nothing more.
    set(ENABLE_MBEDTLS OFF CACHE BOOL "" FORCE)
    set(NO_WEBSOCKET ON CACHE BOOL "" FORCE)
    set(NO_EXAMPLES ON CACHE BOOL "" FORCE)
    set(NO_TESTS ON CACHE BOOL "" FORCE)
    set(WARNINGS_AS_ERRORS OFF CACHE BOOL "" FORCE)
    set(ENABLE_WARNINGS_AS_ERRORS OFF CACHE BOOL "" FORCE) # libSRTP
    set(LIBSRTP_TEST_APPS OFF CACHE BOOL "" FORCE)
    set(NO_SERVER ON CACHE BOOL "" FORCE)                  # libjuice: no STUN/TURN server

    FetchContent_MakeAvailable(miniaudio opus mbedtls)

    # Every target that includes Mbed TLS headers must see the same options.
    foreach(_t IN ITEMS mbedcrypto mbedx509 mbedtls)
        target_include_directories(${_t} PUBLIC "${PROJECT_SOURCE_DIR}/cmake/mbedtls")
        target_compile_definitions(${_t} PUBLIC MBEDTLS_USER_CONFIG_FILE="adventally_mbedtls_config.h")
    endforeach()
    add_library(MbedTLS::MbedTLS INTERFACE IMPORTED GLOBAL)
    target_link_libraries(MbedTLS::MbedTLS INTERFACE mbedtls mbedx509 mbedcrypto)

    FetchContent_MakeAvailable(libdatachannel)

    # Build only what the app links.
    foreach(_dir IN ITEMS "${opus_SOURCE_DIR}" "${mbedtls_SOURCE_DIR}" "${libdatachannel_SOURCE_DIR}")
        set_property(DIRECTORY "${_dir}" PROPERTY EXCLUDE_FROM_ALL ON)
    endforeach()

    # Their headers are not held to the app's warnings (-Wshadow, -Wold-style-cast...).
    foreach(_t IN ITEMS opus datachannel-static mbedtls mbedx509 mbedcrypto)
        get_target_property(_inc ${_t} INTERFACE_INCLUDE_DIRECTORIES)
        if(_inc)
            set_property(TARGET ${_t} APPEND PROPERTY INTERFACE_SYSTEM_INCLUDE_DIRECTORIES ${_inc})
        endif()
    endforeach()

    add_library(adventally_miniaudio STATIC "${miniaudio_SOURCE_DIR}/miniaudio.c")
    target_include_directories(adventally_miniaudio SYSTEM PUBLIC "${miniaudio_SOURCE_DIR}")
    # Capture only: no decoders, encoders, generators or the node graph.
    target_compile_definitions(adventally_miniaudio PUBLIC
        MA_NO_DECODING MA_NO_ENCODING MA_NO_GENERATION MA_NO_RESOURCE_MANAGER MA_NO_NODE_GRAPH MA_NO_ENGINE)
    if(APPLE)
        target_link_libraries(adventally_miniaudio PUBLIC "-framework CoreFoundation" "-framework CoreAudio" "-framework AudioToolbox")
    elseif(UNIX)
        target_link_libraries(adventally_miniaudio PUBLIC ${CMAKE_DL_LIBS} pthread m)
    endif()
endfunction()

adventally_fetch_audio_deps()
