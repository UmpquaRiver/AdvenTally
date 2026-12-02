# Fuzz targets for the protocol parsers.
#
# With Clang and ADVENTALLY_FUZZ=ON they are real libFuzzer binaries:
#   cmake -B build/fuzz -G Ninja -DCMAKE_CXX_COMPILER=clang++ -DADVENTALLY_FUZZ=ON
#   cmake --build build/fuzz --target fuzz_tsl
#   build/fuzz/tests/fuzz/fuzz_tsl tests/fuzz/corpus/tsl -max_total_time=60
# Otherwise they link a small replay driver and run as ordinary tests.

set(_fuzz_targets tsl vmix atem)
foreach(_t IN LISTS _fuzz_targets)
    set(_name fuzz_${_t})
    if(ADVENTALLY_FUZZ AND CMAKE_CXX_COMPILER_ID MATCHES "Clang")
        qt_add_executable(${_name} ${_name}.cpp)
        target_link_options(${_name} PRIVATE -fsanitize=fuzzer)
    else()
        qt_add_executable(${_name} ${_name}.cpp standalone_main.cpp)
        add_test(NAME ${_name} COMMAND ${_name} "${CMAKE_CURRENT_SOURCE_DIR}/corpus/${_t}")
    endif()
    set_target_properties(${_name} PROPERTIES WIN32_EXECUTABLE FALSE MACOSX_BUNDLE FALSE)
    target_link_libraries(${_name} PRIVATE AdvenTally::core)
    adventally_set_warnings(${_name})
endforeach()
