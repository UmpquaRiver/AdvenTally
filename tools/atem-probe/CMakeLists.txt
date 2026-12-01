# Developer tool, not packaged with the app.
qt_add_executable(atem-probe main.cpp)
target_link_libraries(atem-probe PRIVATE AdvenTally::core)
adventally_set_warnings(atem-probe)
