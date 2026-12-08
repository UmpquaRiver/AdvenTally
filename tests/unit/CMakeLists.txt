find_package(Qt6 REQUIRED COMPONENTS Test)
file(MAKE_DIRECTORY "${CMAKE_BINARY_DIR}/test-logs")

function(adventally_add_test name)
    qt_add_executable(${name} ${name}.cpp unbuffered_output.cpp)
    # Console program on Windows, so ctest captures its output.
    set_target_properties(${name} PROPERTIES WIN32_EXECUTABLE FALSE)
    target_link_libraries(${name} PRIVATE AdvenTally::core Qt6::Test)
    adventally_set_warnings(${name})
    # Qt Test's QTRY_* macros trip -Wconversion inside Qt's own headers (6.8).
    if(NOT MSVC)
        target_compile_options(${name} PRIVATE -Wno-conversion -Wno-sign-conversion)
    endif()
    # Log to a file as well as the console, so CI can show the log of the
    # run that actually failed (see "Diagnose failing unit tests").
    add_test(NAME ${name} COMMAND ${name} -o "${CMAKE_BINARY_DIR}/test-logs/${name}.log,txt" -o -,txt)
endfunction()

adventally_add_test(tst_tally)
adventally_add_test(tst_atemprotocol)
adventally_add_test(tst_config)
adventally_add_test(tst_tallyengine)
adventally_add_test(tst_messageservice)
adventally_add_test(tst_gateway)
adventally_add_test(tst_sourcemanager)
adventally_add_test(tst_core)
adventally_add_test(tst_protocols)
adventally_add_test(tst_adapters)
target_link_libraries(tst_adapters PRIVATE adventally_testsupport)
set_tests_properties(tst_adapters PROPERTIES TIMEOUT 120)
adventally_add_test(tst_talk)
target_link_libraries(tst_talk PRIVATE opus datachannel-static)
set_tests_properties(tst_talk PROPERTIES TIMEOUT 90)
set_tests_properties(tst_sourcemanager PROPERTIES TIMEOUT 60)

# Integration test against the Node ATEM simulator (skipped if Node is missing).
find_program(NODE_EXECUTABLE node)
if(NODE_EXECUTABLE)
    adventally_add_test(tst_atemconnection)
    target_compile_definitions(tst_atemconnection PRIVATE
        ADVENTALLY_NODE="${NODE_EXECUTABLE}"
        ADVENTALLY_ATEM_SIM="${CMAKE_SOURCE_DIR}/tools/atem-sim/atem-sim.mjs")
    set_tests_properties(tst_atemconnection PROPERTIES TIMEOUT 60 LABELS integration)
else()
    message(STATUS "Node.js not found: skipping tst_atemconnection")
endif()
