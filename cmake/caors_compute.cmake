# SPDX-License-Identifier: MIT
# Copyright (c) 2026 CAORS contributors

include_guard(GLOBAL)

# 每项为 编号:版本:输入上限:输出上限:函数名。应用在同名命名空间中实现函数。
function(caors_add_compute_module name)
  cmake_parse_arguments(PARSE_ARGV 1 arg "" "HOST" "OPERATIONS;OWNED_OPERATIONS;SOURCES")
  if(NOT name MATCHES "^[a-z][a-z0-9_]*$" OR NOT TARGET "${arg_HOST}" OR
     (NOT arg_OPERATIONS AND NOT arg_OWNED_OPERATIONS) OR NOT arg_SOURCES OR arg_UNPARSED_ARGUMENTS OR arg_KEYWORDS_MISSING_VALUES)
    message(FATAL_ERROR "计算模块需要合法名称、HOST、至少一项操作和 SOURCES")
  endif()
  if(TARGET "${name}" OR name STREQUAL "caors")
    message(FATAL_ERROR "计算模块名称与已有目标或命名空间冲突")
  endif()
  set(dir "${CMAKE_CURRENT_BINARY_DIR}/caors-compute/${name}")
  file(MAKE_DIRECTORY "${dir}")
  set(ids "")
  set(decls "")
  set(table "")
  foreach(entry IN LISTS arg_OPERATIONS arg_OWNED_OPERATIONS)
    if(NOT entry MATCHES "^([1-9][0-9]*):([1-9][0-9]*):([1-9][0-9]*):([1-9][0-9]*):([a-z][a-z0-9_]*)$")
      message(FATAL_ERROR "无效操作声明 ${entry}")
    endif()
    set(id "${CMAKE_MATCH_1}")
    set(v "${CMAKE_MATCH_2}")
    set(input "${CMAKE_MATCH_3}")
    set(output "${CMAKE_MATCH_4}")
    set(fn "${CMAKE_MATCH_5}")
    foreach(number IN ITEMS "${id}" "${v}" "${input}" "${output}")
      string(LENGTH "${number}" digits)
      if(digits GREATER 10)
        message(FATAL_ERROR "操作参数越界 ${entry}")
      endif()
    endforeach()
    if(id IN_LIST ids OR id GREATER 4294967295 OR v GREATER 4294967295 OR
       input GREATER 2147483647 OR output GREATER 2147483647)
      message(FATAL_ERROR "操作编号重复或参数越界 ${entry}")
    endif()
    list(APPEND ids "${id}")
    set(entry_fn "\n#if defined(__EMSCRIPTEN__) && !defined(CAORS_COMPUTE_WORKER)\n  nullptr\n#else\n  &${fn}\n#endif\n")
    set(args "{${id}u,${v}u},${input}u,${output}u")
    if(entry IN_LIST arg_OWNED_OPERATIONS)
      string(APPEND decls "caors::result<caors::background::owned_bytes,std::uint32_t> ${fn}(std::span<const std::byte>,std::size_t) noexcept;\n")
      string(APPEND table "  caors::background::operation::owned(${args},${entry_fn}  ),\n")
    else()
      string(APPEND decls "caors::result<std::size_t,std::uint32_t> ${fn}(std::span<const std::byte>,std::span<std::byte>) noexcept;\n")
      string(APPEND table "  {${args},${entry_fn}  },\n")
    endif()
  endforeach()
  set(signature "${name}|${arg_OPERATIONS}")
  if(arg_OWNED_OPERATIONS)
    string(APPEND signature "|owned|${arg_OWNED_OPERATIONS}")
  endif()
  string(SHA256 manifest "${signature}")
  file(CONFIGURE OUTPUT "${dir}/${name}.h" CONTENT [=[
#pragma once
#include <caors/background/service.h>
namespace @name@ {
inline constexpr char manifest[] = "@manifest@";
@decls@
inline constexpr caors::background::operation operations[]{
@table@};
inline constexpr caors::background::module module{operations, manifest, "@name@.js"};
}
]=] @ONLY)
  target_include_directories(${arg_HOST} PRIVATE "${dir}")
  target_link_libraries(${arg_HOST} PRIVATE caors::background)
  if(NOT EMSCRIPTEN)
    target_sources(${arg_HOST} PRIVATE ${arg_SOURCES})
    return()
  endif()

  set(src "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/background")
  add_executable(${name} "${src}/worker.cpp" ${arg_SOURCES})
  target_include_directories(${name} PRIVATE "${dir}")
  target_compile_definitions(${name} PRIVATE
    CAORS_COMPUTE_WORKER=1
    CAORS_COMPUTE_HEADER="${name}.h"
    CAORS_COMPUTE_MODULE=${name})
  target_link_libraries(${name} PRIVATE caors::background)
  set_target_properties(${name} PROPERTIES FOLDER "Workers" SUFFIX ".js")
  target_link_options(${name} PRIVATE --no-entry -sENVIRONMENT=worker -sSINGLE_FILE=1
    -sALLOW_MEMORY_GROWTH=1 -sABORTING_MALLOC=0
    -sEXPORTED_FUNCTIONS=_malloc,_free,_caors_compute,_caors_manifest
    -sEXPORTED_RUNTIME_METHODS=UTF8ToString
    "SHELL:--pre-js '${src}/worker.js'")
  set_property(TARGET ${name} APPEND PROPERTY LINK_DEPENDS "${src}/worker.js")
  add_dependencies(${arg_HOST} ${name})
endfunction()
