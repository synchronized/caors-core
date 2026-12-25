# SPDX-License-Identifier: MIT
# Copyright (c) 2026 CAORS contributors

include("${CMAKE_CURRENT_LIST_DIR}/caors_test_support.cmake")

# 只更新 DLL 实现时导入库可能不变，宿主不会重新链接。每次构建插件宿主都核对本地副本。
function(caors_sync_test_runtime host)
  if(caors_target_SYSTEM MATCHES "^Windows" AND CAORS_BUILD_SHARED)
    add_custom_target(${host}_runtime
      COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:${host}>"
      COMMAND ${CMAKE_COMMAND} -E copy_if_different "$<TARGET_FILE:caors>"
              "$<TARGET_FILE_DIR:${host}>"
      DEPENDS caors
      VERBATIM)
    caors_set_target_folder(${host}_runtime Tests/Utilities)
    add_dependencies(${host} ${host}_runtime)
  endif()
endfunction()

function(caors_add_test_directory TEST_DIRECTORY)
  set(TEST_SOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/${TEST_DIRECTORY}")
  file(
    GLOB TEST_SOURCES
    CONFIGURE_DEPENDS
    "${TEST_SOURCE_DIR}/*.cpp"
    "${TEST_SOURCE_DIR}/*.hpp"
    "${TEST_SOURCE_DIR}/*.h"
  )
  set(GENERATED_TEST_SOURCES)

  if(TEST_DIRECTORY STREQUAL "headers")
    file(
      GLOB_RECURSE CAORS_HEADER_SELF_CONTAINED_HEADERS
      CONFIGURE_DEPENDS
      "${CAORS_ROOT_DIR}/include/caors/*.h"
      "${CAORS_ROOT_DIR}/include/caors/*.hpp"
    )

    set(CAORS_GENERATED_HEADER_TEST_DIR
        "${CMAKE_CURRENT_BINARY_DIR}/generated/header_self_contained")
    file(MAKE_DIRECTORY "${CAORS_GENERATED_HEADER_TEST_DIR}")

    foreach(CAORS_HEADER IN LISTS CAORS_HEADER_SELF_CONTAINED_HEADERS)
      file(RELATIVE_PATH CAORS_HEADER_RELATIVE "${CAORS_ROOT_DIR}/include" "${CAORS_HEADER}")
      string(REPLACE "\\" "/" CAORS_HEADER_INCLUDE "${CAORS_HEADER_RELATIVE}")
      if(CAORS_HEADER_INCLUDE MATCHES "/detail/")
        continue()
      endif()

      string(MAKE_C_IDENTIFIER "${CAORS_HEADER_INCLUDE}" CAORS_HEADER_IDENTIFIER)
      set(CAORS_GENERATED_HEADER_TEST_SOURCE
          "${CAORS_GENERATED_HEADER_TEST_DIR}/${CAORS_HEADER_IDENTIFIER}.cpp")
      file(
        WRITE "${CAORS_GENERATED_HEADER_TEST_SOURCE}"
        "// 此文件由 tests/CMakeLists.txt 生成，用于验证头文件可单独包含。\n"
        "#include <${CAORS_HEADER_INCLUDE}>\n\n"
        "namespace {\n"
        "[[maybe_unused]] constexpr int caors_header_self_contained_check = 0;\n"
        "} // namespace\n"
      )
      list(APPEND GENERATED_TEST_SOURCES "${CAORS_GENERATED_HEADER_TEST_SOURCE}")
    endforeach()
  endif()

  if(NOT TEST_SOURCES AND NOT GENERATED_TEST_SOURCES)
    return()
  endif()

  string(MAKE_C_IDENTIFIER "${TEST_DIRECTORY}" TEST_IDENTIFIER)
  set(TARGET_NAME "caors_${TEST_IDENTIFIER}_test")

  add_executable(${TARGET_NAME})
  target_sources(${TARGET_NAME} PRIVATE ${TEST_SOURCES} ${GENERATED_TEST_SOURCES})
  target_compile_features(${TARGET_NAME} PRIVATE cxx_std_20)
  caors_target_compile_warnings(${TARGET_NAME})
  caors_collect_test_include_directories(TEST_INCLUDE_DIRECTORIES "${TEST_DIRECTORY}")
  target_include_directories(${TARGET_NAME} PRIVATE ${TEST_INCLUDE_DIRECTORIES})

  target_link_libraries(${TARGET_NAME} PRIVATE caors::caors)
  target_link_libraries(${TARGET_NAME} PRIVATE Catch2::Catch2 Catch2::Catch2WithMain)

  if(TEST_SOURCES)
    source_group(TREE "${TEST_SOURCE_DIR}" FILES ${TEST_SOURCES})
  endif()
  if(GENERATED_TEST_SOURCES)
    source_group("Generated" FILES ${GENERATED_TEST_SOURCES})
  endif()

  string(REPLACE "/" "." TEST_NAME "${TEST_DIRECTORY}")
  add_test(NAME "caors.${TEST_NAME}" COMMAND ${TARGET_NAME})
  string(REGEX MATCH "^[^/]+" module "${TEST_DIRECTORY}")
  string(SUBSTRING "${module}" 0 1 initial)
  string(TOUPPER "${initial}" initial)
  string(SUBSTRING "${module}" 1 -1 suffix)
  caors_set_target_folder(${TARGET_NAME} "Tests/${initial}${suffix}")
  if(module STREQUAL "integration")
    string(REGEX REPLACE "^integration/" "" module "${TEST_DIRECTORY}")
    string(REPLACE "_" ";" module "${module}")
    set(kind integration)
  elseif(TEST_DIRECTORY MATCHES "^(math/meta|serialization/math|meta/integration)$")
    set(kind integration)
  elseif(module STREQUAL "headers")
    set(kind contract)
  else()
    set(kind unit)
  endif()
  caors_configure_test("caors.${TEST_NAME}" PROJECT caors MODULES ${module} TYPE "${kind}")
  if(CAORS_BUILD_SHARED)
    set_property(
      TEST "caors.${TEST_NAME}"
      PROPERTY ENVIRONMENT_MODIFICATION
               "PATH=path_list_prepend:$<TARGET_FILE_DIR:caors>"
    )
  endif()
endfunction()

function(caors_collect_test_include_directories OUT_VARIABLE TEST_DIRECTORY)
  set(TEST_INCLUDE_DIRECTORIES "${CMAKE_CURRENT_SOURCE_DIR}/${TEST_DIRECTORY}")
  set(CURRENT_TEST_DIRECTORY "${TEST_DIRECTORY}")

  while(TRUE)
    get_filename_component(PARENT_TEST_DIRECTORY "${CURRENT_TEST_DIRECTORY}" DIRECTORY)
    if(PARENT_TEST_DIRECTORY STREQUAL "" OR PARENT_TEST_DIRECTORY STREQUAL ".")
      break()
    endif()

    list(APPEND TEST_INCLUDE_DIRECTORIES
         "${CMAKE_CURRENT_SOURCE_DIR}/${PARENT_TEST_DIRECTORY}")
    set(CURRENT_TEST_DIRECTORY "${PARENT_TEST_DIRECTORY}")
  endwhile()

  set(${OUT_VARIABLE} ${TEST_INCLUDE_DIRECTORIES} PARENT_SCOPE)
endfunction()

function(caors_add_test_tree TEST_DIRECTORY)
  set(TEST_SOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/${TEST_DIRECTORY}")

  if(EXISTS "${TEST_SOURCE_DIR}/CMakeLists.txt")
    add_subdirectory("${TEST_DIRECTORY}")
    return()
  endif()

  file(GLOB TEST_CHILD_DIRECTORIES CONFIGURE_DEPENDS RELATIVE "${TEST_SOURCE_DIR}"
       "${TEST_SOURCE_DIR}/*")
  list(SORT TEST_CHILD_DIRECTORIES)

  set(TEST_HAS_CHILD_DIRECTORY FALSE)
  foreach(TEST_CHILD_DIRECTORY IN LISTS TEST_CHILD_DIRECTORIES)
    if(IS_DIRECTORY "${TEST_SOURCE_DIR}/${TEST_CHILD_DIRECTORY}")
      set(TEST_HAS_CHILD_DIRECTORY TRUE)
      caors_add_test_tree("${TEST_DIRECTORY}/${TEST_CHILD_DIRECTORY}")
    endif()
  endforeach()

  if(TEST_HAS_CHILD_DIRECTORY)
    file(GLOB TEST_LOCAL_CPP_SOURCES CONFIGURE_DEPENDS "${TEST_SOURCE_DIR}/*.cpp")
    if(TEST_LOCAL_CPP_SOURCES)
      message(FATAL_ERROR
              "测试分组目录不能直接放置 .cpp，请移动到叶子目录: ${TEST_DIRECTORY}")
    endif()
    return()
  endif()

  caors_add_test_directory("${TEST_DIRECTORY}")
endfunction()

# 源码检查在宿主运行，Web 构建同样检查所有平台分支。
find_program(CAORS_TEST_PYTHON NAMES python3 python NO_CMAKE_FIND_ROOT_PATH)
foreach(check IN ITEMS check_includes test_check_includes check_platform test_check_platform)
  add_test(NAME caors.architecture.${check}
    COMMAND "${CAORS_TEST_PYTHON}" -B "${CMAKE_CURRENT_SOURCE_DIR}/architecture/${check}.py")
  caors_configure_test(caors.architecture.${check} PROJECT caors MODULES architecture TYPE contract)
endforeach()

if(NOT TARGET caors_scene_host)
  add_subdirectory("${CAORS_ROOT_DIR}/examples/serialization/scene" "${PROJECT_BINARY_DIR}/tests/scene_host")
endif()
if(TARGET caors_scene_module)
  add_test(NAME caors.integration.scene_host COMMAND caors_scene_host $<TARGET_FILE:caors_scene_module>)
else()
  add_test(NAME caors.integration.scene_host COMMAND caors_scene_host)
endif()
caors_configure_test(caors.integration.scene_host PROJECT caors MODULES serialization TYPE integration RISKS lifetime)
if(caors_target_SYSTEM MATCHES "^Windows")
  set_tests_properties(caors.integration.scene_host PROPERTIES
    ENVIRONMENT_MODIFICATION "PATH=path_list_prepend:$<TARGET_FILE_DIR:caors>")
endif()

if(caors_target_SYSTEM STREQUAL "Emscripten")
  add_subdirectory(base/primitives)
  add_subdirectory(identity/declaration)
  caors_add_test_directory("error")
  caors_add_test_directory("headers")
  add_subdirectory(web)
  return()
endif()

file(GLOB CAORS_TEST_DIRECTORIES CONFIGURE_DEPENDS RELATIVE "${CMAKE_CURRENT_SOURCE_DIR}" "*")
list(SORT CAORS_TEST_DIRECTORIES)

foreach(CAORS_TEST_DIRECTORY IN LISTS CAORS_TEST_DIRECTORIES)
  if(IS_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/${CAORS_TEST_DIRECTORY}")
    caors_add_test_tree("${CAORS_TEST_DIRECTORY}")
  endif()
endforeach()

# 并发与回调重入用例一旦失去进展，应由 CTest 结束独立测试进程。
set_tests_properties(caors.background caors.integration.background_async caors.async.runtime caors.execution.thread_pool caors.jobs.scheduler
  PROPERTIES TIMEOUT 90)

add_test(NAME caors.config.fatal
  COMMAND "${CMAKE_COMMAND}" "-DPROBE=$<TARGET_FILE:caors_config_test>"
    -P "${CMAKE_CURRENT_SOURCE_DIR}/config/check-fatal.cmake")
add_test(NAME caors.memory.backend.pmr_failure COMMAND caors_memory_backend_test "[.pmr-oom]")
if(caors_target_SYSTEM MATCHES "^Windows" AND CAORS_BUILD_SHARED)
  set_tests_properties(caors.config.fatal caors.memory.backend.pmr_failure PROPERTIES
    ENVIRONMENT_MODIFICATION "PATH=path_list_prepend:$<TARGET_FILE_DIR:caors>")
endif()

# 组合测试可从任一相关模块检索。风险只标记实际覆盖该契约的测试组。
caors_configure_test(caors.math.meta PROJECT caors MODULES meta)
caors_configure_test(caors.serialization.math PROJECT caors MODULES math)
caors_configure_test(caors.config.fatal PROJECT caors MODULES config TYPE contract)
caors_configure_test(caors.memory.backend.pmr_failure PROJECT caors MODULES memory TYPE contract)
foreach(test IN ITEMS caors.registration.batch caors.registration.lifecycle caors.registration.type_builder)
  caors_configure_test("${test}" PROJECT caors MODULES meta)
endforeach()
caors_configure_test(caors.integration.background_async PROJECT caors RISKS concurrency lifetime allocation)
caors_configure_test(caors.background PROJECT caors RISKS concurrency lifetime allocation)
foreach(test IN ITEMS caors.async.runtime caors.execution.manual_executor caors.execution.serial_executor
  caors.execution.thread_pool caors.execution.timer_service caors.jobs.scheduler
  caors.diagnostics.counter caors.diagnostics.logger caors.diagnostics.trace
  caors.identity.string_name caors.memory.arena caors.memory.budget caors.memory.debug_tracking
  caors.integration.events_async caors.integration.events_execution caors.integration.memory_containers
  caors.core.foundation_storage caors.meta.builder caors.serialization.messagepack)
  caors_configure_test("${test}" PROJECT caors RISKS concurrency)
endforeach()
foreach(test IN ITEMS caors.async.runtime caors.execution.thread_pool caors.execution.timer_service
  caors.jobs.scheduler caors.registration.lifecycle caors.events.signal caors.events.dispatcher
  caors.integration.events_async caors.integration.events_execution caors.meta.module)
  caors_configure_test("${test}" PROJECT caors RISKS lifetime)
endforeach()
caors_configure_test(caors.meta.cross_module PROJECT caors MODULES serialization RISKS lifetime)
foreach(test IN ITEMS caors.memory.allocator caors.memory.arena caors.memory.backend
  caors.memory.backend.pmr_failure caors.memory.budget caors.memory.debug_tracking
  caors.memory.memory_block caors.memory.pmr caors.memory.pool_trim caors.memory.resource_policy
  caors.memory.size_class_pool caors.memory.virtual_arena caors.containers.standard
  caors.integration.memory_containers caors.core.byte_buffer caors.serialization.container
  caors.serialization.polymorphic)
  caors_configure_test("${test}" PROJECT caors RISKS allocation)
endforeach()
