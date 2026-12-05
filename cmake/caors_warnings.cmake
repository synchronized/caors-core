# SPDX-License-Identifier: MIT
# Copyright (c) 2026 CAORS contributors

# 编译警告默认只作用于本项目目标，不传递给下游使用者。
option(CAORS_ENABLE_WARNINGS "启用 CAORS 目标编译警告" ON)
option(CAORS_ENABLE_PEDANTIC_WARNINGS "启用 CAORS 目标严格标准扩展警告" OFF)
option(CAORS_WARNINGS_AS_ERRORS "将 CAORS 目标编译警告视为错误" ON)

function(caors_target_compile_warnings target)
  if(NOT TARGET ${target})
    message(FATAL_ERROR "目标不存在: ${target}")
  endif()

  if(NOT CAORS_ENABLE_WARNINGS)
    return()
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

  # CAORS 的 C++ DLL 要求宿主统一重编译；不导出 STL 实现类型，也保留显式对齐填充。
  # 仅豁免这三个布局诊断，其他 /W4 诊断仍由 /WX 拦截，选项不传给下游。
  target_compile_options(${target} PRIVATE
    $<$<COMPILE_LANG_AND_ID:CXX,MSVC>:/wd4251>
    $<$<COMPILE_LANG_AND_ID:CXX,MSVC>:/wd4275>
    $<$<COMPILE_LANG_AND_ID:CXX,MSVC>:/wd4324>
  )

  if(CAORS_ENABLE_PEDANTIC_WARNINGS)
    target_compile_options(
      ${target}
      PRIVATE
        $<$<COMPILE_LANG_AND_ID:C,GNU,Clang,AppleClang>:-Wpedantic>
        $<$<COMPILE_LANG_AND_ID:CXX,GNU,Clang,AppleClang>:-Wpedantic>
    )
  endif()

  if(NOT CAORS_WARNINGS_AS_ERRORS)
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
