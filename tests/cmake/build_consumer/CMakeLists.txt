# SPDX-License-Identifier: MIT
# Copyright (c) 2026 CAORS contributors

cmake_minimum_required(VERSION 3.23)
project(build_consumer LANGUAGES NONE)

find_package(CaorsBuild 0.1...<0.2 CONFIG REQUIRED)
get_property(loaded_version GLOBAL PROPERTY CAORS_BUILD_VERSION)
if(NOT "${loaded_version}" STREQUAL "${EXPECTED_BUILD_VERSION}" OR
   NOT "${CaorsBuild_VERSION}" STREQUAL "${EXPECTED_BUILD_VERSION}")
  message(FATAL_ERROR "预期 CaorsBuild ${EXPECTED_BUILD_VERSION}，包版本 ${CaorsBuild_VERSION}，模块版本 ${loaded_version}")
endif()
include("${CaorsBuild_DIR}/caors_testing.cmake")
if(NOT COMMAND caors_configure_test OR NOT COMMAND caors_add_dependency OR
   TARGET caors::caors OR CMAKE_CXX_COMPILER_LOADED OR DEFINED CAORS_PROJECT_VERSION)
  message(FATAL_ERROR "独立构建工具安装不完整或加载了运行库")
endif()
caors_detect_platform(PREFIX info)
if(NOT info_SYSTEM STREQUAL CMAKE_SYSTEM_NAME)
  message(FATAL_ERROR "安装后的目标平台不匹配")
endif()
