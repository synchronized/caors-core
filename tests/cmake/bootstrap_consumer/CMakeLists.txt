# SPDX-License-Identifier: MIT
# Copyright (c) 2026 CAORS contributors

cmake_minimum_required(VERSION 3.23)
project(bootstrap_consumer LANGUAGES C CXX)
enable_testing()

# 父工程先加载独立工具，缓存内只有 caors-core 和 GLM，禁止子工程另取构建工具。
find_package(CaorsBuild 0.2.2...<0.3 CONFIG REQUIRED)
include("${CMAKE_CURRENT_LIST_DIR}/../../caors_test_support.cmake")
caors_configure_dependencies(ROOT "${CACHE_ROOT}" OFFLINE ON)
caors_declare_dependency(caors VERSION "${CORE_VERSION}" URL invalid://offline SHA256 "${CORE_SHA256}")
caors_add_dependency(caors OPTIONS CAORS_LIBRARY_TYPE STATIC CAORS_BUILD_TESTING OFF
  CAORS_BUILD_EXAMPLES OFF CAORS_BUILD_BENCHMARKS OFF CAORS_DEPENDENCY_OFFLINE ON)
get_property(modules GLOBAL PROPERTY CAORS_BUILD_MODULE_DIR)
file(REAL_PATH "${CaorsBuild_DIR}" expected)
if(NOT modules STREQUAL expected)
  message(FATAL_ERROR "子工程切换了父工程加载的 CaorsBuild")
endif()
add_executable(probe main.cpp)
caors_set_target_folder(probe Tests/CMake)
target_link_libraries(probe PRIVATE caors::caors)
add_test(NAME caors.bootstrap.version COMMAND probe)
caors_configure_test(caors.bootstrap.version PROJECT caors MODULES cmake TYPE consumer)
