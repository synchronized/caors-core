# SPDX-License-Identifier: MIT
# Copyright (c) 2026 CAORS contributors

set(expected 2.0)
set(location invalid://child)
set(fallback "${sha}")
if(package STREQUAL "shared_demo")
  set(expected 2.1.0)
  set(location invalid://parent)
  string(REPEAT "a" 64 fallback)
endif()
set(request VERSION 2.0 VERSION_RANGE "2.0...<3.0" URL invalid://child SHA256 "${fallback}")
caors_cache_source(prepared NAME "${package}" ${request} ROOT "${root}" OFFLINE ON
  TIMEOUT 5 MARKER fixture.txt)
caors_resolve_dependency("${package}" PREFIX actual)
if(NOT actual_VERSION STREQUAL expected OR NOT actual_URL STREQUAL location OR
   NOT actual_SHA256 STREQUAL sha OR NOT prepared STREQUAL "${root}/sources/${package}/${sha}")
  message(FATAL_ERROR "未按约束整体选择依赖来源：${package}")
endif()
caors_add_dependency("${package}" ${request} ROOT "${root}" OFFLINE ON
  OPTIONS FIXTURE_TARGET "${package}")
caors_add_dependency("${package}" OPTIONS FIXTURE_TARGET "${package}")
get_target_property(chosen "${package}" SOURCE_DIR)
if(NOT chosen STREQUAL prepared)
  message(FATAL_ERROR "构建目标和源码缓存选择不一致")
endif()
