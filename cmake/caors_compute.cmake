# SPDX-License-Identifier: MIT
# Copyright (c) 2026 CAORS contributors

include_guard(GLOBAL)

# 模块声明位于同名 C++ 头文件中，计算实现只编译进实际执行目标。
function(caors_add_compute_module name)
  cmake_parse_arguments(PARSE_ARGV 1 arg "" "HOST;HEADER" "SOURCES")
  if(NOT name MATCHES "^[a-z][a-z0-9_]*$" OR NOT TARGET "${arg_HOST}" OR
     NOT arg_SOURCES OR arg_UNPARSED_ARGUMENTS OR arg_KEYWORDS_MISSING_VALUES)
    message(FATAL_ERROR "计算模块需要合法名称、HOST 和 SOURCES")
  endif()
  if(TARGET "${name}" OR name STREQUAL "caors")
    message(FATAL_ERROR "计算模块名称与已有目标或命名空间冲突")
  endif()
  if(NOT arg_HEADER)
    set(arg_HEADER "${name}.h")
  endif()
  get_filename_component(header "${arg_HEADER}" ABSOLUTE)
  get_filename_component(dir "${header}" DIRECTORY)
  get_filename_component(filename "${header}" NAME)
  target_include_directories(${arg_HOST} PRIVATE "${dir}")
  target_link_libraries(${arg_HOST} PRIVATE caors::background)
  get_target_property(target_system caors::platform CAORS_TARGET_SYSTEM)
  if(NOT target_system STREQUAL "Emscripten")
    target_sources(${arg_HOST} PRIVATE ${arg_SOURCES})
    return()
  endif()

  file(TO_CMAKE_PATH "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/background" src)
  add_executable(${name} "${src}/worker.cpp" ${arg_SOURCES})
  target_include_directories(${name} PRIVATE "${dir}")
  target_compile_definitions(${name} PRIVATE
    CAORS_COMPUTE_WORKER=1
    CAORS_COMPUTE_HEADER="${filename}"
    CAORS_COMPUTE_MODULE=${name})
  target_link_libraries(${name} PRIVATE caors::background)
  set_target_properties(${name} PROPERTIES FOLDER "Workers" SUFFIX ".js")
  target_link_options(${name} PRIVATE --no-entry -sENVIRONMENT=worker -sSINGLE_FILE=1
    -sALLOW_MEMORY_GROWTH=1 -sABORTING_MALLOC=0
    -sEXPORTED_FUNCTIONS=_malloc,_free,_caors_compute,_caors_manifest
    -sEXPORTED_RUNTIME_METHODS=UTF8ToString
    "SHELL:--pre-js '${src}/worker.js'")
  set_property(TARGET ${name} APPEND PROPERTY LINK_DEPENDS "${src}/worker.js")
  # 只重编包含脚本名的小翻译单元，避免业务代码随 Worker 实现变化重编。
  set(out "${CMAKE_CURRENT_BINARY_DIR}/caors-compute/${name}/$<CONFIG>")
  add_custom_command(OUTPUT "${out}/path.cpp" "${out}/asset.txt"
    COMMAND "${CMAKE_COMMAND}" "-Dworker=$<TARGET_FILE:${name}>" "-Dname=${name}"
            "-Dout=${out}" -P "${src}/stamp.cmake"
    DEPENDS ${name} "${src}/stamp.cmake" VERBATIM)
  target_sources(${arg_HOST} PRIVATE "${out}/path.cpp")
  set_property(TARGET ${name} PROPERTY CAORS_COMPUTE_DIR "${out}")
endfunction()

# 安装宿主实际引用的单文件 Worker，允许同一模块部署到多个目录。
function(caors_install_compute_module name)
  cmake_parse_arguments(PARSE_ARGV 1 arg "" "DESTINATION" "")
  if(NOT arg_DESTINATION OR arg_UNPARSED_ARGUMENTS OR arg_KEYWORDS_MISSING_VALUES)
    message(FATAL_ERROR "需要指定 Worker 安装目录 DESTINATION")
  endif()
  get_target_property(out ${name} CAORS_COMPUTE_DIR)
  if(NOT out)
    message(FATAL_ERROR "目标不是 Web 计算模块")
  endif()
  set(code [=[
    file(READ "@out@/asset.txt" asset)
    file(SHA256 "$<TARGET_FILE:@name@>" digest)
    if(NOT asset STREQUAL "@name@.${digest}.js")
      message(FATAL_ERROR "Worker 与宿主记录不匹配，请重新构建宿主")
    endif()
    set(dest "@arg_DESTINATION@")
    if(NOT IS_ABSOLUTE "${dest}")
      set(dest "${CMAKE_INSTALL_PREFIX}/${dest}")
    endif()
    file(INSTALL "$<TARGET_FILE:@name@>" DESTINATION "${dest}" RENAME "${asset}")
  ]=])
  string(CONFIGURE "${code}" code @ONLY)
  install(CODE "${code}")
endfunction()
