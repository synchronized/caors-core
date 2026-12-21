# SPDX-License-Identifier: MIT
# Copyright (c) 2026 CAORS contributors

cmake_minimum_required(VERSION 3.23)
if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
  project(caors_installed_checks LANGUAGES CXX)
  enable_testing()
  find_package(CaorsBuild CONFIG REQUIRED)
  caors_detect_compiler(PREFIX consumer LANGUAGE CXX)
  if(NOT consumer_ID STREQUAL CMAKE_CXX_COMPILER_ID)
    message(FATAL_ERROR "安装后的编译器探测不一致")
  endif()
  # Shared 不向消费者传递私有线程依赖，首次加载包时就检查这一点。
  if(CAORS_INSTALLED_SHARED)
    set(CMAKE_DISABLE_FIND_PACKAGE_Threads TRUE)
  endif()
  # 复现宿主只需 Base、子工程随后加载带有 GLM 的聚合入口。
  find_package(caors CONFIG REQUIRED COMPONENTS base)
  # 核对实际加载的配置，避免本机其他安装掩盖待验包缺件。
  if(DEFINED CAORS_EXPECTED_PREFIX)
    file(REAL_PATH "${CAORS_EXPECTED_PREFIX}" expected_prefix)
    foreach(package IN ITEMS CaorsBuild caors)
      file(REAL_PATH "${${package}_CONFIG}" config_file)
      cmake_path(IS_PREFIX expected_prefix "${config_file}" NORMALIZE in_prefix)
      if(NOT in_prefix)
        message(FATAL_ERROR "${package} 配置不在预期安装前缀 ${expected_prefix} 下：${config_file}")
      endif()
    endforeach()
  endif()
  add_subdirectory(consumer)
else()
  # 缩短仓内消费工程的中间路径，供 Windows MSBuild 在嵌套工作树中构建。
  add_subdirectory(components "${PROJECT_BINARY_DIR}/tests/components")
  add_subdirectory(math_component "${PROJECT_BINARY_DIR}/tests/math_cons")
  add_subdirectory(math_identity_component "${PROJECT_BINARY_DIR}/tests/math_identity_cons")
  add_subdirectory(math_meta_component "${PROJECT_BINARY_DIR}/tests/math_meta_cons")
  add_subdirectory(math_serialization_component "${PROJECT_BINARY_DIR}/tests/math_save_cons")
  add_subdirectory(save_inspector "${PROJECT_BINARY_DIR}/tests/save_tool")
endif()
