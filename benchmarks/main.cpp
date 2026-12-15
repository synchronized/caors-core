// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/meta/registry_builder.h"
#include "support/benchmark_support.h"

#include <ctrack.hpp>

#include <cstdlib>
#include <iostream>

int main(int argc, char** argv) {
  caors::meta::registry_builder types;
  const std::size_t iterations = caors::benchmarks::parse_iterations(argc, argv);
  caors::benchmarks::ensure_benchmark_types_registered(types);
  auto owner = types.build().value();
  const auto& registry = *owner;

  std::cout << "CAORS benchmark iterations: " << iterations << '\n';
  caors::benchmarks::print_meta_wrapper_layout_samples();
  caors::benchmarks::print_meta_wrapper_registration_samples();

  caors::benchmarks::benchmark_string_name(iterations);
  caors::benchmarks::benchmark_small_vector(iterations);
  caors::benchmarks::benchmark_meta_lookup(registry, iterations);
  caors::benchmarks::benchmark_registry_resources(iterations);
  caors::benchmarks::benchmark_properties(registry, iterations);
  caors::benchmarks::benchmark_method_calls(registry, iterations);
  caors::benchmarks::benchmark_any(iterations);
  caors::benchmarks::benchmark_math(iterations);
  caors::benchmarks::benchmark_serialization(iterations);
  caors::benchmarks::benchmark_async_completions(iterations);
  caors::benchmarks::benchmark_memory_pools(iterations);
  caors::benchmarks::print_allocation_samples();

  ctrack::result_print();
  return EXIT_SUCCESS;
}
