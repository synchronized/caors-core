# SPDX-License-Identifier: MIT
# Copyright (c) 2026 CAORS contributors

cmake_minimum_required(VERSION 3.23)
project(caors_component_consumer LANGUAGES CXX)
enable_testing()

# 同一份消费程序分别在源码构建、安装和迁移后的包上运行。
set(CMAKE_DISABLE_FIND_PACKAGE_glm TRUE)
if(TARGET caors)
  set(runtime caors)
else()
  set(runtime caors_runtime::caors)
endif()
function(caors_check_component component probe)
  if(NOT TARGET caors)
    find_package(caors CONFIG REQUIRED COMPONENTS ${component})
  endif()
  add_executable(${probe} ${component}.cpp)
  target_link_libraries(${probe} PRIVATE caors::${component})
  add_test(NAME caors.component.${component} COMMAND ${probe})
  string(REPLACE "_" ";" modules "${component}")
  list(REMOVE_ITEM modules native)
  set_property(TEST caors.component.${component} APPEND PROPERTY LABELS consumer ${modules})
  if(WIN32)
    set_tests_properties(caors.component.${component} PROPERTIES
      ENVIRONMENT_MODIFICATION "PATH=path_list_prepend:$<TARGET_FILE_DIR:${runtime}>")
  endif()
endfunction()

foreach(component IN ITEMS base platform memory containers identity core data meta events diagnostics execution)
  caors_check_component(${component} caors_component_${component}_test)
endforeach()
caors_check_component(serialization_native native_save_test)
caors_check_component(memory_containers memory_containers_test)
caors_check_component(memory_diagnostics memory_diagnostics_test)
caors_check_component(jobs jobs_test)
caors_check_component(async async_request_test)
# Web 入口先返回，必须确认最后一轮事件回调确实执行。
if(EMSCRIPTEN)
  set_tests_properties(caors.component.async PROPERTIES PASS_REGULAR_EXPRESSION "async request resumed")
endif()
caors_check_component(async_jobs async_jobs_test)
caors_check_component(events_async events_async_test)
caors_check_component(events_execution events_execution_test)
caors_check_component(execution_diagnostics execution_diagnostics_test)
caors_check_component(jobs_diagnostics jobs_diagnostics_test)

# 替换函数仅编入这个宿主，避免影响同一次构建中的其他消费程序。
add_executable(host_heap_test host_heap.cpp)
target_link_libraries(host_heap_test PRIVATE caors::memory)
add_test(NAME caors.component.host_heap COMMAND host_heap_test)
set_property(TEST caors.component.host_heap APPEND PROPERTY LABELS memory consumer allocation)
if(WIN32)
  set_tests_properties(caors.component.host_heap PROPERTIES
    ENVIRONMENT_MODIFICATION "PATH=path_list_prepend:$<TARGET_FILE_DIR:${runtime}>")
endif()
