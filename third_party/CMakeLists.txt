# Vendored third-party code, built without the project's strict warnings.
add_library(qrcodegen STATIC qrcodegen/qrcodegen.cpp qrcodegen/qrcodegen.hpp)
target_include_directories(qrcodegen SYSTEM PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/qrcodegen")
target_compile_features(qrcodegen PUBLIC cxx_std_20)
set_target_properties(qrcodegen PROPERTIES POSITION_INDEPENDENT_CODE ON)
