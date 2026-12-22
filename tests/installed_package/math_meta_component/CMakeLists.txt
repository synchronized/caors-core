# SPDX-License-Identifier: MIT
# Copyright (c) 2026 CAORS contributors

cmake_minimum_required(VERSION 3.23)
project(caors_math_meta_consumer LANGUAGES CXX)
enable_testing()
if(TARGET caors)
  set(runtime caors)
else()
  find_package(caors CONFIG REQUIRED COMPONENTS math_meta)
  if(TARGET caors::caors)
    message(FATAL_ERROR "独立请求 math_meta 时意外导入了聚合目标")
  endif()
  set(runtime caors_runtime::caors)
endif()

add_executable(math_meta_consumer editor.cpp)
target_link_libraries(math_meta_consumer PRIVATE caors::math_meta)
add_test(NAME caors.component.math_meta COMMAND math_meta_consumer)
set_property(TEST caors.component.math_meta APPEND PROPERTY LABELS math meta consumer)
if(WIN32)
  set_tests_properties(caors.component.math_meta PROPERTIES
    ENVIRONMENT_MODIFICATION "PATH=path_list_prepend:$<TARGET_FILE_DIR:${runtime}>")
endif()
