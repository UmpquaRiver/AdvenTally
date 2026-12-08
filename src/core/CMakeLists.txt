# libadventally-core: everything that is not UI (no QtGui).
qt_add_library(adventally_core STATIC
    adapters/atem/atemconnection.cpp
    adapters/atem/atemconnection.h
    adapters/atem/atemprotocol.cpp
    adapters/atem/atemprotocol.h
    adapters/obs/obsmodel.cpp
    adapters/obs/obsmodel.h
    adapters/tsl/tslprotocol.cpp
    adapters/tsl/tslprotocol.h
    adapters/vmix/vmixprotocol.cpp
    adapters/vmix/vmixprotocol.h
    comms/messageservice.cpp
    comms/messageservice.h
    config/appconfig.cpp
    config/appconfig.h
    config/configstore.cpp
    config/configstore.h
    config/paths.cpp
    config/paths.h
    core.cpp
    core.h
    domain/chat.h
    domain/source.h
    domain/station.h
    domain/tally.cpp
    domain/tally.h
    net/gateway.cpp
    net/gateway.h
    sources/atemadapter.cpp
    sources/atemadapter.h
    sources/backoff.h
    sources/obsadapter.cpp
    sources/obsadapter.h
    sources/simadapter.cpp
    sources/simadapter.h
    sources/sourceadapter.h
    sources/sourcemanager.cpp
    sources/sourcemanager.h
    sources/sourcetypes.cpp
    sources/sourcetypes.h
    sources/tsladapter.cpp
    sources/tsladapter.h
    sources/vmixadapter.cpp
    sources/vmixadapter.h
    tally/tallyengine.cpp
    tally/tallyengine.h
    talk/audiocapture.cpp
    talk/audiocapture.h
    talk/rtcpeers.cpp
    talk/rtcpeers.h
    talk/spscring.h
    talk/talkservice.cpp
    talk/talkservice.h
    version.h
)
add_library(AdvenTally::core ALIAS adventally_core)

target_include_directories(adventally_core PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(adventally_core PUBLIC Qt6::Core Qt6::Network Qt6::HttpServer Qt6::WebSockets)
# Push-to-talk (cmake/AudioDeps.cmake).
target_link_libraries(adventally_core PRIVATE adventally_miniaudio opus datachannel-static)
if(WIN32)
    target_link_libraries(adventally_core PRIVATE MbedTLS::MbedTLS) # mbedtls_threading_set_alt
endif()
target_compile_definitions(adventally_core PUBLIC
    ADVENTALLY_VERSION="${PROJECT_VERSION}"
    QT_NO_CAST_FROM_ASCII
    QT_NO_CAST_TO_ASCII)
adventally_set_warnings(adventally_core)

# The web remote, served by the gateway from :/web.
file(GLOB_RECURSE _web_files CONFIGURE_DEPENDS
    RELATIVE "${CMAKE_SOURCE_DIR}/web" "${CMAKE_SOURCE_DIR}/web/*")
list(FILTER _web_files EXCLUDE REGEX "(^|/)\\.")
set(_web_abs "")
foreach(_f IN LISTS _web_files)
    list(APPEND _web_abs "${CMAKE_SOURCE_DIR}/web/${_f}")
endforeach()
qt_add_resources(adventally_core "web"
    PREFIX "/web"
    BASE "${CMAKE_SOURCE_DIR}/web"
    FILES ${_web_abs})
