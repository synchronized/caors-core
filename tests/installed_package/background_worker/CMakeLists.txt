# SPDX-License-Identifier: MIT
# Copyright (c) 2026 CAORS contributors

cmake_minimum_required(VERSION 3.23)
project(background_consumer LANGUAGES CXX)
find_package(caors CONFIG REQUIRED COMPONENTS background_async)
add_executable(sample main.cpp)
target_link_libraries(sample PRIVATE caors::background_async)
caors_add_compute_module(transforms HOST sample
  OPERATIONS 1:1:128:128:invert 2:1:128:128:reverse_bytes
  OWNED_OPERATIONS 3:1:128:128:transfer
  SOURCES transforms.cpp)
if(EMSCRIPTEN)
  target_link_options(sample PRIVATE -sALLOW_MEMORY_GROWTH=1 -sSINGLE_FILE=1)
  install(TARGETS sample transforms RUNTIME DESTINATION .)
  install(TARGETS transforms RUNTIME DESTINATION workers)
  install(FILES index.html fault.js DESTINATION .)
else()
  enable_testing()
  add_test(NAME background.consumer COMMAND sample)
  set_tests_properties(background.consumer PROPERTIES TIMEOUT 20)
  if(WIN32)
    set_tests_properties(background.consumer PROPERTIES
      ENVIRONMENT_MODIFICATION "PATH=path_list_prepend:$<TARGET_FILE_DIR:caors_runtime::caors>")
  endif()
endif()
