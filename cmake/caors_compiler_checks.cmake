# SPDX-License-Identifier: MIT
# Copyright (c) 2026 CAORS contributors

include_guard(GLOBAL)

function(_caors_check_compiler mode)
  cmake_parse_arguments(PARSE_ARGV 1 check "" "NAME;SOURCE;REQUIREMENT;FAILURE_MARKER;FAILURE_MESSAGE" "")
  set(source "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/${check_SOURCE}")
  set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${source}")
  if(mode STREQUAL "RUN" AND CMAKE_CROSSCOMPILING AND NOT CMAKE_CROSSCOMPILING_EMULATOR)
    message(STATUS "CAORS ${check_NAME} 未验证（交叉编译未提供模拟器）")
    return()
  endif()

  # 限于探针作用域，保留父工程更高的语言标准。
  if(NOT DEFINED CMAKE_CXX_STANDARD OR CMAKE_CXX_STANDARD LESS 20)
    set(CMAKE_CXX_STANDARD 20)
  endif()
  set(CMAKE_CXX_STANDARD_REQUIRED ON)
  if(CMAKE_CXX_COMPILER_ID STREQUAL "MSVC")
    string(APPEND CMAKE_CXX_FLAGS " /utf-8")
  endif()
  if(NOT CMAKE_TRY_COMPILE_CONFIGURATION)
    if(CMAKE_BUILD_TYPE)
      set(CMAKE_TRY_COMPILE_CONFIGURATION "${CMAKE_BUILD_TYPE}")
    elseif(CMAKE_CONFIGURATION_TYPES)
      list(GET CMAKE_CONFIGURATION_TYPES 0 CMAKE_TRY_COMPILE_CONFIGURATION)
    endif()
  endif()
  string(TOUPPER "${CMAKE_TRY_COMPILE_CONFIGURATION}" config)

  # 只复用相同输入的成功结果。CMake 3.23 的 try_* 会自行写入缓存，另行清理。
  file(SHA256 "${source}" source_hash)
  file(SHA256 "${CMAKE_CURRENT_FUNCTION_LIST_FILE}" module_hash)
  file(TIMESTAMP "${CMAKE_CXX_COMPILER}" compiler_time UTC)
  set(inputs "${mode}|${source_hash}|${module_hash}|${compiler_time}|${CMAKE_VERSION}")
  foreach(key IN ITEMS CMAKE_CXX_COMPILER CMAKE_CXX_COMPILER_ID CMAKE_CXX_COMPILER_VERSION
      CMAKE_CXX_COMPILER_TARGET CMAKE_CXX_COMPILER_ARG1 CMAKE_CXX_STANDARD CMAKE_CXX_EXTENSIONS CMAKE_SYSROOT
      CMAKE_SYSTEM_NAME CMAKE_SYSTEM_VERSION CMAKE_SYSTEM_PROCESSOR CMAKE_GENERATOR
      CMAKE_GENERATOR_PLATFORM CMAKE_GENERATOR_TOOLSET CMAKE_VS_WINDOWS_TARGET_PLATFORM_VERSION
      CMAKE_MSVC_RUNTIME_LIBRARY CMAKE_TRY_COMPILE_CONFIGURATION CMAKE_CONFIGURATION_TYPES
      CMAKE_CXX_FLAGS CMAKE_CXX_FLAGS_${config} CMAKE_EXE_LINKER_FLAGS CMAKE_EXE_LINKER_FLAGS_${config}
      CMAKE_CROSSCOMPILING CMAKE_CROSSCOMPILING_EMULATOR ${CMAKE_TRY_COMPILE_PLATFORM_VARIABLES})
    string(APPEND inputs "|${key}=${${key}}")
  endforeach()
  if(CMAKE_TOOLCHAIN_FILE AND EXISTS "${CMAKE_TOOLCHAIN_FILE}")
    file(SHA256 "${CMAKE_TOOLCHAIN_FILE}" toolchain_hash)
    string(APPEND inputs "|${toolchain_hash}")
  endif()
  string(SHA256 signature "${inputs}|$ENV{CL}|$ENV{_CL_}|$ENV{INCLUDE}|$ENV{LIB}")
  set(cache_key "CAORS_CHECK_${check_NAME}")
  if("${${cache_key}}" STREQUAL "${signature}")
    message(STATUS "CAORS ${check_NAME} 通过（缓存）")
    return()
  endif()

  unset(${cache_key} CACHE)
  set(dir "${CMAKE_CURRENT_BINARY_DIR}/CMakeFiles/caors-checks/${check_NAME}")
  set(compiler "${CMAKE_CXX_COMPILER_ID} ${CMAKE_CXX_COMPILER_VERSION} (${CMAKE_CXX_COMPILER})")
  unset(_caors_compiled CACHE)
  unset(_caors_exit CACHE)
  if(mode STREQUAL "RUN")
    set(CMAKE_TRY_COMPILE_TARGET_TYPE EXECUTABLE)
    try_run(_caors_exit _caors_compiled "${dir}" "${source}"
      COMPILE_OUTPUT_VARIABLE log RUN_OUTPUT_VARIABLE output)
  else()
    set(CMAKE_TRY_COMPILE_TARGET_TYPE STATIC_LIBRARY)
    try_compile(_caors_compiled "${dir}" "${source}" OUTPUT_VARIABLE log)
  endif()
  set(compiled "${_caors_compiled}")
  set(result "${_caors_exit}")
  unset(_caors_compiled CACHE)
  unset(_caors_exit CACHE)
  if(NOT compiled)
    message(FATAL_ERROR "CAORS ${check_NAME} 编译或链接失败，${compiler}。${check_REQUIREMENT}\n${log}")
  endif()
  if(mode STREQUAL "RUN")
    # 同时检查退出值和探针标记，区分目标异常、模拟器错误和已知缺陷。
    if(result STREQUAL "77" AND output MATCHES "CAORS_NO_EXCEPTIONS")
      message(STATUS "CAORS ${check_NAME} 不适用（未启用异常）")
      return()
    elseif(result STREQUAL "1" AND check_FAILURE_MARKER AND output MATCHES "${check_FAILURE_MARKER}")
      message(FATAL_ERROR "CAORS ${check_NAME} ${check_FAILURE_MESSAGE} ${compiler}。\n${output}")
    elseif(NOT result STREQUAL "0" OR NOT output MATCHES "CAORS_CHECK_PASSED")
      message(FATAL_ERROR "CAORS ${check_NAME} 无法确认运行结果，${compiler}，退出值 ${result}\n${output}")
    endif()
  endif()
  set(${cache_key} "${signature}" CACHE INTERNAL "CAORS ${check_NAME} 验证输入")
  message(STATUS "CAORS ${check_NAME} 通过")
endfunction()

function(caors_check_compile)
  _caors_check_compiler(COMPILE ${ARGN})
endfunction()

function(caors_check_run)
  _caors_check_compiler(RUN ${ARGN})
endfunction()

caors_check_compile(
  NAME cxx20 SOURCE checks/cxx20.cpp
  REQUIREMENT "需要 C++20 concepts、span、source_location、bit_cast、coroutine_handle、stop_source、stop_token、stop_callback、浮点 from_chars、iota_view 和 transform_view。")
if(CMAKE_CXX_COMPILER_ID STREQUAL "MSVC")
  caors_check_run(
    NAME coroutine_frame_cleanup SOURCE checks/coroutine_frame_cleanup.cpp
    FAILURE_MARKER CAORS_FRAME_LEAK
    FAILURE_MESSAGE "参数移动构造抛异常时未归还协程帧存储，建议选用 MSVC 14.41 工具集。")
elseif(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
  caors_check_run(
    NAME coroutine_resume SOURCE checks/coroutine_resume.cpp
    FAILURE_MARKER CAORS_COROUTINE_NOT_POSTED
    FAILURE_MESSAGE "首次恢复未进入条件表达式中的协程等待点，建议选用 GCC 12.4 或更新版本。")
endif()
