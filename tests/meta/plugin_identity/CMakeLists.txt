# SPDX-License-Identifier: MIT
# Copyright (c) 2026 CAORS contributors

if(NOT CAORS_BUILD_SHARED)
  message(STATUS "跳过 meta plugin identity 测试：该测试要求 CAORS_BUILD_SHARED=ON")
  return()
endif()

set(
  PLUGIN_SUPPORT_HEADERS
  "${CMAKE_CURRENT_SOURCE_DIR}/plugin_identity_test_support.h"
  "${CMAKE_CURRENT_SOURCE_DIR}/shared_capability_adapter.h"
)

add_library(caors_meta_identity_plugin_a SHARED plugin_a.cpp private_types.cpp ${PLUGIN_SUPPORT_HEADERS})
caors_set_target_folder(caors_meta_identity_plugin_a Tests/Meta)
add_library(caors_meta_identity_plugin_b SHARED plugin_b.cpp private_types.cpp ${PLUGIN_SUPPORT_HEADERS})
caors_set_target_folder(caors_meta_identity_plugin_b Tests/Meta)

foreach(PLUGIN_TARGET IN ITEMS caors_meta_identity_plugin_a caors_meta_identity_plugin_b)
  target_compile_features(${PLUGIN_TARGET} PRIVATE cxx_std_20)
  caors_target_compile_warnings(${PLUGIN_TARGET})
  target_include_directories(${PLUGIN_TARGET} PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
  target_link_libraries(${PLUGIN_TARGET} PRIVATE caors::caors)
  # 插件内部模板与静态状态必须隔离，只有显式标记的 C ABI 入口对外可见。
  set_target_properties(${PLUGIN_TARGET} PROPERTIES
    CXX_VISIBILITY_PRESET hidden
    C_VISIBILITY_PRESET hidden
    VISIBILITY_INLINES_HIDDEN YES
  )
  # GNU unique 会使 dlclose 跳过真实卸载，不能用于可卸载插件。
  if(caors_target_SYSTEM STREQUAL "Linux")
    target_compile_options(${PLUGIN_TARGET} PRIVATE
      $<$<COMPILE_LANG_AND_ID:CXX,GNU>:-fno-gnu-unique>)
  endif()
endforeach()

add_executable(caors_meta_plugin_identity_test plugin_identity_test.cpp ${PLUGIN_SUPPORT_HEADERS})
caors_set_target_folder(caors_meta_plugin_identity_test Tests/Meta)
target_compile_features(caors_meta_plugin_identity_test PRIVATE cxx_std_20)
caors_target_compile_warnings(caors_meta_plugin_identity_test)
target_include_directories(caors_meta_plugin_identity_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(caors_meta_plugin_identity_test PRIVATE caors::caors ${CMAKE_DL_LIBS})
add_dependencies(caors_meta_plugin_identity_test caors_meta_identity_plugin_a
                 caors_meta_identity_plugin_b)

caors_sync_test_runtime(caors_meta_plugin_identity_test)

add_test(
  NAME caors.meta.plugin_identity
  COMMAND
    caors_meta_plugin_identity_test $<TARGET_FILE:caors_meta_identity_plugin_a>
    $<TARGET_FILE:caors_meta_identity_plugin_b>
)
caors_configure_test(caors.meta.plugin_identity PROJECT caors MODULES meta identity TYPE integration RISKS abi lifetime concurrency)

add_test(
  NAME caors.meta.plugin_identity_reverse
  COMMAND
    caors_meta_plugin_identity_test $<TARGET_FILE:caors_meta_identity_plugin_a>
    $<TARGET_FILE:caors_meta_identity_plugin_b> --reverse
)
caors_configure_test(caors.meta.plugin_identity_reverse PROJECT caors MODULES meta identity TYPE integration RISKS abi lifetime concurrency)
