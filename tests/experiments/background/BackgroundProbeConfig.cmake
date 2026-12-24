# SPDX-License-Identifier: MIT
# Copyright (c) 2026 CAORS contributors

function(background_probe target)
  set(dir "${CMAKE_CURRENT_FUNCTION_LIST_DIR}")
  # 每项为 编号:格式版本:入口名，源文件与入口同名。
  set(gen "${CMAKE_CURRENT_BINARY_DIR}/${target}_ops")
  file(MAKE_DIRECTORY "${gen}")
  set(ids "")
  set(sources "")
  set(decls "")
  set(cases "")
  set(known "false")
  foreach(entry IN LISTS ARGN)
    if(NOT entry MATCHES "^([1-9][0-9]*):([1-9][0-9]*):([a-z][a-z0-9_]*)$")
      message(FATAL_ERROR "操作描述无效 ${entry}")
    endif()
    set(id "${CMAKE_MATCH_1}")
    set(name "${CMAKE_MATCH_3}")
    if(id IN_LIST ids OR id GREATER 4294967295)
      message(FATAL_ERROR "重复或越界操作编号 ${id}")
    endif()
    list(APPEND ids "${id}")
    list(APPEND sources "${name}.cpp")
    string(APPEND decls "output ${name}(std::span<const unsigned char>,unsigned) noexcept;\n")
    string(APPEND cases "case ${id}: return ${name}(input, limit);\n")
    string(APPEND known " || op == ${id}")
  endforeach()
  list(GET ids 0 first)
  string(SHA256 manifest "${ARGN}")
  set(PROBE_MANIFEST "${manifest}" PARENT_SCOPE)
  file(CONFIGURE OUTPUT "${gen}/operations.h" CONTENT [=[
#pragma once
namespace probe {
inline constexpr unsigned default_op = @first@;
inline constexpr char manifest[] = "@manifest@";
inline bool registered(unsigned op) { return @known@; }
@decls@
inline output compute(unsigned op, std::span<const unsigned char> input, unsigned limit) noexcept {
  switch (op) { @cases@ default: return {}; }
}
}
]=] @ONLY)
  target_include_directories(${target} PRIVATE "${gen}")
  target_compile_features(${target} PRIVATE cxx_std_20)
  target_include_directories(${target} PRIVATE "${dir}")
  if(EMSCRIPTEN)
    add_executable(${target}_worker "${dir}/dispatch.cpp" ${sources})
    target_compile_features(${target}_worker PRIVATE cxx_std_20)
    target_include_directories(${target}_worker PRIVATE "${dir}" "${gen}")
    configure_file("${dir}/worker.js" "${gen}/worker.js" @ONLY)
    target_link_options(${target}_worker PRIVATE --no-entry -sENVIRONMENT=worker -sSINGLE_FILE=1
      -sALLOW_MEMORY_GROWTH=1 -sABORTING_MALLOC=0 -sEXPORTED_FUNCTIONS=_malloc,_free,_dispatch,_release_result
      --pre-js "${gen}/worker.js")
    set_property(TARGET ${target}_worker APPEND PROPERTY LINK_DEPENDS "${gen}/worker.js")
    add_dependencies(${target} ${target}_worker)
    target_link_options(${target} PRIVATE -sALLOW_MEMORY_GROWTH=1 -sSINGLE_FILE=1)
    target_compile_definitions(${target} PRIVATE PROBE_URL="${target}_worker.js")
  else()
    find_package(caors CONFIG REQUIRED COMPONENTS execution)
    target_link_libraries(${target} PRIVATE caors::execution)
    target_sources(${target} PRIVATE ${sources})
  endif()
endfunction()
