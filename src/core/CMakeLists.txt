# libadventally-core: everything that is not UI. QtCore/QtNetwork only.
qt_add_library(adventally_core STATIC
    adapters/atem/atemconnection.cpp
    adapters/atem/atemconnection.h
    adapters/atem/atemprotocol.cpp
    adapters/atem/atemprotocol.h
    domain/tally.cpp
    domain/tally.h
    version.h
)
add_library(AdvenTally::core ALIAS adventally_core)

target_include_directories(adventally_core PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(adventally_core PUBLIC Qt6::Core Qt6::Network)
target_compile_definitions(adventally_core PUBLIC
    ADVENTALLY_VERSION="${PROJECT_VERSION}"
    QT_NO_CAST_FROM_ASCII
    QT_NO_CAST_TO_ASCII)
adventally_set_warnings(adventally_core)
