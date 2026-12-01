find_package(Qt6 REQUIRED COMPONENTS Test)

function(adventally_add_test name)
    qt_add_executable(${name} ${name}.cpp)
    target_link_libraries(${name} PRIVATE AdvenTally::core Qt6::Test)
    adventally_set_warnings(${name})
    add_test(NAME ${name} COMMAND ${name})
endfunction()

adventally_add_test(tst_tally)
