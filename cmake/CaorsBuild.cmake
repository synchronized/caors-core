# SPDX-License-Identifier: MIT
# Copyright (c) 2026 CAORS contributors

# 单独加载时不启用语言，也不读取 Runtime 的选项。
function(_caors_check_build_origin)
  include("${CMAKE_CURRENT_FUNCTION_LIST_DIR}/caors_version.cmake")
  file(REAL_PATH "${CMAKE_CURRENT_FUNCTION_LIST_DIR}" source)
  get_property(loaded GLOBAL PROPERTY CAORS_BUILD_MODULE_ORIGIN)
  if(loaded AND NOT loaded STREQUAL "${source}@${CAORS_PROJECT_VERSION}")
    message(FATAL_ERROR "CaorsBuild 来源或版本冲突：${loaded} 与 ${source}@${CAORS_PROJECT_VERSION}")
  endif()
  set_property(GLOBAL PROPERTY CAORS_BUILD_MODULE_ORIGIN "${source}@${CAORS_PROJECT_VERSION}")
endfunction()
_caors_check_build_origin()
include("${CMAKE_CURRENT_LIST_DIR}/caors_dependency_cache.cmake")

# 将带根 CMakeLists.txt 的锁定源码作为子工程引入。OPTIONS 为普通变量名和值的配对。
function(caors_add_dependency _caors_name)
  cmake_parse_arguments(PARSE_ARGV 1 dep "" "URL;SHA256;ROOT;OFFLINE;TIMEOUT" "OPTIONS")
  if(DEFINED dep_UNPARSED_ARGUMENTS OR DEFINED dep_KEYWORDS_MISSING_VALUES OR
     NOT _caors_name MATCHES "^[A-Za-z0-9_-]+$" OR NOT dep_URL OR NOT dep_SHA256)
    message(FATAL_ERROR "caors_add_dependency 需要名称、URL 和 SHA256，选项须有值")
  endif()
  if(NOT DEFINED dep_ROOT)
    set(dep_ROOT "${CMAKE_BINARY_DIR}/_deps/caors-cache")
  endif()
  if(NOT DEFINED dep_OFFLINE)
    set(dep_OFFLINE OFF)
  endif()
  if(NOT DEFINED dep_TIMEOUT)
    set(dep_TIMEOUT 300)
  endif()

  # 选项顺序不影响复用。逐对摘要避免值中的分隔符造成歧义。
  set(_caors_keys "")
  set(_caors_pairs "")
  while(DEFINED dep_OPTIONS AND NOT "${dep_OPTIONS}" STREQUAL "")
    list(LENGTH dep_OPTIONS _caors_count)
    if(_caors_count LESS 2)
      message(FATAL_ERROR "${_caors_name}: OPTIONS 需要成对的变量名和值")
    endif()
    list(POP_FRONT dep_OPTIONS _caors_key _caors_value)
    if(NOT _caors_key MATCHES "^[A-Za-z_][A-Za-z0-9_]*$"
       OR _caors_key MATCHES "^(_caors_|CMAKE_|ARG[CVN])"
       OR _caors_key IN_LIST _caors_keys)
      message(FATAL_ERROR "${_caors_name}: OPTIONS 变量名无效或重复：${_caors_key}")
    endif()
    list(APPEND _caors_keys "${_caors_key}")
    set(_caors_option_${_caors_key} "${_caors_value}")
    string(SHA256 _caors_pair "${_caors_key}=${_caors_value}")
    list(APPEND _caors_pairs "${_caors_pair}")
  endwhile()
  list(SORT _caors_pairs)
  string(SHA256 _caors_signature "${dep_SHA256};${_caors_pairs}")
  set(_caors_property_name "CAORS_BUILD_DEPENDENCY_${_caors_name}")
  get_property(_caors_previous GLOBAL PROPERTY "${_caors_property_name}")
  if(_caors_previous)
    if(NOT _caors_previous STREQUAL _caors_signature)
      message(FATAL_ERROR "${_caors_name}: caors_add_dependency 同名依赖的 SHA256 或 OPTIONS 冲突")
    endif()
    return()
  endif()

  caors_cache_source(_caors_source NAME "${_caors_name}"
    URL "${dep_URL}" SHA256 "${dep_SHA256}"
    MARKER CMakeLists.txt ROOT "${dep_ROOT}" OFFLINE "${dep_OFFLINE}" TIMEOUT "${dep_TIMEOUT}")
  set_property(GLOBAL PROPERTY "${_caors_property_name}" "${_caors_signature}")
  # 最后才设置普通变量，保留宿主的值和缓存。旧项目的 option() 默认遵循 CMP0077。
  set(_caors_binary "${CMAKE_CURRENT_BINARY_DIR}/_deps/${_caors_name}-build")
  set(CMAKE_POLICY_DEFAULT_CMP0077 NEW)
  foreach(_caors_key IN LISTS _caors_keys)
    set(${_caors_key} "${_caors_option_${_caors_key}}")
  endforeach()
  add_subdirectory("${_caors_source}" "${_caors_binary}" EXCLUDE_FROM_ALL)
endfunction()

# 输出目标与宿主平台，保留苹果多架构列表。
function(caors_detect_platform)
  cmake_parse_arguments(PARSE_ARGV 0 arg "" "PREFIX" "")
  if(NOT arg_PREFIX OR arg_UNPARSED_ARGUMENTS)
    message(FATAL_ERROR "caors_detect_platform 需要 PREFIX")
  endif()
  set(arch "${CMAKE_SYSTEM_PROCESSOR}")
  if(APPLE AND CMAKE_OSX_ARCHITECTURES)
    set(arch "${CMAKE_OSX_ARCHITECTURES}")
  endif()
  set(${arg_PREFIX}_SYSTEM "${CMAKE_SYSTEM_NAME}" PARENT_SCOPE)
  set(${arg_PREFIX}_ARCH "${arch}" PARENT_SCOPE)
  set(${arg_PREFIX}_HOST_SYSTEM "${CMAKE_HOST_SYSTEM_NAME}" PARENT_SCOPE)
  set(${arg_PREFIX}_HOST_ARCH "${CMAKE_HOST_SYSTEM_PROCESSOR}" PARENT_SCOPE)
endfunction()

function(caors_detect_compiler)
  cmake_parse_arguments(PARSE_ARGV 0 arg "" "PREFIX;LANGUAGE" "")
  if(NOT arg_PREFIX OR arg_UNPARSED_ARGUMENTS OR NOT arg_LANGUAGE MATCHES "^(C|CXX)$"
      OR NOT CMAKE_${arg_LANGUAGE}_COMPILER_LOADED)
    message(FATAL_ERROR "需要 PREFIX 和已启用的 LANGUAGE C 或 CXX")
  endif()
  foreach(key IN ITEMS ID VERSION FRONTEND_VARIANT)
    set(${arg_PREFIX}_${key} "${CMAKE_${arg_LANGUAGE}_COMPILER_${key}}" PARENT_SCOPE)
  endforeach()
endfunction()

# 显式请求优先。父项目设置 OFF 和没有设置是两种不同的选择。
function(caors_resolve_linkage)
  cmake_parse_arguments(PARSE_ARGV 0 arg "" "OUT_VAR;REQUEST" "")
  if(NOT arg_OUT_VAR OR arg_UNPARSED_ARGUMENTS OR NOT arg_REQUEST MATCHES "^(AUTO|STATIC|SHARED)$")
    message(FATAL_ERROR "需要 OUT_VAR 和 REQUEST AUTO、STATIC 或 SHARED")
  endif()
  set(mode "${arg_REQUEST}")
  if(mode STREQUAL "AUTO")
    if(DEFINED BUILD_SHARED_LIBS)
      if(BUILD_SHARED_LIBS)
        set(mode SHARED)
      else()
        set(mode STATIC)
      endif()
    elseif(EMSCRIPTEN OR CMAKE_SYSTEM_NAME STREQUAL "Emscripten")
      set(mode STATIC)
    elseif(CMAKE_SYSTEM_NAME MATCHES "^(Windows|Linux|Darwin|Android|FreeBSD)$")
      set(mode SHARED)
    else()
      message(FATAL_ERROR "请为目标平台 ${CMAKE_SYSTEM_NAME} 显式指定 STATIC 或 SHARED")
    endif()
  endif()
  if(mode STREQUAL "SHARED" AND (EMSCRIPTEN OR CMAKE_SYSTEM_NAME STREQUAL "Emscripten"))
    message(FATAL_ERROR "Emscripten 基线仅支持静态库，请设置 CAORS_LIBRARY_TYPE=STATIC")
  endif()
  set(${arg_OUT_VAR} "${mode}" PARENT_SCOPE)
endfunction()

function(caors_target_warnings target)
  cmake_parse_arguments(PARSE_ARGV 1 arg "" "LEVEL;WARNINGS_AS_ERRORS" "")
  if(arg_UNPARSED_ARGUMENTS OR arg_KEYWORDS_MISSING_VALUES OR NOT arg_LEVEL MATCHES "^(DEFAULT|STRICT)$")
    message(FATAL_ERROR "需要 LEVEL DEFAULT 或 STRICT，可选 WARNINGS_AS_ERRORS ON 或 OFF")
  endif()
  foreach(lang IN ITEMS C CXX)
    # clang-cl 将 -Wall 解析为 MSVC /Wall；显式转交给 Clang 才是项目选用的警告组。
    if(CMAKE_${lang}_COMPILER_ID STREQUAL "Clang" AND
       CMAKE_${lang}_COMPILER_FRONTEND_VARIANT STREQUAL "MSVC")
      target_compile_options(${target} PRIVATE
        "$<$<COMPILE_LANGUAGE:${lang}>:/clang:-Wall;/clang:-Wextra>")
    else()
      target_compile_options(${target} PRIVATE
        "$<$<COMPILE_LANG_AND_ID:${lang},MSVC>:/W4>"
        "$<$<COMPILE_LANG_AND_ID:${lang},GNU,Clang,AppleClang>:-Wall;-Wextra>")
    endif()
  endforeach()

  if(arg_LEVEL STREQUAL "STRICT")
    target_compile_options(
      ${target}
      PRIVATE
        $<$<COMPILE_LANG_AND_ID:C,GNU,Clang,AppleClang>:-Wpedantic>
        $<$<COMPILE_LANG_AND_ID:CXX,GNU,Clang,AppleClang>:-Wpedantic>
    )
  endif()

  if(NOT arg_WARNINGS_AS_ERRORS)
    return()
  endif()

  if(CMAKE_VERSION VERSION_GREATER_EQUAL "3.24")
    set_property(TARGET ${target} PROPERTY COMPILE_WARNING_AS_ERROR ON)
    return()
  endif()

  target_compile_options(
    ${target}
    PRIVATE
      $<$<COMPILE_LANG_AND_ID:C,MSVC>:/WX>
      $<$<COMPILE_LANG_AND_ID:CXX,MSVC>:/WX>
      $<$<COMPILE_LANG_AND_ID:C,GNU,Clang,AppleClang>:-Werror>
      $<$<COMPILE_LANG_AND_ID:CXX,GNU,Clang,AppleClang>:-Werror>
  )
endfunction()

# 静态库自身没有最终链接步骤，将运行库选项传到最终消费目标。
function(caors_target_sanitizers target)
  cmake_parse_arguments(PARSE_ARGV 1 arg "" "" "SANITIZERS")
  if(arg_UNPARSED_ARGUMENTS OR NOT arg_SANITIZERS)
    message(FATAL_ERROR "请指定 SANITIZERS address 或 undefined")
  endif()
  foreach(kind IN LISTS arg_SANITIZERS)
    if(NOT kind MATCHES "^(address|undefined)$")
      message(FATAL_ERROR "不支持的 sanitizer：${kind}")
    endif()
  endforeach()
  get_property(languages GLOBAL PROPERTY ENABLED_LANGUAGES)
  foreach(lang IN ITEMS C CXX)
    if(lang IN_LIST languages AND (NOT CMAKE_${lang}_COMPILER_ID MATCHES "^(Clang|GNU)$"
        OR CMAKE_${lang}_COMPILER_FRONTEND_VARIANT STREQUAL "MSVC"))
      message(FATAL_ERROR "当前 sanitizer 需要 GCC 或 GNU 前端的 Clang")
    endif()
  endforeach()
  list(JOIN arg_SANITIZERS "," kinds)
  target_compile_options(${target} PRIVATE
    "$<$<COMPILE_LANGUAGE:C,CXX>:-fsanitize=${kinds};-fno-omit-frame-pointer>")
  get_target_property(type ${target} TYPE)
  if(type STREQUAL "STATIC_LIBRARY" OR type STREQUAL "OBJECT_LIBRARY")
    target_link_options(${target} INTERFACE "-fsanitize=${kinds}")
  else()
    target_link_options(${target} PRIVATE "-fsanitize=${kinds}")
  endif()
endfunction()
