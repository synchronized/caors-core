# SPDX-License-Identifier: MIT
# Copyright (c) 2026 CAORS contributors

cmake_minimum_required(VERSION 3.23)
project(build_consumer LANGUAGES NONE)

find_package(CaorsBuild 0.3.0...<0.4 CONFIG REQUIRED)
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
if(NOT COMMAND caors_export_dependency_manifest OR NOT COMMAND caors_prepare_archives OR
   NOT COMMAND caors_verify_archives)
  message(FATAL_ERROR "安装包缺少依赖归档清单接口")
endif()
if(NOT COMMAND caors_cache_status OR NOT COMMAND caors_prune_cache OR
   NOT EXISTS "${CaorsBuild_DIR}/caors_cache_tool.cmake")
  message(FATAL_ERROR "安装包缺少缓存维护接口或独立脚本")
endif()
caors_detect_platform(PREFIX info)
if(NOT info_SYSTEM STREQUAL CMAKE_SYSTEM_NAME)
  message(FATAL_ERROR "安装后的目标平台不匹配")
endif()

# 验证独立工具包无需启用编译器即可提供目录和分类接口。
add_custom_target(probe)
caors_set_target_folder(probe Tools)
caors_check_target_folders(TARGETS probe MODE ERROR)
enable_testing()
add_test(NAME probe COMMAND "${CMAKE_COMMAND}" -E true)
caors_configure_test(probe PROJECT caors MODULES cmake TYPE consumer)
get_property(labels TEST probe PROPERTY LABELS)
foreach(label IN ITEMS cmake consumer project.caors module.cmake type.consumer)
  if(NOT label IN_LIST labels)
    message(FATAL_ERROR "独立工具包缺少测试标签 ${label}")
  endif()
endforeach()
