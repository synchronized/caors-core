# SPDX-License-Identifier: MIT
# Copyright (c) 2026 CAORS contributors

cmake_minimum_required(VERSION 3.23)
project(caors_save_inspector LANGUAGES CXX)
enable_testing()
include("${CMAKE_CURRENT_LIST_DIR}/../../caors_test_support.cmake")
if(TARGET caors)
  set(runtime caors)
else()
  set(CMAKE_DISABLE_FIND_PACKAGE_glm TRUE)
  find_package(caors CONFIG REQUIRED COMPONENTS serialization_format serialization_schema)
  if(TARGET caors::caors OR TARGET caors::math)
    message(FATAL_ERROR "离线存档组件意外导入了聚合或数学目标")
  endif()
  set(runtime caors_runtime::caors)
endif()

add_executable(save_inspector inspect.cpp)
caors_set_target_folder(save_inspector Tests/Consumers)
target_link_libraries(save_inspector PRIVATE caors::serialization_format caors::serialization_schema)
add_test(NAME caors.component.save_inspector COMMAND save_inspector)
caors_configure_test(caors.component.save_inspector PROJECT caors MODULES serialization TYPE consumer)
if(WIN32)
  set_tests_properties(caors.component.save_inspector PROPERTIES
    ENVIRONMENT_MODIFICATION "PATH=path_list_prepend:$<TARGET_FILE_DIR:${runtime}>")
endif()
