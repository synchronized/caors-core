# SPDX-License-Identifier: MIT
# Copyright (c) 2026 CAORS contributors

add_executable(caors_identity_exit_test exit_test.cpp)
caors_set_target_folder(caors_identity_exit_test Tests/Core)
target_link_libraries(caors_identity_exit_test PRIVATE caors::caors)
target_compile_features(caors_identity_exit_test PRIVATE cxx_std_20)
target_compile_options(caors_identity_exit_test PRIVATE $<$<CXX_COMPILER_ID:MSVC>:/utf-8>)
caors_target_compile_warnings(caors_identity_exit_test)
caors_target_asan(caors_identity_exit_test PRIVATE)
add_test(NAME caors.core.native_identity_exit COMMAND caors_identity_exit_test)
caors_configure_test(caors.core.native_identity_exit PROJECT caors MODULES core identity TYPE contract RISKS lifetime)

add_executable(caors_runtime_identity_exit_test runtime_exit_test.cpp)
caors_set_target_folder(caors_runtime_identity_exit_test Tests/Core)
target_link_libraries(caors_runtime_identity_exit_test PRIVATE caors::caors)
caors_target_compile_warnings(caors_runtime_identity_exit_test)
add_test(NAME caors.core.runtime_identity_exit COMMAND caors_runtime_identity_exit_test)
caors_configure_test(caors.core.runtime_identity_exit PROJECT caors MODULES core identity TYPE contract RISKS lifetime)
if(caors_target_SYSTEM MATCHES "^Windows" AND CAORS_BUILD_SHARED)
  set_tests_properties(caors.core.runtime_identity_exit caors.core.native_identity_exit PROPERTIES
    ENVIRONMENT_MODIFICATION "PATH=path_list_prepend:$<TARGET_FILE_DIR:caors>")
endif()

if(CAORS_BUILD_BENCHMARKS)
  add_executable(caors_identity_probe_benchmark benchmark.cpp)
  caors_set_target_folder(caors_identity_probe_benchmark Benchmarks)
  target_link_libraries(caors_identity_probe_benchmark PRIVATE caors::caors)
  target_compile_features(caors_identity_probe_benchmark PRIVATE cxx_std_20)
  target_compile_options(caors_identity_probe_benchmark PRIVATE $<$<CXX_COMPILER_ID:MSVC>:/utf-8>)
  caors_target_compile_warnings(caors_identity_probe_benchmark)
endif()

if(NOT CAORS_BUILD_SHARED)
  return()
endif()

foreach(peer IN ITEMS a b)
  add_library(caors_identity_probe_${peer} SHARED peer.cpp)
  caors_set_target_folder(caors_identity_probe_${peer} Tests/Core)
  target_compile_definitions(caors_identity_probe_${peer} PRIVATE CAORS_PROBE_ENTRY=probe_${peer})
  target_link_libraries(caors_identity_probe_${peer} PRIVATE caors::caors)
endforeach()

foreach(target IN ITEMS caors_identity_probe_a caors_identity_probe_b)
  set_target_properties(${target} PROPERTIES WINDOWS_EXPORT_ALL_SYMBOLS ON CXX_VISIBILITY_PRESET default)
  caors_target_compile_warnings(${target})
  target_compile_options(${target} PRIVATE $<$<CXX_COMPILER_ID:MSVC>:/utf-8>)
endforeach()

add_executable(caors_identity_boundary_test host.cpp)
caors_set_target_folder(caors_identity_boundary_test Tests/Core)
target_link_libraries(caors_identity_boundary_test PRIVATE caors::caors
  caors_identity_probe_a caors_identity_probe_b Catch2::Catch2WithMain)
target_compile_options(caors_identity_boundary_test PRIVATE $<$<CXX_COMPILER_ID:MSVC>:/utf-8>)
caors_target_compile_warnings(caors_identity_boundary_test)
add_test(NAME caors.core.native_identity_boundary COMMAND caors_identity_boundary_test)
caors_configure_test(caors.core.native_identity_boundary PROJECT caors MODULES core identity TYPE integration RISKS abi concurrency)
if(caors_target_SYSTEM MATCHES "^Windows")
  set_tests_properties(caors.core.native_identity_boundary PROPERTIES
    ENVIRONMENT_MODIFICATION "PATH=path_list_prepend:$<TARGET_FILE_DIR:caors>")
endif()
