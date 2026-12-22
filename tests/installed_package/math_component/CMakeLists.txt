# SPDX-License-Identifier: MIT
# Copyright (c) 2026 CAORS contributors

cmake_minimum_required(VERSION 3.23)
project(caors_math_consumer LANGUAGES CXX)
enable_testing()
include("${CMAKE_CURRENT_LIST_DIR}/../../caors_test_support.cmake")
if(TARGET caors)
  set(runtime caors)
else()
  find_package(caors CONFIG REQUIRED COMPONENTS math)
  if(TARGET caors::caors)
    message(FATAL_ERROR "独立请求 Math 时意外导入了聚合目标")
  endif()
  set(runtime caors_runtime::caors)
endif()

add_executable(caors_component_math_test math.cpp)
caors_set_target_folder(caors_component_math_test Tests/Consumers)
target_link_libraries(caors_component_math_test PRIVATE caors::math)
add_test(NAME caors.component.math COMMAND caors_component_math_test)
caors_configure_test(caors.component.math PROJECT caors MODULES math TYPE consumer)
if(WIN32)
  set_tests_properties(caors.component.math PROPERTIES
    ENVIRONMENT_MODIFICATION "PATH=path_list_prepend:$<TARGET_FILE_DIR:${runtime}>")
endif()
