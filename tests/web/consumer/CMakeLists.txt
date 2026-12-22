# SPDX-License-Identifier: MIT
# Copyright (c) 2026 CAORS contributors

cmake_minimum_required(VERSION 3.23)
project(caors_web_consumer LANGUAGES CXX)
enable_testing()
include("${CMAKE_CURRENT_LIST_DIR}/../../caors_test_support.cmake")
add_subdirectory(../../installed_package/components components)
add_subdirectory(../../installed_package/math_component math_component)
add_subdirectory(../../installed_package/math_meta_component math_meta_component)
add_subdirectory(../../installed_package/math_serialization_component math_serialization_component)
add_subdirectory(../../installed_package/save_inspector save_inspector)
find_package(caors CONFIG REQUIRED)
add_executable(caors_web_consumer main.cpp)
caors_set_target_folder(caors_web_consumer Tests/Web)
target_link_libraries(caors_web_consumer PRIVATE caors::caors)
add_test(NAME consumer.web COMMAND caors_web_consumer)
caors_configure_test(consumer.web PROJECT caors MODULES web TYPE consumer)
