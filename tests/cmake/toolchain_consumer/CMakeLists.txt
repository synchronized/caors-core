# SPDX-License-Identifier: MIT
# Copyright (c) 2026 CAORS contributors

cmake_minimum_required(VERSION 3.23)
project(toolchain_consumer LANGUAGES C CXX)
enable_testing()

if(DEFINED CAORS_BUILD_SOURCE)
  include("${CAORS_BUILD_SOURCE}/cmake/CaorsBuild.cmake")
else()
  find_package(CaorsBuild 0.3.0...<0.4 CONFIG REQUIRED)
endif()

include("${CMAKE_CURRENT_LIST_DIR}/../../caors_test_support.cmake")

foreach(lang IN ITEMS C CXX)
  caors_detect_compiler(PREFIX detected LANGUAGE ${lang})
  if(NOT detected_ID STREQUAL CMAKE_${lang}_COMPILER_ID OR
     NOT detected_VERSION STREQUAL CMAKE_${lang}_COMPILER_VERSION)
    message(FATAL_ERROR "${lang} 工具链探测不一致")
  endif()
endforeach()
caors_detect_platform(PREFIX info)
if(ANDROID AND (NOT CMAKE_CROSSCOMPILING OR NOT info_SYSTEM STREQUAL "Android" OR
    info_HOST_SYSTEM STREQUAL "Android"))
  message(FATAL_ERROR "预期 Android 交叉工具链")
endif()
if(NOT info_SYSTEM STREQUAL CMAKE_SYSTEM_NAME OR
   NOT info_HOST_SYSTEM STREQUAL CMAKE_HOST_SYSTEM_NAME)
  message(FATAL_ERROR "宿主与目标身份不一致")
endif()

caors_resolve_linkage(OUT_VAR mode REQUEST AUTO)
if(NOT mode STREQUAL EXPECTED_LINKAGE)
  message(FATAL_ERROR "预期链接模式 ${EXPECTED_LINKAGE}，实际为 ${mode}")
endif()
add_library(payload ${mode} payload.c)
caors_set_target_folder(payload Tests/CMake)
if(MSVC)
  target_compile_options(payload PRIVATE /utf-8)
endif()
caors_target_warnings(payload LEVEL STRICT WARNINGS_AS_ERRORS ON)
set_target_properties(payload PROPERTIES WINDOWS_EXPORT_ALL_SYMBOLS ON)
add_executable(consumer main.cpp)
caors_set_target_folder(consumer Tests/CMake)
target_link_libraries(consumer PRIVATE payload)
if(info_SYSTEM STREQUAL "Android")
  # 直接链接实际平台实现，保持 payload 的链接模式独立。
  set(platform_dir "${CMAKE_CURRENT_LIST_DIR}/../../../src/caors/platform")
  target_compile_features(consumer PRIVATE cxx_std_20)
  target_sources(consumer PRIVATE
    "${platform_dir}/cpu_features.cpp"
    "${platform_dir}/system_info.cpp"
    "${platform_dir}/virtual_memory.cpp"
    "${platform_dir}/virtual_memory_native.cpp")
  target_include_directories(consumer PRIVATE "${CMAKE_CURRENT_LIST_DIR}/../../../include")
  target_compile_definitions(consumer PRIVATE CAORS_TEST_ANDROID)
endif()
if(CHECK_SANITIZERS)
  # 仅插桩 C 静态库。最终 C++ 链接必须由依赖边获得运行时。
  if(NOT mode STREQUAL "STATIC")
    message(FATAL_ERROR "传播检查需要静态库")
  endif()
  caors_target_sanitizers(payload SANITIZERS address undefined)
  get_target_property(options payload INTERFACE_COMPILE_OPTIONS)
  if(options)
    message(FATAL_ERROR "静态库向消费者传播了编译选项")
  endif()
endif()
if(NOT CMAKE_CROSSCOMPILING)
  add_test(NAME caors.toolchain.consume COMMAND consumer)
  caors_configure_test(caors.toolchain.consume PROJECT caors MODULES cmake TYPE consumer)
endif()
