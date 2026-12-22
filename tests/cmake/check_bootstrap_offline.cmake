# SPDX-License-Identifier: MIT
# Copyright (c) 2026 CAORS contributors

cmake_minimum_required(VERSION 3.23)

string(RANDOM LENGTH 10 nonce)
set(root "${CMAKE_CURRENT_BINARY_DIR}/bootstrap-${nonce}")
if(EXISTS "${root}" OR IS_SYMLINK "${root}")
  message(FATAL_ERROR "自举测试目录已存在：${root}")
endif()
set(cache "${root}/cache space")
file(MAKE_DIRECTORY "${cache}/archives" "${root}/tool/cmake")
cmake_path(NATIVE_PATH cache native_cache)
file(READ "${ENTRY}" bootstrap)
file(WRITE "${root}/CMakeLists.txt" [=[
cmake_minimum_required(VERSION 3.23)
project(bootstrap_probe LANGUAGES NONE)
include("${CMAKE_CURRENT_LIST_DIR}/CaorsBuild.cmake")
get_property(actual GLOBAL PROPERTY CAORS_BUILD_VERSION)
if(NOT actual STREQUAL expected)
  message(FATAL_ERROR "期望 ${expected}，实际加载 ${actual}")
endif()
]=])

# 同一构建目录切换归档，仅替换测试副本中的摘要，不依赖网络或历史版本下载。
foreach(version IN ITEMS 0.2.2 0.2.3)
  file(WRITE "${root}/tool/cmake/CaorsBuild.cmake"
    "set_property(GLOBAL PROPERTY CAORS_BUILD_VERSION ${version})\n"
    "function(caors_install_build)\nendfunction()\n"
    "function(caors_resolve_dependency)\nendfunction()\n")
  execute_process(COMMAND "${CMAKE_COMMAND}" -E tar czf tool.tar.gz tool
    WORKING_DIRECTORY "${root}" COMMAND_ERROR_IS_FATAL ANY)
  file(SHA256 "${root}/tool.tar.gz" digest)
  file(RENAME "${root}/tool.tar.gz" "${cache}/archives/caors-build-${digest}.tar.gz")
  string(REGEX REPLACE [[set\(CAORS_BUILD_SHA256 "[0-9a-f]+"\)]]
    "set(CAORS_BUILD_SHA256 \"${digest}\")" entry "${bootstrap}")
  file(WRITE "${root}/CaorsBuild.cmake" "${entry}")
  set(configure "${CMAKE_COMMAND}" -S "${root}" ${GENERATOR_ARGS}
    "-DCAORS_BUILD_CACHE_DIR=${native_cache}" -DCAORS_BUILD_OFFLINE=ON "-Dexpected=${version}")
  execute_process(COMMAND ${configure} -B "${root}/build" COMMAND_ERROR_IS_FATAL ANY)
endforeach()

execute_process(COMMAND ${configure} -B "${root}/empty" -DFETCHCONTENT_FULLY_DISCONNECTED=ON
  RESULT_VARIABLE status OUTPUT_VARIABLE log ERROR_VARIABLE log ENCODING UTF-8)
if(status EQUAL 0 OR NOT log MATCHES "FETCHCONTENT_FULLY_DISCONNECTED 要求已展开的 caors-build 源码"
   OR NOT log MATCHES "FETCHCONTENT_FULLY_DISCONNECTED=OFF 和 CAORS_BUILD_OFFLINE=ON")
  message(FATAL_ERROR "全新目录缺少离线配置提示：${log}")
endif()
# 失败时保留现场。
file(REMOVE_RECURSE "${root}")
