# Qt Quick Test: the admin screens driven against a real core (simulator
# source, web port on 127.0.0.1). Runs offscreen in CI.
find_package(Qt6 REQUIRED COMPONENTS QuickTest)

qt_add_executable(tst_qml tst_qml.cpp)
set_target_properties(tst_qml PROPERTIES WIN32_EXECUTABLE FALSE)
target_link_libraries(tst_qml PRIVATE adventally_ui adventally_uiplugin Qt6::QuickTest)
target_compile_definitions(tst_qml PRIVATE QUICK_TEST_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
adventally_set_warnings(tst_qml)

add_test(NAME tst_qml COMMAND tst_qml -platform offscreen
         -o "${CMAKE_BINARY_DIR}/test-logs/tst_qml.log,txt" -o -,txt)
set_tests_properties(tst_qml PROPERTIES TIMEOUT 120 ENVIRONMENT "QT_QUICK_CONTROLS_STYLE=Fusion;ADVENTALLY_TALK_TEST_TONE=1")
