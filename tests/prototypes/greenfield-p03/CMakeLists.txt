# SPDX-License-Identifier: MIT
# Copyright (c) 2026 CAORS contributors

cmake_minimum_required(VERSION 3.23)
project(p03_identity LANGUAGES CXX)
enable_testing()
find_package(Threads REQUIRED)
get_filename_component(root "${CMAKE_CURRENT_SOURCE_DIR}/../../.." ABSOLUTE)
add_library(identity_runtime SHARED "${root}/src/caors/base/type_id.cpp"
  "${root}/src/caors/base/memory_resource.cpp" "${root}/src/caors/base/assert.cpp")
target_include_directories(identity_runtime PUBLIC "${root}/include")
target_compile_definitions(identity_runtime PRIVATE CAORS_BUILDING_LIBRARY)
target_compile_features(identity_runtime PUBLIC cxx_std_20)
target_link_libraries(identity_runtime PRIVATE Threads::Threads)
if(MSVC)
  target_compile_options(identity_runtime PUBLIC /utf-8 /EHsc)
endif()

foreach(plugin IN ITEMS first second)
  add_library(${plugin} SHARED module.cpp)
  set_target_properties(${plugin} PROPERTIES WINDOWS_EXPORT_ALL_SYMBOLS YES)
  target_compile_definitions(${plugin} PRIVATE P03_QUERY=query_${plugin})
  target_link_libraries(${plugin} PRIVATE identity_runtime)
endforeach()
add_executable(identity_host host.cpp)
target_link_libraries(identity_host PRIVATE first second identity_runtime)
add_test(NAME name_baseline COMMAND identity_host)
