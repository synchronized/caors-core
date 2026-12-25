# SPDX-License-Identifier: MIT
# Copyright (c) 2026 CAORS contributors

if(NOT CAORS_BUILD_SHARED)
  return()
endif()

set(module_targets)
foreach(fixture IN ITEMS reflected_module codec_module failed_module)
  set(target caors_meta_lifetime_${fixture})
  add_library(${target} MODULE ${fixture}.cpp)
  caors_set_target_folder(${target} Tests/Meta)
  target_link_libraries(${target} PRIVATE caors::caors)
  target_compile_definitions(${target} PRIVATE CAORS_TEST_MODULE_EXPORTS)
  caors_target_compile_warnings(${target})
  set_target_properties(${target} PROPERTIES
    CXX_VISIBILITY_PRESET hidden VISIBILITY_INLINES_HIDDEN YES)
  if(caors_target_SYSTEM STREQUAL "Linux")
    target_compile_options(${target} PRIVATE $<$<COMPILE_LANG_AND_ID:CXX,GNU>:-fno-gnu-unique>)
  endif()
  list(APPEND module_targets ${target})
endforeach()

add_executable(caors_meta_module_lifetime_test host.cpp)
caors_set_target_folder(caors_meta_module_lifetime_test Tests/Meta)
target_link_libraries(caors_meta_module_lifetime_test PRIVATE caors::caors)
caors_target_compile_warnings(caors_meta_module_lifetime_test)
add_dependencies(caors_meta_module_lifetime_test ${module_targets})
if(MSVC)
  set_target_properties(caors_meta_module_lifetime_test ${module_targets}
    PROPERTIES MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL")
endif()
caors_sync_test_runtime(caors_meta_module_lifetime_test)
add_test(NAME caors.meta.module_lifetime COMMAND caors_meta_module_lifetime_test
  $<TARGET_FILE:caors_meta_lifetime_reflected_module>
  $<TARGET_FILE:caors_meta_lifetime_codec_module>
  $<TARGET_FILE:caors_meta_lifetime_failed_module>)
caors_configure_test(caors.meta.module_lifetime PROJECT caors MODULES meta TYPE integration RISKS abi lifetime)
