# Standard Flutter FFI plugin pattern: this file is what `flutter build
# windows` actually invokes; it just pulls in the real build from ../src.
cmake_minimum_required(VERSION 3.14)
set(PROJECT_NAME "zcode")
project(${PROJECT_NAME} LANGUAGES C)

add_subdirectory("../src" "${CMAKE_CURRENT_BINARY_DIR}/shared")

set(zcode_bundled_libraries "$<TARGET_FILE:zcode>" PARENT_SCOPE)
