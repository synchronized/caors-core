# SPDX-License-Identifier: MIT
# Copyright (c) 2026 CAORS contributors

include_guard(GLOBAL)
include(CheckCXXSourceCompiles)

function(caors_check_source_location)
  # 与库目标使用相同的最低语言标准，不改变父工程或其他目标的编译选项。
  if(NOT DEFINED CMAKE_CXX_STANDARD OR CMAKE_CXX_STANDARD LESS 20)
    set(CMAKE_CXX_STANDARD 20)
  endif()
  set(CMAKE_CXX_STANDARD_REQUIRED ON)
  set(CMAKE_TRY_COMPILE_TARGET_TYPE STATIC_LIBRARY)
  unset(CAORS_HAS_STD_SOURCE_LOCATION CACHE)
  check_cxx_source_compiles([=[
    #include <source_location>
    constexpr auto location = std::source_location::current();
    static_assert(location.line() > 0);
  ]=] CAORS_HAS_STD_SOURCE_LOCATION)
  if(NOT CAORS_HAS_STD_SOURCE_LOCATION)
    message(FATAL_ERROR
      "CAORS 需要 C++20 std::source_location::current()。请检查编译器与标准库组合。"
      " 当前编译器: ${CMAKE_CXX_COMPILER_ID} ${CMAKE_CXX_COMPILER_VERSION}"
      " (${CMAKE_CXX_COMPILER})")
  endif()
endfunction()

caors_check_source_location()

if(EMSCRIPTEN)
  if(CAORS_BUILD_SHARED)
    message(FATAL_ERROR "Emscripten 基线仅支持静态库，请设置 CAORS_LIBRARY_TYPE=STATIC")
  endif()
  # 编译选项可能在同一构建目录变更，不能沿用旧的能力缓存。
  unset(CAORS_WEB_PTHREADS_ENABLED CACHE)
  check_cxx_source_compiles("#ifndef __EMSCRIPTEN_PTHREADS__
#error single_thread
#endif
int main() {}" CAORS_WEB_PTHREADS_ENABLED)
  if(CAORS_WEB_PTHREADS_ENABLED)
    message(FATAL_ERROR "Emscripten 首版仅验证无 pthread 构建，请移除 -pthread")
  endif()
endif()
