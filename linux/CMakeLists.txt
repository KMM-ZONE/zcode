# Standard Flutter FFI plugin pattern: this file is what `flutter build
# linux` actually invokes; it just pulls in the real build from ../src.
cmake_minimum_required(VERSION 3.10)
set(PROJECT_NAME "zcode")
project(${PROJECT_NAME} LANGUAGES C)

add_subdirectory("../src" "${CMAKE_CURRENT_BINARY_DIR}/shared")

# Flutter's plugin build expects a target named after the plugin that it
# can collect runtime artifacts from.
set(zcode_bundled_libraries "$<TARGET_FILE:zcode>" PARENT_SCOPE)
