# SPDX-License-Identifier: MIT
# Copyright (c) 2026 CAORS contributors

cmake_minimum_required(VERSION 3.23)
project(probe_consumer LANGUAGES CXX)
find_package(BackgroundProbe CONFIG REQUIRED)
find_package(caors CONFIG REQUIRED COMPONENTS async)
add_executable(sample main.cpp)
target_link_libraries(sample PRIVATE caors::async)
background_probe(sample 1:1:invert 7:1:reverse_bytes)
if(EMSCRIPTEN)
  configure_file(fault.js fault.js @ONLY)
  configure_file(index.html index.html COPYONLY)
  install(TARGETS sample sample_worker RUNTIME DESTINATION .)
  install(FILES index.html "${CMAKE_CURRENT_BINARY_DIR}/fault.js" DESTINATION .)
else()
  enable_testing()
  add_test(NAME background.consumer COMMAND sample)
endif()
