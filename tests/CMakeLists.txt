# SPDX-FileCopyrightText: 2026 XLab42
#
# SPDX-License-Identifier: MIT

# Host unit tests for the pure-logic model code: output parsers and dump handling.
# No LVGL, no hardware, no cross toolchain, so they build and run on any Linux or macOS host:
#
#   cmake -S tests -B build/tests
#   cmake --build build/tests
#   ctest --test-dir build/tests --output-on-failure
#
# CI runs them on every push and pull request (.github/workflows/build.yml, job "unit-tests").

cmake_minimum_required(VERSION 3.20)
project(cardpmzero_tests LANGUAGES CXX)

# Same language level as the app (CMakeLists.txt at the top).
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

enable_testing()

set(MODEL_DIR ${CMAKE_CURRENT_SOURCE_DIR}/../src/model)
set(PLATFORM_DIR ${CMAKE_CURRENT_SOURCE_DIR}/../src/platform)

# cardpmzero_test(<name> <app sources...>): builds <name>.cpp with the given app sources.
function(cardpmzero_test name)
    add_executable(${name} ${name}.cpp ${ARGN})
    target_include_directories(${name} PRIVATE ${MODEL_DIR} ${PLATFORM_DIR} ${CMAKE_CURRENT_SOURCE_DIR})
    target_compile_definitions(${name} PRIVATE USE_DESKTOP=0)  # the device code paths
    if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
        target_compile_options(${name} PRIVATE -Wall -Wextra)
    endif()
    add_test(NAME ${name} COMMAND ${name})
endfunction()

cardpmzero_test(test_my_commands ${MODEL_DIR}/my_commands.cpp)
cardpmzero_test(test_nfc_target ${MODEL_DIR}/nfc_target.cpp)
cardpmzero_test(test_pm3_version ${MODEL_DIR}/pm3_version.cpp)
cardpmzero_test(test_pm5_wifi ${PLATFORM_DIR}/pm5_wifi.cpp)
