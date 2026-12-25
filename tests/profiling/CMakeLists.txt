# SPDX-License-Identifier: MIT
# Copyright (c) 2026 CAORS contributors

cmake_minimum_required(VERSION 3.23)
if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
  project(caors_profiling_check LANGUAGES CXX)
  enable_testing()
  include("${CMAKE_CURRENT_LIST_DIR}/../caors_test_support.cmake")
  if(BASE_FIRST)
    find_package(caors REQUIRED CONFIG COMPONENTS base)
  endif()
  find_package(caors REQUIRED CONFIG COMPONENTS profiling)
  if(NOT BASE_FIRST AND TARGET caors_runtime::caors)
    message(FATAL_ERROR "独立 profiling 引入了 CAORS Runtime")
  endif()
endif()

add_executable(caors_profile_probe probe.cpp)
caors_set_target_folder(caors_profile_probe Tests/Profiling)
target_link_libraries(caors_profile_probe PRIVATE caors::profiling)
add_test(NAME profiling.probe COMMAND caors_profile_probe)
caors_configure_test(profiling.probe PROJECT caors MODULES profiling TYPE contract)

if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
  find_package(caors REQUIRED CONFIG COMPONENTS jobs platform)
endif()
add_executable(caors_profile_host host.cpp)
caors_set_target_folder(caors_profile_host Tests/Profiling)
target_link_libraries(caors_profile_host PRIVATE caors::jobs caors::platform caors::profiling)
get_target_property(target_system caors::platform CAORS_TARGET_SYSTEM)
if(target_system STREQUAL "Emscripten")
  add_test(NAME profiling.host COMMAND caors_profile_host)
  caors_configure_test(profiling.host PROJECT caors MODULES profiling TYPE integration)
else()
  # 可卸载模块不向 Client 留下源码位置，区间由常驻宿主维护。
  add_library(caors_profile_plugin MODULE plugin.cpp)
  caors_set_target_folder(caors_profile_plugin Tests/Profiling)
  set_target_properties(caors_profile_plugin PROPERTIES WINDOWS_EXPORT_ALL_SYMBOLS ON
    CXX_VISIBILITY_PRESET default)
  add_dependencies(caors_profile_host caors_profile_plugin)
  add_test(NAME profiling.host COMMAND caors_profile_host test "$<TARGET_FILE:caors_profile_plugin>")
  caors_configure_test(profiling.host PROJECT caors MODULES profiling TYPE integration)
endif()

# 探针和插件不链接 Runtime，在仓库内单独启用相同的检测参数。
if(NOT CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
  caors_target_asan(caors_profile_probe PRIVATE)
  if(TARGET caors_profile_plugin)
    caors_target_asan(caors_profile_plugin PRIVATE)
  endif()
endif()

# 普通消费目标只需要最终链接依赖，不应继承埋点宏。
add_executable(caors_profile_runtime runtime.cpp)
caors_set_target_folder(caors_profile_runtime Tests/Profiling)
target_link_libraries(caors_profile_runtime PRIVATE caors::jobs)
add_test(NAME profiling.runtime COMMAND caors_profile_runtime)
caors_configure_test(profiling.runtime PROJECT caors MODULES profiling TYPE integration)

# 用测试进程的搜索路径部署动态依赖，避免并行生成时复制同一 DLL。
if(target_system MATCHES "^Windows")
  foreach(lib caors::caors caors_runtime::caors Tracy::TracyClient)
    if(TARGET ${lib})
      get_target_property(kind ${lib} TYPE)
      if(kind STREQUAL "SHARED_LIBRARY")
        set_property(TEST profiling.host profiling.runtime APPEND PROPERTY ENVIRONMENT_MODIFICATION
          "PATH=path_list_prepend:$<TARGET_FILE_DIR:${lib}>")
        if(lib STREQUAL "Tracy::TracyClient")
          set_property(TEST profiling.probe APPEND PROPERTY ENVIRONMENT_MODIFICATION
            "PATH=path_list_prepend:$<TARGET_FILE_DIR:${lib}>")
        endif()
      endif()
    endif()
  endforeach()
endif()
