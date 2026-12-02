# Simulators of vMix, OBS and TSL senders, for tests and tools/source-sim.
qt_add_library(adventally_testsupport STATIC simulators.cpp simulators.h)
target_include_directories(adventally_testsupport PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(adventally_testsupport PUBLIC AdvenTally::core)
adventally_set_warnings(adventally_testsupport)
