# SPDX-License-Identifier: MIT
# Copyright (c) 2026 CAORS contributors

set(CAORS_DEPENDENCY_SOURCE_CACHE_DIR "${CAORS_ROOT_DIR}/vendor/cache" CACHE PATH
    "第三方归档及只读源码缓存，不包含编译产物")
option(CAORS_DEPENDENCY_OFFLINE "依赖只使用已有缓存，不访问网络" OFF)
set(CAORS_DEPENDENCY_LOCK_TIMEOUT "300" CACHE STRING "等待单项依赖缓存锁的秒数")

# 只有项目适配层读取本仓库选项。公共缓存函数也可由纯 CMake 工程独立调用。
function(caors_prepare_source_cache package key output)
  get_filename_component(root "${CAORS_DEPENDENCY_SOURCE_CACHE_DIR}" ABSOLUTE
                         BASE_DIR "${CAORS_ROOT_DIR}")
  # 保留工程显式禁网的约束，其他选项作为没有全局策略时的默认值。
  if(CAORS_DEPENDENCY_OFFLINE)
    set(_caors_vendor_OFFLINE ON)
  endif()
  _caors_cache_policy(_caors_vendor "${root}" OFF "${CAORS_DEPENDENCY_LOCK_TIMEOUT}")
  string(TOLOWER "${package}" cache_name)
  caors_cache_source(prepared NAME "${package}" CACHE_NAME "${cache_name}"
    ROOT "${_caors_vendor_ROOT}" OFFLINE "${_caors_vendor_OFFLINE}" TIMEOUT "${_caors_vendor_TIMEOUT}"
    MARKER "${CAORS_${key}_MARKER}")
  set(${output} "${prepared}" PARENT_SCOPE)
endfunction()

add_library(caors_glm INTERFACE)
target_compile_definitions(caors_glm INTERFACE GLM_FORCE_DEPTH_ZERO_TO_ONE)
if(TARGET glm::glm-header-only OR TARGET glm::glm)
  include("${CMAKE_CURRENT_LIST_DIR}/../cmake/caors_glm.cmake")
  _caors_validate_glm("${CAORS_SELECTED_GLM_VERSION}" glm_problem)
  if(glm_problem)
    message(FATAL_ERROR "${glm_problem}")
  endif()
  target_link_libraries(caors_glm INTERFACE
    "$<BUILD_INTERFACE:glm::glm-header-only>" "$<INSTALL_INTERFACE:glm::glm-header-only>")
  set(CAORS_EXTERNAL_GLM_VERSION "${CAORS_SELECTED_GLM_VERSION}" PARENT_SCOPE)
else()
  caors_prepare_source_cache(glm GLM glm_source)
  target_include_directories(caors_glm SYSTEM INTERFACE
    "$<BUILD_INTERFACE:${glm_source}>" "$<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}/caors-deps>")
  install(DIRECTORY "${glm_source}/glm" DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}/caors-deps"
    FILES_MATCHING PATTERN "*.hpp" PATTERN "*.h" PATTERN "*.inl")
  install(FILES "${glm_source}/copying.txt" DESTINATION "${CMAKE_INSTALL_DATADIR}/licenses/caors/glm")
endif()
install(TARGETS caors_glm EXPORT caorsGlmTargets)
install(EXPORT caorsGlmTargets NAMESPACE caors:: DESTINATION "${CAORS_INSTALL_CMAKEDIR}")

# 仅在启用对应开发目标时准备测试和基准依赖。
if(CAORS_BUILD_TESTING AND BUILD_TESTING)
  if(TARGET Catch2::Catch2)
    if(NOT TARGET Catch2::Catch2WithMain)
      message(FATAL_ERROR "已有 Catch2::Catch2，但缺少 Catch2::Catch2WithMain；请提供完整 Catch2 targets")
    endif()
    if(NOT DEFINED Catch2_VERSION OR NOT Catch2_VERSION VERSION_EQUAL CAORS_SELECTED_CATCH2_VERSION)
      message(FATAL_ERROR "复用外部 Catch2 需要已验证版本 ${CAORS_SELECTED_CATCH2_VERSION}；请通过 Catch2_VERSION 提供实际版本")
    endif()
  else()
    if(TARGET Catch2::Catch2WithMain)
      message(FATAL_ERROR "已有 Catch2WithMain 但缺少 Catch2::Catch2")
    endif()
    caors_prepare_source_cache(Catch2 CATCH2 catch_source)
    if(NOT EXISTS "${catch_source}/extras/catch_amalgamated.hpp" OR NOT EXISTS "${catch_source}/LICENSE.txt")
      message(FATAL_ERROR "Catch2 缓存缺少聚合头或许可证：${catch_source}")
    endif()
    # 保留现有 catch2/catch_all.hpp include；适配头属于当前构建，不修改共享源码。
    set(catch_compat "${CMAKE_CURRENT_BINARY_DIR}/catch2-compat")
    file(MAKE_DIRECTORY "${catch_compat}/catch2")
    file(CONFIGURE OUTPUT "${catch_compat}/catch2/catch_all.hpp"
      CONTENT "// SPDX-License-Identifier: MIT\n// Copyright (c) 2026 CAORS contributors\n#pragma once\n#include <catch_amalgamated.hpp>\n"
      @ONLY NEWLINE_STYLE UNIX)
    add_library(caors_catch INTERFACE)
    add_library(Catch2::Catch2 ALIAS caors_catch)
    target_include_directories(caors_catch SYSTEM INTERFACE "${catch_compat}" "${catch_source}/extras")
    add_library(caors_catch_main STATIC "${catch_source}/extras/catch_amalgamated.cpp")
    add_library(Catch2::Catch2WithMain ALIAS caors_catch_main)
    target_compile_features(caors_catch_main PUBLIC cxx_std_20)
    target_link_libraries(caors_catch_main PUBLIC Catch2::Catch2)
    # Windows STL 要求测试入口与被测目标使用相同的容器 ASan 注解。
    caors_target_asan(caors_catch_main PRIVATE)
  endif()
endif()

if(CAORS_BUILD_BENCHMARKS)
  if(TARGET ctrack::ctrack)
    if(NOT DEFINED ctrack_VERSION OR NOT ctrack_VERSION VERSION_EQUAL CAORS_SELECTED_CTRACK_VERSION)
      message(FATAL_ERROR "复用外部 ctrack 需要已验证版本 ${CAORS_SELECTED_CTRACK_VERSION}；请设置 ctrack_VERSION")
    endif()
  else()
    caors_prepare_source_cache(ctrack CTRACK ctrack_source)
    if(NOT EXISTS "${ctrack_source}/LICENSE")
      message(FATAL_ERROR "ctrack 缓存缺少许可证：${ctrack_source}")
    endif()
    add_library(caors_ctrack INTERFACE)
    add_library(ctrack::ctrack ALIAS caors_ctrack)
    target_include_directories(caors_ctrack SYSTEM INTERFACE "${ctrack_source}/include")
    target_compile_features(caors_ctrack INTERFACE cxx_std_20)
    target_compile_definitions(caors_ctrack INTERFACE CTRACK_DISABLE_EXECUTION_POLICY)
  endif()
endif()
