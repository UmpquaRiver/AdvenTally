# Developer tool, not packaged: pretend to be vMix, OBS or a TSL sender.
qt_add_executable(source-sim main.cpp)
set_target_properties(source-sim PROPERTIES WIN32_EXECUTABLE FALSE MACOSX_BUNDLE FALSE)
target_link_libraries(source-sim PRIVATE adventally_testsupport)
adventally_set_warnings(source-sim)
