cmake_minimum_required(VERSION 3.24)

project(AdvenTally
    VERSION 2.0.0
    DESCRIPTION "Tally lights, messaging and talkback for live video production"
    HOMEPAGE_URL "https://github.com/UmpquaRiver/AdvenTally"
    LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

option(ADVENTALLY_BUILD_TESTS "Build unit tests" ON)
option(ADVENTALLY_WARNINGS_AS_ERRORS "Treat compiler warnings as errors" ON)
option(ADVENTALLY_SANITIZE "Build with AddressSanitizer + UBSan (GCC/Clang)" OFF)
option(ADVENTALLY_FUZZ "Build the parser fuzz targets as libFuzzer binaries (Clang)" OFF)
# Linux .deb/.rpm layout: everything under /opt/adventally, plus a launcher
# in /usr/bin and the desktop entry and icon in /usr/share. CI sets this;
# local builds just run build/<preset>/src/app/AdvenTally.
option(ADVENTALLY_LINUX_PACKAGE "Install for a Linux .deb/.rpm (/opt/adventally)" OFF)
set(ADVENTALLY_PACKAGE_DISTRO "" CACHE STRING "Distro tag in Linux package names, e.g. ubuntu-24.04 or fedora-45")
if(ADVENTALLY_LINUX_PACKAGE)
    if(CMAKE_INSTALL_PREFIX_INITIALIZED_TO_DEFAULT)
        set(CMAKE_INSTALL_PREFIX "/opt/adventally" CACHE PATH "Install prefix" FORCE)
    endif()
    # The same layout on every distro (Fedora would default to lib64). Qt's
    # deploy step must then not rewrite plugin RPATHs, which it gets wrong
    # when the package build installs into a staging DESTDIR.
    set(CMAKE_INSTALL_LIBDIR "lib" CACHE PATH "Library directory" FORCE)
endif()

list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")
include(CompilerWarnings)

find_package(Qt6 6.8 REQUIRED COMPONENTS Core Gui Network HttpServer WebSockets Qml Quick QuickControls2 Widgets)
qt_standard_project_setup(REQUIRES 6.8)

if(ADVENTALLY_SANITIZE AND NOT MSVC)
    add_compile_options(-fsanitize=address,undefined -fno-omit-frame-pointer)
    add_link_options(-fsanitize=address,undefined)
endif()
if(ADVENTALLY_FUZZ)
    if(NOT CMAKE_CXX_COMPILER_ID MATCHES "Clang")
        message(FATAL_ERROR "ADVENTALLY_FUZZ needs Clang (libFuzzer)")
    endif()
    add_compile_options(-fsanitize=fuzzer-no-link,address,undefined -fno-omit-frame-pointer)
    add_link_options(-fsanitize=address,undefined)
endif()

add_subdirectory(third_party)
add_subdirectory(src/core)
add_subdirectory(src/app)
add_subdirectory(tools/atem-probe)

if(ADVENTALLY_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests/support)
    add_subdirectory(tools/source-sim)
    add_subdirectory(tests/unit)
    add_subdirectory(tests/qml)
endif()
if(ADVENTALLY_BUILD_TESTS OR ADVENTALLY_FUZZ)
    add_subdirectory(tests/fuzz)
endif()

include(Packaging)
