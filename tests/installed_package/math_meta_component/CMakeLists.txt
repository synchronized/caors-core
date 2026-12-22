# SPDX-License-Identifier: MIT
# Copyright (c) 2026 CAORS contributors

cmake_minimum_required(VERSION 3.23)
project(caors_math_meta_consumer LANGUAGES CXX)
enable_testing()
include("${CMAKE_CURRENT_LIST_DIR}/../../caors_test_support.cmake")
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
caors_set_target_folder(math_meta_consumer Tests/Consumers)
target_link_libraries(math_meta_consumer PRIVATE caors::math_meta)
add_test(NAME caors.component.math_meta COMMAND math_meta_consumer)
caors_configure_test(caors.component.math_meta PROJECT caors MODULES math meta TYPE consumer)
if(WIN32)
  set_tests_properties(caors.component.math_meta PROPERTIES
    ENVIRONMENT_MODIFICATION "PATH=path_list_prepend:$<TARGET_FILE_DIR:${runtime}>")
endif()
