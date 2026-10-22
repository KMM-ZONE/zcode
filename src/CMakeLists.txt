# Shared native build for Android, Linux, and Windows (iOS/macOS use
# zcode.podspec instead — CocoaPods' own build system, per standard
# Flutter FFI plugin convention). Produces libzcode as a shared library
# so Dart's DynamicLibrary.open() can load it by name.
#
# NOT run in the sandbox this project was built in (no cmake available
# there — see zcode-core/README.md). The C sources themselves were
# compiled and tested extensively via a plain Makefile; this file's job
# is just to compile the same sources through CMake instead. Please run
# a real build (`flutter build`, or `cmake --build .` directly) before
# trusting this over having actually been exercised.

cmake_minimum_required(VERSION 3.10)
project(zcode_core C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

add_library(zcode SHARED
    sha256.c
    hmac_sha256.c
    pbkdf2.c
    crc32.c
    payload.c
    rs_ecc.c
    render_svg.c
    detect.c
    zcode.c
)

target_include_directories(zcode PUBLIC include)
target_link_libraries(zcode PUBLIC m)

set_target_properties(zcode PROPERTIES
    PUBLIC_HEADER include/zcode.h
    OUTPUT_NAME "zcode"
)
