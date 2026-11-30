# SPDX-License-Identifier: MIT
# Copyright (c) 2026 CAORS contributors

if(NOT CAORS_BUILD_SHARED)
  return()
endif()

add_library(caors_pmr_boundary_producer SHARED producer.cpp)
target_compile_features(caors_pmr_boundary_producer PUBLIC cxx_std_20)
caors_target_asan(caors_pmr_boundary_producer PUBLIC)
target_compile_definitions(caors_pmr_boundary_producer PRIVATE CAORS_PMR_PROBE_BUILD)
caors_target_compile_warnings(caors_pmr_boundary_producer)

add_executable(caors_pmr_boundary_test host.cpp)
target_link_libraries(caors_pmr_boundary_test PRIVATE caors_pmr_boundary_producer Catch2::Catch2WithMain)
target_compile_options(caors_pmr_boundary_test PRIVATE $<$<CXX_COMPILER_ID:MSVC>:/utf-8>)
caors_target_compile_warnings(caors_pmr_boundary_test)
add_test(NAME caors.memory.pmr_boundary COMMAND caors_pmr_boundary_test)
