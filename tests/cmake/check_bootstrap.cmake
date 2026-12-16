# SPDX-License-Identifier: MIT
# Copyright (c) 2026 CAORS contributors

cmake_minimum_required(VERSION 3.23)

if(PROBE)
  set(CAORS_DEPENDENCY_SOURCE_CACHE_DIR "${CACHE_ROOT}")
  set(CAORS_DEPENDENCY_OFFLINE ON)
  if(PROBE STREQUAL "old")
    set_property(GLOBAL PROPERTY CAORS_BUILD_MODULE_ORIGIN "obsolete")
    set_property(GLOBAL PROPERTY CAORS_BUILD_VERSION "0.14.0")
  endif()
  include("${ENTRY}")
  return()
endif()

string(RANDOM LENGTH 12 nonce)
set(root "${CMAKE_CURRENT_BINARY_DIR}/bootstrap-${nonce}")
file(STRINGS "${ENTRY}" line REGEX "set[(]CAORS_BUILD_SHA256 ")
string(REGEX MATCH [["([0-9a-f]+)"]] quoted_digest "${line}")
set(digest "${CMAKE_MATCH_1}")
set(missing "离线缺少")
set(corrupt "归档摘要不匹配")
set(old "CaorsBuild 0[.]1")
foreach(case IN ITEMS missing corrupt old)
  if(case STREQUAL "corrupt")
    file(MAKE_DIRECTORY "${root}/archives")
    file(WRITE "${root}/archives/caors-build-${digest}.tar.gz" "bad archive")
  endif()
  execute_process(COMMAND "${CMAKE_COMMAND}" "-DPROBE=${case}" "-DCACHE_ROOT=${root}"
    "-DENTRY=${ENTRY}" -P "${CMAKE_CURRENT_LIST_FILE}"
    RESULT_VARIABLE status ERROR_VARIABLE diagnostic ENCODING UTF-8)
  if(status EQUAL 0 OR NOT diagnostic MATCHES "${${case}}")
    message(FATAL_ERROR "${case} 未产生预期的自举诊断：${diagnostic}")
  endif()
endforeach()
