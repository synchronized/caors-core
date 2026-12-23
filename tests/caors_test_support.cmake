# SPDX-License-Identifier: MIT
# Copyright (c) 2026 CAORS contributors

include_guard(GLOBAL)

# 单独配置安装消费测试时，从待测安装前缀加载构建工具。
if(NOT COMMAND caors_set_target_folder)
  if(caors_DIR AND NOT CaorsBuild_DIR)
    # Web 消费测试只指定运行库配置目录，工具与它安装在同一前缀。
    find_package(CaorsBuild 0.3.0...<0.4 CONFIG REQUIRED
      PATHS "${caors_DIR}/../CaorsBuild" NO_DEFAULT_PATH NO_CMAKE_FIND_ROOT_PATH)
  else()
    find_package(CaorsBuild 0.3.0...<0.4 CONFIG REQUIRED)
  endif()
endif()
get_property(caors_test_modules GLOBAL PROPERTY CAORS_BUILD_MODULE_DIR)
include("${caors_test_modules}/caors_testing.cmake")
