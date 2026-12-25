# SPDX-License-Identifier: MIT
# Copyright (c) 2026 CAORS contributors

if(NOT CAORS_BUILD_SHARED)
  return()
endif()

add_library(caors_pmr_boundary_producer SHARED producer.cpp)
caors_set_target_folder(caors_pmr_boundary_producer Tests/Memory)
target_link_libraries(caors_pmr_boundary_producer PUBLIC caors::caors)
target_compile_definitions(caors_pmr_boundary_producer PRIVATE CAORS_PMR_PROBE_BUILD)
caors_target_compile_warnings(caors_pmr_boundary_producer)

find_package(Threads REQUIRED)
add_executable(caors_pmr_boundary_test host.cpp)
caors_set_target_folder(caors_pmr_boundary_test Tests/Memory)
target_link_libraries(caors_pmr_boundary_test PRIVATE caors_pmr_boundary_producer Threads::Threads Catch2::Catch2WithMain)
target_compile_options(caors_pmr_boundary_test PRIVATE $<$<CXX_COMPILER_ID:MSVC>:/utf-8>)
caors_target_compile_warnings(caors_pmr_boundary_test)
add_test(NAME caors.memory.pmr_boundary COMMAND caors_pmr_boundary_test)
caors_configure_test(caors.memory.pmr_boundary PROJECT caors MODULES memory TYPE integration RISKS abi allocation concurrency)
if(caors_target_SYSTEM MATCHES "^Windows")
  set_tests_properties(caors.memory.pmr_boundary PROPERTIES
    ENVIRONMENT_MODIFICATION "PATH=path_list_prepend:$<TARGET_FILE_DIR:caors>")
endif()
