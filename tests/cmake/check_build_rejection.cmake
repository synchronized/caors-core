# SPDX-License-Identifier: MIT
# Copyright (c) 2026 CAORS contributors

cmake_minimum_required(VERSION 3.23)
if(PROBE)
  include("${CAORS_BUILD_SOURCE}/cmake/CaorsBuild.cmake")
  if(CASE STREQUAL "web_shared")
    set(CMAKE_SYSTEM_NAME Emscripten)
    caors_resolve_linkage(OUT_VAR mode REQUEST SHARED)
  elseif(CASE STREQUAL "unknown_target")
    set(CMAKE_SYSTEM_NAME Unknown)
    caors_resolve_linkage(OUT_VAR mode REQUEST AUTO)
  elseif(CASE STREQUAL "mixed_sources")
    set_property(GLOBAL PROPERTY CAORS_BUILD_MODULE_ORIGIN "another-source@0.0.1")
    include("${CAORS_BUILD_SOURCE}/cmake/CaorsBuild.cmake")
  endif()
  return()
endif()

# 核对拒绝原因，避免把路径错误或无关的配置失败算成通过。
set(web_shared "Emscripten")
set(unknown_target "Unknown")
set(mixed_sources "another-source@0.0.1")
set(dependency_sha "SHA256.*OPTIONS")
set(dependency_options "SHA256.*OPTIONS")
set(dependency_odd "OPTIONS.*成对")
set(dependency_duplicate "OPTIONS.*DEMO_TESTS")
if(CASE MATCHES "^dependency_")
  set(probe_args -S "${CMAKE_CURRENT_LIST_DIR}/build_consumer"
    -B "${CMAKE_CURRENT_BINARY_DIR}/reject_${CASE}" ${GENERATOR_ARGS})
else()
  set(probe_args -DPROBE=ON -P "${CMAKE_CURRENT_LIST_FILE}")
endif()
execute_process(
  COMMAND "${CMAKE_COMMAND}" "-DCAORS_BUILD_SOURCE=${CAORS_BUILD_SOURCE}"
    "-DCASE=${CASE}" ${probe_args}
  RESULT_VARIABLE status ERROR_VARIABLE diagnostic)
if(status EQUAL 0 OR NOT diagnostic MATCHES "${${CASE}}")
  message(FATAL_ERROR "${CASE} 未产生预期诊断：${diagnostic}")
endif()
