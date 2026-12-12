# SPDX-License-Identifier: MIT
# Copyright (c) 2026 CAORS contributors

add_executable(caors_benchmarks)

target_sources(
  caors_benchmarks
  PRIVATE main.cpp
          support/benchmark_support.cpp
          core/string_name_bench.cpp
          core/small_vector_bench.cpp
          meta/type_bench.cpp
          meta/registry_resource_bench.cpp
          meta/property_bench.cpp
          meta/method_bench.cpp
          meta/wrapper_samples.cpp
          meta/value_bench.cpp
          math/math_bench.cpp
          serialization/serialization_bench.cpp
          async/coroutine_bench.cpp
          memory/pool_bench.cpp
          memory/allocation_samples.cpp)
target_compile_features(caors_benchmarks PRIVATE cxx_std_20)
caors_target_compile_warnings(caors_benchmarks)
target_include_directories(caors_benchmarks PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(caors_benchmarks PRIVATE caors::caors ctrack::ctrack)

set_target_properties(caors_benchmarks PROPERTIES FOLDER "Benchmarks")

add_executable(caors_scheduler_benchmarks execution/scheduler_bench.cpp)
target_compile_features(caors_scheduler_benchmarks PRIVATE cxx_std_20)
caors_target_compile_warnings(caors_scheduler_benchmarks)
target_link_libraries(caors_scheduler_benchmarks PRIVATE caors::caors)
set_target_properties(caors_scheduler_benchmarks PROPERTIES FOLDER "Benchmarks")

# 独立静态宿主才能用同一个 operator new 计量 Jobs 内部的标准分配。
if(NOT CAORS_BUILD_SHARED)
  add_executable(caors_jobs_driver_benchmarks execution/jobs_driver_bench.cpp)
  caors_target_compile_warnings(caors_jobs_driver_benchmarks)
  target_link_libraries(caors_jobs_driver_benchmarks PRIVATE caors::jobs)
  set_target_properties(caors_jobs_driver_benchmarks PROPERTIES FOLDER "Benchmarks")
endif()

if(NOT EMSCRIPTEN)
  add_executable(caors_foundation_benchmarks foundation_bench.cpp)
  target_compile_features(caors_foundation_benchmarks PRIVATE cxx_std_20)
  caors_target_compile_warnings(caors_foundation_benchmarks)
  target_link_libraries(caors_foundation_benchmarks PRIVATE caors::caors)
  set_target_properties(caors_foundation_benchmarks PROPERTIES FOLDER "Benchmarks")
endif()
