# SPDX-License-Identifier: MIT
# Copyright (c) 2026 CAORS contributors

cmake_minimum_required(VERSION 3.23)
if(NOT CMAKE_CURRENT_SOURCE_DIR STREQUAL CMAKE_SOURCE_DIR)
  return()
endif()
project(caors_p12 LANGUAGES CXX)
enable_testing()
find_package(caors CONFIG REQUIRED)
add_executable(p12_probe probe.cpp)
target_link_libraries(p12_probe PRIVATE caors::caors)
if(MSVC)
  target_compile_options(p12_probe PRIVATE /utf-8)
endif()
add_test(NAME data.p12 COMMAND p12_probe)
