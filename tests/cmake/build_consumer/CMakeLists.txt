# SPDX-License-Identifier: MIT
# Copyright (c) 2026 CAORS contributors

cmake_minimum_required(VERSION 3.23)
project(build_consumer LANGUAGES NONE)

find_package(CaorsBuild 0.1...<0.2 CONFIG REQUIRED)
include("${CaorsBuild_DIR}/caors_testing.cmake")
if(NOT COMMAND caors_configure_test OR NOT COMMAND caors_add_dependency OR
   TARGET caors::caors OR CMAKE_CXX_COMPILER_LOADED OR DEFINED CAORS_PROJECT_VERSION)
  message(FATAL_ERROR "独立构建工具安装不完整或加载了运行库")
endif()
caors_detect_platform(PREFIX info)
if(NOT info_SYSTEM STREQUAL CMAKE_SYSTEM_NAME)
  message(FATAL_ERROR "安装后的目标平台不匹配")
endif()
