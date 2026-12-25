# SPDX-License-Identifier: MIT
# Copyright (c) 2026 CAORS contributors

cmake_minimum_required(VERSION 3.23)

project(caors_installed_consumer LANGUAGES CXX)
enable_testing()
include("${CMAKE_CURRENT_LIST_DIR}/../../caors_test_support.cmake")

add_subdirectory(../components components)
add_subdirectory(../math_component math_component)
add_subdirectory(../math_identity_component math_identity_component)
add_subdirectory(../math_meta_component math_meta_component)
add_subdirectory(../math_serialization_component math_serialization_component)
add_subdirectory(../save_inspector save_inspector)
find_package(
  caors
  CONFIG
  REQUIRED
  NO_CMAKE_PACKAGE_REGISTRY
  NO_CMAKE_SYSTEM_PACKAGE_REGISTRY
)

if(NOT TARGET caors::caors)
  message(FATAL_ERROR "安装包没有导出 caors::caors")
endif()

message(STATUS "使用 CAORS package: ${caors_DIR}")

add_executable(caors_installed_type_id stable_type_id.cpp)
caors_set_target_folder(caors_installed_type_id Tests/Consumers)
target_compile_features(caors_installed_type_id PRIVATE cxx_std_20)
target_link_libraries(caors_installed_type_id PRIVATE caors::caors)
add_test(NAME caors.installed_type_write COMMAND caors_installed_type_id write)
caors_configure_test(caors.installed_type_write PROJECT caors MODULES identity TYPE consumer)
add_test(NAME caors.installed_type_read COMMAND caors_installed_type_id read)
caors_configure_test(caors.installed_type_read PROJECT caors MODULES identity TYPE consumer)
set_tests_properties(caors.installed_type_write PROPERTIES FIXTURES_SETUP stable_id)
set_tests_properties(caors.installed_type_read PROPERTIES FIXTURES_REQUIRED stable_id)

add_executable(caors_installed_consumer main.cpp)
caors_set_target_folder(caors_installed_consumer Tests/Consumers)
target_compile_features(caors_installed_consumer PRIVATE cxx_std_20)
target_link_libraries(caors_installed_consumer PRIVATE caors::caors)

add_executable(caors_installed_execution_consumer ../components/execution.cpp)
caors_set_target_folder(caors_installed_execution_consumer Tests/Consumers)
target_compile_features(caors_installed_execution_consumer PRIVATE cxx_std_20)
target_link_libraries(caors_installed_execution_consumer PRIVATE caors::caors)

add_executable(caors_installed_coroutine_consumer coroutine.cpp)
caors_set_target_folder(caors_installed_coroutine_consumer Tests/Consumers)
target_compile_features(caors_installed_coroutine_consumer PRIVATE cxx_std_20)
target_link_libraries(caors_installed_coroutine_consumer PRIVATE caors::caors)


# 静态安装包需要能够私有并入另一个共享库。
add_library(caors_installed_shared_host SHARED shared_host.cpp)
caors_set_target_folder(caors_installed_shared_host Tests/Consumers)
target_link_libraries(caors_installed_shared_host PRIVATE caors::caors)
add_executable(caors_installed_shared_host_consumer shared_host_main.cpp)
caors_set_target_folder(caors_installed_shared_host_consumer Tests/Consumers)
target_compile_features(caors_installed_shared_host_consumer PRIVATE cxx_std_20)
get_target_property(CAORS_CONSUMER_INCLUDE_DIRS caors::caors INTERFACE_INCLUDE_DIRECTORIES)
target_include_directories(caors_installed_shared_host_consumer PRIVATE ${CAORS_CONSUMER_INCLUDE_DIRS})
target_link_libraries(caors_installed_shared_host_consumer PRIVATE caors_installed_shared_host)

add_library(caors_installed_static_host STATIC shared_host.cpp)
caors_set_target_folder(caors_installed_static_host Tests/Consumers)
target_link_libraries(caors_installed_static_host PRIVATE caors::caors)
add_executable(caors_installed_static_host_consumer shared_host_main.cpp)
caors_set_target_folder(caors_installed_static_host_consumer Tests/Consumers)
target_compile_features(caors_installed_static_host_consumer PRIVATE cxx_std_20)
target_include_directories(caors_installed_static_host_consumer PRIVATE ${CAORS_CONSUMER_INCLUDE_DIRS})
target_link_libraries(caors_installed_static_host_consumer PRIVATE caors_installed_static_host)

add_test(NAME caors.installed_static_host_consumer COMMAND caors_installed_static_host_consumer)
caors_configure_test(caors.installed_static_host_consumer PROJECT caors MODULES core TYPE consumer RISKS abi)
add_test(NAME caors.installed_shared_host_consumer COMMAND caors_installed_shared_host_consumer)
caors_configure_test(caors.installed_shared_host_consumer PROJECT caors MODULES core TYPE consumer RISKS abi)
add_test(NAME caors.installed_consumer COMMAND caors_installed_consumer)
caors_configure_test(caors.installed_consumer PROJECT caors MODULES core TYPE consumer)
add_test(NAME caors.installed_execution_consumer COMMAND caors_installed_execution_consumer)
caors_configure_test(caors.installed_execution_consumer PROJECT caors MODULES execution TYPE consumer)
add_test(NAME caors.installed_coroutine_consumer COMMAND caors_installed_coroutine_consumer)
caors_configure_test(caors.installed_coroutine_consumer PROJECT caors MODULES async TYPE consumer)

if(CAORS_INSTALLED_SHARED)
  # 聚合目标构建的 DLL 与仅链接 Memory 的宿主必须见到同一个默认资源。
  target_link_libraries(caors_installed_shared_host_consumer PRIVATE caors::memory)
  target_compile_definitions(caors_installed_shared_host_consumer PRIVATE CAORS_TEST_SHARED_RUNTIME)
  get_target_property(target_system caors::platform CAORS_TARGET_SYSTEM)
  if(target_system MATCHES "^Windows")
    set(CAORS_INSTALLED_RUNTIME_VARIABLE PATH)
  elseif(target_system MATCHES "^(Darwin|iOS|tvOS|watchOS|visionOS)$")
    set(CAORS_INSTALLED_RUNTIME_VARIABLE DYLD_LIBRARY_PATH)
  else()
    set(CAORS_INSTALLED_RUNTIME_VARIABLE LD_LIBRARY_PATH)
  endif()

  foreach(
    CONSUMER_TEST
    IN ITEMS
      caors.installed_consumer
      caors.installed_type_write
      caors.installed_type_read
      caors.installed_execution_consumer
      caors.installed_coroutine_consumer
      caors.installed_shared_host_consumer
      caors.installed_static_host_consumer
  )
    set_property(
      TEST ${CONSUMER_TEST}
      PROPERTY ENVIRONMENT_MODIFICATION
               "${CAORS_INSTALLED_RUNTIME_VARIABLE}=path_list_prepend:$<TARGET_FILE_DIR:caors_runtime::caors>"
    )
  endforeach()
endif()
