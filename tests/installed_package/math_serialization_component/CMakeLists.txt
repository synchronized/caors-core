# SPDX-License-Identifier: MIT
# Copyright (c) 2026 CAORS contributors

cmake_minimum_required(VERSION 3.23)
project(caors_math_save_consumer LANGUAGES CXX)
enable_testing()
if(TARGET caors)
  set(runtime caors)
else()
  find_package(caors CONFIG REQUIRED COMPONENTS math_serialization)
  if(TARGET caors::caors)
    message(FATAL_ERROR "独立请求 math_serialization 时意外导入了聚合目标")
  endif()
  set(runtime caors_runtime::caors)
endif()

add_executable(math_save_consumer save_game.cpp)
target_link_libraries(math_save_consumer PRIVATE caors::math_serialization)
add_test(NAME caors.component.math_serialization COMMAND math_save_consumer)
set_property(TEST caors.component.math_serialization APPEND PROPERTY LABELS math serialization consumer)
if(WIN32)
  set_tests_properties(caors.component.math_serialization PROPERTIES
    ENVIRONMENT_MODIFICATION "PATH=path_list_prepend:$<TARGET_FILE_DIR:${runtime}>")
endif()
