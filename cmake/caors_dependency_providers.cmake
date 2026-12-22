# SPDX-License-Identifier: MIT
# Copyright (c) 2026 CAORS contributors

include(caors_dependency_catalog)

# 旧工程选项提供本目录树的回退值，父工程全局配置优先。显式禁网仍然有效。
get_filename_component(caors_default_cache "${CAORS_ROOT_DIR}/vendor/cache" ABSOLUTE)
if(DEFINED CAORS_DEPENDENCY_SOURCE_CACHE_DIR)
  get_filename_component(caors_default_cache "${CAORS_DEPENDENCY_SOURCE_CACHE_DIR}" ABSOLUTE
                         BASE_DIR "${CAORS_ROOT_DIR}")
endif()
set(caors_default_timeout 300)
if(DEFINED CAORS_DEPENDENCY_LOCK_TIMEOUT)
  set(caors_default_timeout "${CAORS_DEPENDENCY_LOCK_TIMEOUT}")
endif()
if(CAORS_DEPENDENCY_OFFLINE)
  set(CAORS_BUILD_OFFLINE ON)
endif()
caors_configure_dependencies(DEFAULTS ROOT "${caors_default_cache}" OFFLINE OFF
  TIMEOUT "${caors_default_timeout}")

# 只声明默认来源，在实际启用时检查父工程的锁定版本。
caors_declare_dependency(glm DEFAULTS VERSION "${CAORS_GLM_VERSION}"
  URL "${CAORS_GLM_URL}" SHA256 "${CAORS_GLM_SHA256}")
# 仅源码模式使用小写归档。复用父目标或安装包时不约束父工程的缓存名。
set(caors_catch2_cache_args "")
if(COMMAND caors_export_dependency_manifest AND NOT CAORS_CATCH2_PROVIDER STREQUAL "PACKAGE"
   AND NOT TARGET Catch2::Catch2 AND NOT TARGET Catch2::Catch2WithMain)
  set(caors_catch2_cache_args CACHE_NAME catch2)
endif()
caors_declare_dependency(Catch2 DEFAULTS ${caors_catch2_cache_args} VERSION "${CAORS_CATCH2_VERSION}"
  VERSION_RANGE "${CAORS_CATCH2_VERSION_RANGE}"
  URL "${CAORS_CATCH2_URL}" SHA256 "${CAORS_CATCH2_SHA256}")
caors_declare_dependency(ctrack DEFAULTS VERSION "${CAORS_CTRACK_VERSION}"
  VERSION_RANGE "${CAORS_CTRACK_VERSION_RANGE}"
  URL "${CAORS_CTRACK_URL}" SHA256 "${CAORS_CTRACK_SHA256}")

# 在 CAORS 根目录查找，使包的目录级导入目标同时对 vendor、tests 和 benchmarks 可见。
# 只在依赖实际启用时解析。父工程已有任一相关目标时，后续必须核对完整性与版本。
function(caors_select_provider package key)
  set(option_name "CAORS_${key}_PROVIDER")
  if(DEFINED ${option_name})
    set(provider "${${option_name}}")
  else()
    set(provider SOURCE)
  endif()
  if(NOT provider MATCHES "^(PACKAGE|SOURCE)$")
    message(FATAL_ERROR "${option_name} 必须为 PACKAGE 或 SOURCE")
  endif()
  caors_resolve_dependency("${package}" PREFIX selected)
  set(CAORS_SELECTED_${key}_VERSION "${selected_VERSION}" PARENT_SCOPE)
  foreach(candidate IN LISTS ARGN)
    if(TARGET "${candidate}")
      message(STATUS "CAORS ${package}：复用父工程目标 ${candidate}，要求 ${selected_VERSION}")
      return()
    endif()
  endforeach()
  message(STATUS "CAORS ${package}：${provider} ${selected_VERSION}")
  if(provider STREQUAL "PACKAGE")
    find_package(${package} ${selected_VERSION} EXACT CONFIG REQUIRED)
    foreach(candidate IN LISTS ARGN)
      if(TARGET "${candidate}")
        set(${package}_VERSION "${${package}_VERSION}" PARENT_SCOPE)
        return()
      endif()
    endforeach()
    message(FATAL_ERROR "${package} 包没有提供所需目标：${ARGN}")
  endif()
endfunction()

caors_select_provider(glm GLM glm::glm-header-only glm::glm)
if(CAORS_BUILD_TESTING AND BUILD_TESTING)
  caors_select_provider(Catch2 CATCH2 Catch2::Catch2 Catch2::Catch2WithMain)
endif()
if(CAORS_BUILD_BENCHMARKS)
  caors_select_provider(ctrack CTRACK ctrack::ctrack)
endif()
